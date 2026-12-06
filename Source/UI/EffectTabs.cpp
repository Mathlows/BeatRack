#include "EffectTabs.h"
#include "Style.h"

namespace br
{
EffectTabs::EffectTabs (BeatRackProcessor& p) : proc (p) { startTimerHz (20); }
EffectTabs::~EffectTabs() { stopTimer(); }

juce::Rectangle<float> EffectTabs::tabRect (int pos) const
{
    const float w = (float) getWidth() / (float) NumEffects;
    return { pos * w, 0.0f, w, (float) getHeight() };
}

juce::Rectangle<float> EffectTabs::ledRect (int pos) const
{
    auto r = tabRect (pos).reduced (2.0f, 4.0f);
    return juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ r.getX() + 13.0f, r.getCentreY() });
}

int EffectTabs::posAt (float x) const
{
    return juce::jlimit (0, NumEffects - 1, (int) (x / ((float) getWidth() / (float) NumEffects)));
}

bool EffectTabs::isOn (int e) const { return proc.apvts.getRawParameterValue (pid (e, "on"))->load() > 0.5f; }

void EffectTabs::paint (juce::Graphics& g)
{
    const auto order = proc.getOrder();
    for (int pos = 0; pos < NumEffects; ++pos)
    {
        const int e = order[(size_t) pos];
        const auto colour = juce::Colour (effectInfo (e).colour);
        auto r = tabRect (pos).reduced (2.0f, 4.0f);
        if (dragging && pos == dragFrom) { g.setColour (col::panel.withAlpha (0.4f)); g.fillRoundedRectangle (r, 6.0f); continue; }

        const bool sel = e == selected;
        g.setColour (sel ? col::panel2.brighter (0.05f) : col::panel);
        g.fillRoundedRectangle (r, 6.0f);
        if (sel)
        {
            g.setColour (colour);
            g.fillRoundedRectangle (r.removeFromBottom (3.0f).reduced (6.0f, 0.0f), 1.5f);
            r = tabRect (pos).reduced (2.0f, 4.0f);
        }

        // LED
        const bool on = isOn (e);
        const bool active = proc.meters[(size_t) e].active.load();
        auto led = ledRect (pos);
        g.setColour (on ? colour.withAlpha (active ? 1.0f : 0.75f) : col::line);
        g.fillEllipse (led);
        if (on && active)
        {
            g.setColour (colour.withAlpha (0.3f));
            g.drawEllipse (led.expanded (2.5f), 2.0f);
        }

        g.setColour (sel ? col::text : (on ? col::text.withAlpha (0.9f) : col::textDim));
        g.setFont (juce::FontOptions (13.0f, sel ? juce::Font::bold : juce::Font::plain));
        g.drawFittedText (effectInfo (e).name, r.withTrimmedLeft (24.0f).toNearestInt(), juce::Justification::centredLeft, 1);

        // note MIDI associée
        static const char* notes[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        g.setFont (juce::FontOptions (9.5f));
        g.setColour (col::textDim.withAlpha (0.7f));
        g.drawText (e == Trans ? "C8" : e == Time ? "C-1" : notes[e], r.reduced (5.0f, 2.0f), juce::Justification::topRight);
    }

    if (dragging && dragFrom >= 0)
    {
        const int e = order[(size_t) dragFrom];
        const auto colour = juce::Colour (effectInfo (e).colour);
        auto r = tabRect (dragFrom).reduced (2.0f, 4.0f).withX (dragX - tabRect (0).getWidth() * 0.5f);
        g.setColour (col::panel2.brighter (0.1f));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (colour);
        g.drawRoundedRectangle (r, 6.0f, 1.5f);
        g.setColour (col::text);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawFittedText (effectInfo (e).name, r.toNearestInt(), juce::Justification::centred, 1);

        const float x = tabRect (dropPos).getX() + (dropPos > dragFrom ? tabRect (0).getWidth() : 0.0f);
        g.setColour (colour);
        g.fillRect (x - 1.5f, 2.0f, 3.0f, (float) getHeight() - 4.0f);
    }
}

void EffectTabs::mouseDown (const juce::MouseEvent& e)
{
    const int pos = posAt (e.position.x);
    const int fx = proc.getOrder()[(size_t) pos];
    if (ledRect (pos).expanded (4.0f).contains (e.position))
    {
        if (auto* p = proc.apvts.getParameter (pid (fx, "on")))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (isOn (fx) ? 0.0f : 1.0f);
            p->endChangeGesture();
        }
        repaint();
        dragFrom = -1;
        return;
    }
    dragFrom = pos;
    dropPos = pos;
    dragging = false;
    selected = fx;
    if (onSelect) onSelect (fx);
    repaint();
}

void EffectTabs::mouseDrag (const juce::MouseEvent& e)
{
    if (dragFrom < 0) return;
    if (! dragging && e.getDistanceFromDragStart() > 6) dragging = true;
    if (! dragging) return;
    dragX = e.position.x;
    dropPos = posAt (e.position.x);
    repaint();
}

void EffectTabs::mouseUp (const juce::MouseEvent&)
{
    if (dragging && dragFrom >= 0 && dropPos != dragFrom) proc.moveEffect (dragFrom, dropPos);
    dragging = false;
    dragFrom = -1;
    repaint();
}
} // namespace br
