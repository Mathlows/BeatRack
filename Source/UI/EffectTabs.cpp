#include "EffectTabs.h"
#include "Style.h"

namespace br
{
juce::PopupMenu effectTypeMenu (int idOffset)
{
    juce::PopupMenu m;
    for (int t = 0; t < NumEffects; ++t)
    {
        juce::PopupMenu::Item it (effectInfo (t).name);
        it.itemID = idOffset + t;
        it.colour = juce::Colour (effectInfo (t).colour);
        m.addItem (it);
    }
    return m;
}

EffectTabs::EffectTabs (BeatRackProcessor& p) : proc (p)
{
    slots = proc.visibleSlots();
    startTimerHz (20);
}
EffectTabs::~EffectTabs() { stopTimer(); }

float EffectTabs::tabWidth() const
{
    const int n = juce::jmax (1, (int) slots.size());
    return juce::jmin (132.0f, ((float) getWidth() - kPlusW - 6.0f) / (float) juce::jmax (n, 6));
}

juce::Rectangle<float> EffectTabs::tabRect (int pos) const
{
    const float w = tabWidth();
    return { pos * w, 0.0f, w, (float) getHeight() };
}

juce::Rectangle<float> EffectTabs::ledRect (int pos) const
{
    auto r = tabRect (pos).reduced (2.0f, 4.0f);
    return juce::Rectangle<float> (12.0f, 12.0f).withCentre ({ r.getX() + 13.0f, r.getCentreY() });
}

juce::Rectangle<float> EffectTabs::closeRect (int pos) const
{
    auto r = tabRect (pos).reduced (2.0f, 4.0f);
    return juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ r.getRight() - 11.0f, r.getCentreY() + 3.0f });
}

juce::Rectangle<float> EffectTabs::plusRect() const
{
    return { tabRect ((int) slots.size()).getX() + 2.0f, 4.0f, kPlusW - 4.0f, (float) getHeight() - 8.0f };
}

int EffectTabs::posAt (float x) const
{
    const int p = (int) (x / tabWidth());
    return p >= 0 && p < (int) slots.size() ? p : -1;
}

bool EffectTabs::isOn (int s) const { return proc.slotValue (s, "on") > 0.5f; }

juce::String EffectTabs::tabName (int s) const { return proc.slotName (s); }

void EffectTabs::paint (juce::Graphics& g)
{
    slots = proc.visibleSlots();
    static const char* notes[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    for (int pos = 0; pos < (int) slots.size(); ++pos)
    {
        const int s = slots[(size_t) pos];
        const auto colour = juce::Colour (effectInfo (proc.getSlotType (s)).colour);
        auto r = tabRect (pos).reduced (2.0f, 4.0f);
        if (dragging && pos == dragFrom) { g.setColour (col::panel.withAlpha (0.4f)); g.fillRoundedRectangle (r, 6.0f); continue; }

        const bool sel = s == selected;
        g.setColour (sel ? col::panel2 : col::panel);
        g.fillRoundedRectangle (r, 6.0f);
        if (sel)
        {
            g.setColour (colour);
            g.fillRoundedRectangle (r.removeFromBottom (3.0f).reduced (6.0f, 0.0f), 1.5f);
            r = tabRect (pos).reduced (2.0f, 4.0f);
        }

        // LED
        const bool on = isOn (s);
        const bool active = proc.meters[(size_t) s].active.load();
        auto led = ledRect (pos);
        if (on)
        {
            g.setColour (colour.withAlpha (active ? 1.0f : 0.8f));
            g.fillEllipse (led);
        }
        else
        {
            g.setColour (col::textDim.withAlpha (0.6f));
            g.drawEllipse (led.reduced (0.75f), 1.5f);
        }
        if (on && active)
        {
            g.setColour (colour.withAlpha (0.3f));
            g.drawEllipse (led.expanded (2.5f), 2.0f);
        }

        const bool showClose = (pos == hoverPos && ! dragging) && slots.size() > 1;
        g.setColour (sel ? col::text : (on ? col::text.withAlpha (0.9f) : col::textDim));
        g.setFont (juce::FontOptions (13.0f, sel ? juce::Font::bold : juce::Font::plain));
        g.drawFittedText (tabName (s), r.withTrimmedLeft (24.0f).withTrimmedRight (showClose ? 16.0f : 2.0f).toNearestInt(),
                          juce::Justification::centredLeft, 1, 0.8f);

        // note MIDI = position de l'onglet
        g.setFont (juce::FontOptions (9.5f));
        g.setColour (col::textDim.withAlpha (0.7f));
        g.drawText (notes[pos % 12], r.reduced (5.0f, 2.0f), juce::Justification::topRight);

        if (showClose)
        {
            auto c = closeRect (pos).reduced (4.0f);
            g.setColour (col::textDim);
            g.drawLine ({ c.getTopLeft(), c.getBottomRight() }, 1.5f);
            g.drawLine ({ c.getBottomLeft(), c.getTopRight() }, 1.5f);
        }
    }

    // bouton +
    if ((int) slots.size() < kNumSlots)
    {
        auto p = plusRect();
        g.setColour (hoverPos == -2 ? col::panel2.brighter (0.1f) : col::panel);
        g.fillRoundedRectangle (p, 6.0f);
        g.setColour (col::accent);
        const auto c = p.getCentre();
        g.fillRect (juce::Rectangle<float> (14.0f, 2.0f).withCentre (c));
        g.fillRect (juce::Rectangle<float> (2.0f, 14.0f).withCentre (c));
    }

    if (dragging && dragFrom >= 0 && dragFrom < (int) slots.size())
    {
        const int s = slots[(size_t) dragFrom];
        const auto colour = juce::Colour (effectInfo (proc.getSlotType (s)).colour);
        auto r = tabRect (dragFrom).reduced (2.0f, 4.0f).withX (dragX - tabWidth() * 0.5f);
        g.setColour (col::panel2.brighter (0.1f));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (colour);
        g.drawRoundedRectangle (r, 6.0f, 1.5f);
        g.setColour (col::text);
        g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawFittedText (tabName (s), r.toNearestInt(), juce::Justification::centred, 1);

        const float x = tabRect (dropPos).getX() + (dropPos > dragFrom ? tabWidth() : 0.0f);
        g.setColour (colour);
        g.fillRect (x - 1.5f, 2.0f, 3.0f, (float) getHeight() - 4.0f);
    }
}

void EffectTabs::select (int s)
{
    selected = s;
    if (onSelect) onSelect (s);
    repaint();
}

void EffectTabs::showAddMenu()
{
    if ((int) proc.visibleSlots().size() >= kNumSlots) return;
    juce::PopupMenu m;
    m.addSectionHeader ("Ajouter un effet");
    const auto types = effectTypeMenu (1); // l'itérateur garde une référence : le menu doit vivre
    for (juce::PopupMenu::MenuItemIterator it (types); it.next();)
        m.addItem (it.getItem());
    juce::Component::SafePointer<EffectTabs> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (plusRect().toNearestInt())),
                     [safe] (int id) {
                         if (safe == nullptr || id <= 0) return;
                         const int s = safe->proc.addEffect (id - 1);
                         if (s >= 0) safe->select (s);
                     });
}

