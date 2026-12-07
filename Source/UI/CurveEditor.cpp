#include "CurveEditor.h"
#include "Style.h"

namespace br
{
CurveEditor::CurveEditor (BeatRackProcessor& p) : proc (p)
{
    editing = current();
    startTimerHz (40);
}

CurveEditor::~CurveEditor() { stopTimer(); }

int CurveEditor::getPattern() const { return proc.getCurrentPattern (effect); }

Curve CurveEditor::current() const { return proc.curves.get (effect, lane, getPattern()); }

void CurveEditor::setTarget (int e, int l)
{
    effect = e;
    lane = l;
    dragPoint = dragBend = hoverPoint = hoverBend = -1;
    editing = current();
    repaint();
}

void CurveEditor::pushUndo()
{
    undoStack.push_back ({ effect, lane, getPattern(), current() });
    if (undoStack.size() > 100) undoStack.erase (undoStack.begin());
}

void CurveEditor::undo()
{
    if (undoStack.empty()) return;
    auto u = undoStack.back();
    undoStack.pop_back();
    proc.curves.set (u.e, u.lane, u.p, u.c);
    editing = current();
    repaint();
    if (onEdited) onEdited();
}

void CurveEditor::apply (const Curve& c, bool withUndo)
{
    if (withUndo) pushUndo();
    editing = c;
    editing.normalise();
    commit();
}

void CurveEditor::commit()
{
    proc.curves.set (effect, lane, getPattern(), editing);
    lastVersion = proc.curves.version.load();
    repaint();
    if (onEdited) onEdited();
}

//==============================================================================
juce::Rectangle<float> CurveEditor::plotArea() const
{
    return getLocalBounds().toFloat().reduced (16.0f, 14.0f);
}

juce::Point<float> CurveEditor::toScreen (float x, float y) const
{
    auto a = plotArea();
    return { a.getX() + x * a.getWidth(), a.getBottom() - y * a.getHeight() };
}

juce::Point<float> CurveEditor::fromScreen (juce::Point<float> p) const
{
    auto a = plotArea();
    return { (p.x - a.getX()) / a.getWidth(), (a.getBottom() - p.y) / a.getHeight() };
}

float CurveEditor::snapX (float x) const
{
    x = juce::jlimit (0.0f, 1.0f, x);
    return snap ? std::round (x * (float) grid) / (float) grid : x;
}

float CurveEditor::snapY (float y) const
{
    y = juce::jlimit (0.0f, 1.0f, y);
    return snap ? std::round (y * (float) gridY) / (float) gridY : y;
}

int CurveEditor::hitPoint (juce::Point<float> pos) const
{
    int best = -1;
    float bestD = 9.0f;
    for (int i = 0; i < (int) editing.pts.size(); ++i)
    {
        const auto d = toScreen (editing.pts[(size_t) i].x, editing.pts[(size_t) i].y).getDistanceFrom (pos);
        if (d <= bestD) { bestD = d; best = i; }
    }
    return best;
}

juce::Point<float> CurveEditor::bendHandle (int seg) const
{
    const auto& a = editing.pts[(size_t) seg];
    const auto& b = editing.pts[(size_t) seg + 1];
    const float mx = (a.x + b.x) * 0.5f;
    const float my = a.y + (b.y - a.y) * Curve::bendShape (0.5f, a.bend, a.y, b.y);
    return toScreen (mx, my);
}

int CurveEditor::hitBend (juce::Point<float> pos) const
{
    for (int i = 0; i + 1 < (int) editing.pts.size(); ++i)
    {
        const auto& a = editing.pts[(size_t) i];
        const auto& b = editing.pts[(size_t) i + 1];
        if (b.x - a.x <= 0.0f || a.y == b.y) continue;
        if (bendHandle (i).getDistanceFrom (pos) <= 8.0f) return i;
    }
    return -1;
}

//==============================================================================
juce::String CurveEditor::topLabel() const
{
    if (lane == kLaneMix) return type() == Time ? "Volume 100 %" : "Wet 100 %";
    if (specIndex (type(), "max") >= 0)
        if (auto* p = proc.apvts.getParameter (proc.spid (effect, "max"))) return p->getCurrentValueAsText();
    return u8s (effectInfo (type()).laneTop);
}

juce::String CurveEditor::bottomLabel() const
{
    if (lane == kLaneMix) return type() == Time ? "Volume 0 %" : "Dry";
    if (specIndex (type(), "min") >= 0)
        if (auto* p = proc.apvts.getParameter (proc.spid (effect, "min"))) return p->getCurrentValueAsText();
    return u8s (effectInfo (type()).laneBottom);
}

void CurveEditor::paintScope (juce::Graphics& g, juce::Rectangle<float> a, juce::Colour colour) const
{
    if (proc.scope.slot.load() != effect) return;
    constexpr int n = BeatRackProcessor::kScopeBins;
    const float mid = a.getCentreY(), half = a.getHeight() * 0.5f;
    auto draw = [&] (const std::array<std::atomic<float>, n>& bins, juce::Colour c) {
        juce::Path p;
        p.startNewSubPath (a.getX(), mid);
        for (int i = 0; i < n; ++i)
        {
            const float v = juce::jmin (1.0f, bins[(size_t) i].load());
            p.lineTo (a.getX() + a.getWidth() * ((float) i + 0.5f) / (float) n, mid - v * half);
        }
        p.lineTo (a.getRight(), mid);
        for (int i = n - 1; i >= 0; --i)
        {
            const float v = juce::jmin (1.0f, bins[(size_t) i].load());
            p.lineTo (a.getX() + a.getWidth() * ((float) i + 0.5f) / (float) n, mid + v * half);
        }
        p.closeSubPath();
        g.setColour (c);
        g.fillPath (p);
    };
    draw (proc.scope.in, juce::Colours::white.withAlpha (0.10f));
    draw (proc.scope.out, colour.withAlpha (0.22f));
}

void CurveEditor::paint (juce::Graphics& g)
{
    const auto colour = juce::Colour (effectInfo (type()).colour);
    auto bounds = getLocalBounds().toFloat();
    g.setColour (col::panel);
    g.fillRoundedRectangle (bounds, 6.0f);

    const auto a = plotArea();
    g.setColour (col::display);
    g.fillRoundedRectangle (a.expanded (4.0f), 4.0f);

    // Grille
    for (int i = 0; i <= grid; ++i)
    {
        const float x = a.getX() + a.getWidth() * (float) i / (float) grid;
        const bool major = (i * 4) % grid == 0;
        g.setColour (major ? col::line.brighter (0.15f) : col::line.withAlpha (0.55f));
        g.drawVerticalLine ((int) x, a.getY(), a.getBottom());
    }
    for (int j = 0; j <= gridY; ++j)
    {
        const float y = a.getBottom() - a.getHeight() * (float) j / (float) gridY;
        const bool major = j == 0 || j == gridY || (j * 2) % gridY == 0;
        g.setColour (major ? col::line.brighter (0.15f) : col::line.withAlpha (0.45f));
        g.drawHorizontalLine ((int) y, a.getX(), a.getRight());
    }

    if (showScope) paintScope (g, a, colour);

    // Courbe
    juce::Path p;
    const int steps = juce::jmax (64, (int) a.getWidth() * 2);
    // on suit les points exacts pour garder les marches verticales nettes
    p.startNewSubPath (toScreen (0.0f, editing.pts.front().y));
    for (size_t i = 0; i + 1 < editing.pts.size(); ++i)
    {
        const auto& s = editing.pts[i];
        const auto& e = editing.pts[i + 1];
        const int segSteps = juce::jmax (1, (int) ((e.x - s.x) * (float) steps));
        p.lineTo (toScreen (s.x, s.y));
        if (s.bend != 0.0f && s.y != e.y)
            for (int k = 1; k < segSteps; ++k)
            {
                const float t = (float) k / (float) segSteps;
                p.lineTo (toScreen (s.x + (e.x - s.x) * t, s.y + (e.y - s.y) * Curve::bendShape (t, s.bend, s.y, e.y)));
            }
        p.lineTo (toScreen (e.x, e.y));
    }
    juce::Path fill (p);
    fill.lineTo (a.getRight(), a.getBottom());
    fill.lineTo (a.getX(), a.getBottom());
    fill.closeSubPath();
    g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.35f), a.getX(), a.getY(), colour.withAlpha (0.03f), a.getX(), a.getBottom(), false));
    g.fillPath (fill);
    g.setColour (colour);
    g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Poignées de courbure
    if (tool == Tool::Points)
        for (int i = 0; i + 1 < (int) editing.pts.size(); ++i)
        {
            const auto& s = editing.pts[(size_t) i];
            const auto& e = editing.pts[(size_t) i + 1];
            if (e.x - s.x <= 0.0f || s.y == e.y) continue;
            const auto h = bendHandle (i);
            g.setColour (i == hoverBend || i == dragBend ? juce::Colours::white : colour.withAlpha (0.6f));
            g.drawEllipse (juce::Rectangle<float> (7.0f, 7.0f).withCentre (h), 1.3f);
        }

    // Points
    for (int i = 0; i < (int) editing.pts.size(); ++i)
    {
        const auto& pt = editing.pts[(size_t) i];
        const auto c = toScreen (pt.x, pt.y);
        const bool hot = i == hoverPoint || i == dragPoint;
        const auto dot = juce::Rectangle<float> (hot ? 11.0f : 9.0f, hot ? 11.0f : 9.0f).withCentre (c);
        g.setColour (hot ? colour : col::display);
        g.fillEllipse (dot);
        g.setColour (hot ? juce::Colours::white : colour);
        g.drawEllipse (dot, 2.0f);
    }

    // Tête de lecture
    const auto& m = proc.meters[(size_t) effect];
    if (m.active.load())
    {
        const float ph = m.phase.load();
        const float v = lane == kLaneMain ? m.main.load() : m.mix.load();
        const auto c = toScreen (ph, v);
        g.setColour (col::accent2.withAlpha (0.45f));
        g.drawVerticalLine ((int) c.x, a.getY(), a.getBottom());
        g.setColour (col::accent2);
        g.fillEllipse (juce::Rectangle<float> (8.0f, 8.0f).withCentre (c));
    }

    // Trans : paliers (valeurs rythmiques)
    if (type() == Trans && lane == kLaneMain)
    {
        const auto& divs = divisions();
        const int il = juce::roundToInt (proc.slotValue (effect, "long"));
        const int is = juce::roundToInt (proc.slotValue (effect, "short"));
        const double lb = divs[(size_t) juce::jlimit (0, (int) divs.size() - 1, il)].beats;
        const double sb = juce::jmin (lb, divs[(size_t) juce::jlimit (0, (int) divs.size() - 1, is)].beats);
        int steps = 1;
        while (steps < 8 && lb / (double) (1 << steps) >= sb * 0.999) ++steps;
        const float off = 0.1f;
        g.setFont (juce::FontOptions (11.0f));
        for (int k = 0; k <= steps; ++k)
        {
            const float yv = off + (1.0f - off) * (float) k / (float) steps;
            const float y = toScreen (0.0f, yv).y;
            g.setColour (colour.withAlpha (0.25f));
            g.drawHorizontalLine ((int) y, a.getX(), a.getRight());
            if (k < steps)
            {
                const double beats = lb / (double) (1 << k);
                juce::String name;
                for (auto& d : divs) if (std::abs (d.beats - beats) < 1e-6) name = d.name;
                if (name.isEmpty()) name = juce::String (beats, 3);
                const float yMid = toScreen (0.0f, off + (1.0f - off) * ((float) k + 0.5f) / (float) steps).y;
                g.setColour (colour.withAlpha (0.8f));
                g.drawText (name, juce::Rectangle<float> (a.getRight() - 60.0f, yMid - 8.0f, 54.0f, 16.0f), juce::Justification::centredRight);
            }
        }
    }

    // Légendes
    g.setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)).withExtraKerningFactor (0.06f));
    g.setColour (col::textDim);
    g.drawText (upperText (topLabel()), a.withHeight (16.0f).translated (6.0f, 2.0f), juce::Justification::topLeft);
    g.drawText (upperText (bottomLabel()), a.withTrimmedTop (a.getHeight() - 18.0f).translated (6.0f, -2.0f), juce::Justification::bottomLeft);
    g.drawText ("PATTERN " + juce::String (getPattern() + 1) + (lane == kLaneMix ? "  -  MIX" : ""),
                a.withHeight (16.0f).translated (-6.0f, 2.0f), juce::Justification::topRight);

    if (lane == kLaneMix && proc.slotValue (effect, "mixlane") < 0.5f)
    {
        g.setColour (col::bg.withAlpha (0.55f));
        g.fillRect (a);
        g.setColour (col::text);
        g.setFont (juce::FontOptions (15.0f));
        g.drawText (u8s (type() == Time ? "Courbe Volume désactivée : coche \"Volume lane\" pour l'utiliser"
                                     : "Mix lane désactivée : active \"Mix lane\" pour l'utiliser"), a, juce::Justification::centred);
    }
}

