#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"

namespace br
{
// Barre d'onglets = la chaîne d'effets.
// Clic = sélection, clic sur la LED = on/off, glisser = réordonner, "+" = ajouter un effet,
// "x" (survol) = retirer, clic droit = dupliquer / remplacer / retirer.
class EffectTabs : public juce::Component, private juce::Timer
{
public:
    explicit EffectTabs (BeatRackProcessor& p);
    ~EffectTabs() override;

    std::function<void (int slot)> onSelect;
    void setSelected (int s) { selected = s; repaint(); }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    void showAddMenu();

private:
    BeatRackProcessor& proc;
    int selected = 0;
    int dragFrom = -1, dropPos = -1, hoverPos = -1;
    float dragX = 0.0f;
    bool dragging = false;
    std::vector<int> slots;   // slots visibles (mis à jour au paint / clic)

    static constexpr float kPlusW = 40.0f;
    float tabWidth() const;
    juce::Rectangle<float> tabRect (int pos) const;
    juce::Rectangle<float> ledRect (int pos) const;
    juce::Rectangle<float> closeRect (int pos) const;
    juce::Rectangle<float> plusRect() const;
    int posAt (float x) const;   // -1 si hors des onglets
    bool isOn (int slot) const;
    juce::String tabName (int slot) const;
    void showSlotMenu (int slot);
    void select (int slot);
    void removeSlotAndSelect (int slot);
    void timerCallback() override { repaint(); }
};

juce::PopupMenu effectTypeMenu (int idOffset);   // liste des types d'effet (ids = idOffset + type)
} // namespace br