void EffectTabs::showSlotMenu (int s)
{
    juce::PopupMenu m;
    const bool full = (int) proc.visibleSlots().size() >= kNumSlots;
    m.addSectionHeader (tabName (s));
    m.addItem (1, "Dupliquer", ! full);
    m.addSubMenu ("Remplacer par", effectTypeMenu (100));
    m.addSeparator();
    m.addItem (2, "Retirer", proc.visibleSlots().size() > 1);
    juce::Component::SafePointer<EffectTabs> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe, s] (int id) {
        if (safe == nullptr || id <= 0) return;
        auto& p = safe->proc;
        if (id == 1) { const int d = p.duplicateSlot (s); if (d >= 0) safe->select (d); }
        else if (id == 2) safe->removeSlotAndSelect (s);
        else if (id >= 100 && id < 100 + NumEffects)
        {
            const bool on = p.slotValue (s, "on") > 0.5f;
            p.setSlotType (s, id - 100);
            p.setSlotValue (s, "on", on ? 1.0f : 0.0f);
            p.updateLatencyState();
            safe->select (s);
        }
    });
}

void EffectTabs::removeSlotAndSelect (int s)
{
    auto before = proc.visibleSlots();
    const auto it = std::find (before.begin(), before.end(), s);
    const int pos = it == before.end() ? 0 : (int) (it - before.begin());
    proc.removeSlot (s);
    auto after = proc.visibleSlots();
    if (after.empty()) return;
    if (s == selected || std::find (after.begin(), after.end(), selected) == after.end())
        select (after[(size_t) juce::jlimit (0, (int) after.size() - 1, pos - (pos > 0 ? 1 : 0))]);
    repaint();
}

void EffectTabs::mouseDown (const juce::MouseEvent& e)
{
    slots = proc.visibleSlots();
    dragFrom = -1;
    if ((int) slots.size() < kNumSlots && plusRect().contains (e.position)) { showAddMenu(); return; }
    const int pos = posAt (e.position.x);
    if (pos < 0) return;
    const int s = slots[(size_t) pos];
    if (e.mods.isPopupMenu()) { select (s); showSlotMenu (s); return; }
    if (ledRect (pos).expanded (4.0f).contains (e.position))
    {
        proc.setSlotValue (s, "on", isOn (s) ? 0.0f : 1.0f);
        proc.updateLatencyState();
        repaint();
        return;
    }
    if (slots.size() > 1 && closeRect (pos).contains (e.position)) { removeSlotAndSelect (s); return; }
    dragFrom = pos;
    dropPos = pos;
    dragging = false;
    select (s);
}

void EffectTabs::mouseDrag (const juce::MouseEvent& e)
{
    if (dragFrom < 0) return;
    if (! dragging && e.getDistanceFromDragStart() > 6) dragging = true;
    if (! dragging) return;
    dragX = e.position.x;
    dropPos = juce::jlimit (0, (int) slots.size() - 1, (int) (e.position.x / tabWidth()));
    repaint();
}

void EffectTabs::mouseUp (const juce::MouseEvent&)
{
    if (dragging && dragFrom >= 0 && dropPos != dragFrom)
    {
        proc.moveSlot (dragFrom, dropPos);
        proc.updateLatencyState();
    }
    dragging = false;
    dragFrom = -1;
    repaint();
}

void EffectTabs::mouseMove (const juce::MouseEvent& e)
{
    int h = posAt (e.position.x);
    if (h < 0 && (int) slots.size() < kNumSlots && plusRect().contains (e.position)) h = -2;
    if (h != hoverPos) { hoverPos = h; repaint(); }
}

void EffectTabs::mouseExit (const juce::MouseEvent&)
{
    hoverPos = -1;
    repaint();
}
} // namespace br