//==============================================================================
void CurveEditor::paintAt (juce::Point<float> pos)
{
    const auto v = fromScreen (pos);
    const int cell = juce::jlimit (0, grid - 1, (int) std::floor (juce::jlimit (0.0f, 0.99999f, v.x) * (float) grid));
    const float y = snapY (v.y);
    if (cell == lastPaintCell && y == lastPaintY) return;
    lastPaintCell = cell;
    lastPaintY = y;
    const float x0 = (float) cell / (float) grid, x1 = (float) (cell + 1) / (float) grid;
    Curve::PaintShape shape = Curve::PaintShape::Step;
    if (tool == Tool::RampUp) shape = Curve::PaintShape::RampUp;
    if (tool == Tool::RampDown) shape = Curve::PaintShape::RampDown;
    if (tool == Tool::Triangle) shape = Curve::PaintShape::Triangle;
    editing.paint (x0, x1, y, shape);
    commit();
}

void CurveEditor::mouseDown (const juce::MouseEvent& e)
{
    editing = current();
    const auto pos = e.position;

    if (tool != Tool::Points)
    {
        pushUndo();
        lastPaintCell = -1;
        lastPaintY = -1.0f;
        paintAt (pos);
        return;
    }

    dragPoint = hitPoint (pos);
    if (dragPoint >= 0 && e.mods.isPopupMenu())
    {
        if (dragPoint > 0 && dragPoint < (int) editing.pts.size() - 1)
        {
            pushUndo();
            editing.pts.erase (editing.pts.begin() + dragPoint);
            commit();
        }
        dragPoint = -1;
        return;
    }
    if (dragPoint >= 0) { pushUndo(); return; }

    dragBend = hitBend (pos);
    if (dragBend >= 0)
    {
        if (e.mods.isPopupMenu())   // clic droit sur une poignée : remet le segment droit
        {
            pushUndo();
            editing.pts[(size_t) dragBend].bend = 0.0f;
            commit();
            dragBend = -1;
            return;
        }
        pushUndo();
        bendStart = editing.pts[(size_t) dragBend].bend;
    }
}

void CurveEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (tool != Tool::Points) { paintAt (e.position); return; }

    if (dragPoint >= 0)
    {
        auto v = fromScreen (e.position);
        const bool free = e.mods.isAltDown();   // Alt = sans grille
        float x = free ? juce::jlimit (0.0f, 1.0f, v.x) : snapX (v.x);
        float y = free ? juce::jlimit (0.0f, 1.0f, v.y) : snapY (v.y);
        auto& pts = editing.pts;
        const int last = (int) pts.size() - 1;
        if (dragPoint == 0) x = 0.0f;
        else if (dragPoint == last) x = 1.0f;
        else x = juce::jlimit (pts[(size_t) dragPoint - 1].x, pts[(size_t) dragPoint + 1].x, x);
        pts[(size_t) dragPoint].x = x;
        pts[(size_t) dragPoint].y = y;
        commit();
        return;
    }
    if (dragBend >= 0)
    {
        const float dy = (float) -e.getDistanceFromDragStartY() / 140.0f;
        editing.pts[(size_t) dragBend].bend = juce::jlimit (-1.0f, 1.0f, bendStart + dy);
        commit();
    }
}

void CurveEditor::mouseUp (const juce::MouseEvent&)
{
    if (dragPoint >= 0 || dragBend >= 0)
    {
        editing.normalise();
        commit();
    }
    dragPoint = dragBend = -1;
    lastPaintCell = -1;
}

void CurveEditor::mouseMove (const juce::MouseEvent& e)
{
    const int hp = tool == Tool::Points ? hitPoint (e.position) : -1;
    const int hb = (tool == Tool::Points && hp < 0) ? hitBend (e.position) : -1;
    if (hp != hoverPoint || hb != hoverBend)
    {
        hoverPoint = hp;
        hoverBend = hb;
        setMouseCursor (hp >= 0 ? juce::MouseCursor::DraggingHandCursor
                        : hb >= 0 ? juce::MouseCursor::UpDownResizeCursor
                                  : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void CurveEditor::mouseExit (const juce::MouseEvent&)
{
    hoverPoint = hoverBend = -1;
    repaint();
}

void CurveEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (tool != Tool::Points) return;
    editing = current();
    const int hp = hitPoint (e.position);
    if (hp >= 0)
    {
        if (hp > 0 && hp < (int) editing.pts.size() - 1)
        {
            pushUndo();
            editing.pts.erase (editing.pts.begin() + hp);
            commit();
        }
        return;
    }
    const int hb = hitBend (e.position);
    if (hb >= 0)   // double-clic sur une poignée : segment droit
    {
        pushUndo();
        editing.pts[(size_t) hb].bend = 0.0f;
        commit();
        return;
    }
    if (! plotArea().expanded (6.0f).contains (e.position)) return;
    auto v = fromScreen (e.position);
    const bool free = e.mods.isAltDown();
    CurvePoint np { free ? juce::jlimit (0.0f, 1.0f, v.x) : snapX (v.x), free ? juce::jlimit (0.0f, 1.0f, v.y) : snapY (v.y), 0.0f };
    if (np.x <= 0.0f || np.x >= 1.0f) return;
    pushUndo();
    auto it = std::upper_bound (editing.pts.begin(), editing.pts.end(), np.x, [] (float x, const CurvePoint& p) { return x < p.x; });
    // le nouveau point hérite de la courbure du segment qu'il coupe
    if (it != editing.pts.begin()) np.bend = (it - 1)->bend;
    editing.pts.insert (it, np);
    editing.normalise();
    commit();
}

void CurveEditor::timerCallback()
{
    const int v = proc.curves.version.load();
    const int p = getPattern();
    if ((v != lastVersion || p != lastPattern) && dragPoint < 0 && dragBend < 0)
    {
        lastVersion = v;
        lastPattern = p;
        editing = current();
    }
    repaint();
}
} // namespace br
