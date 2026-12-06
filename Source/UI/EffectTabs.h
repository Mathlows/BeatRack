#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"

namespace br
{
// Barre d'onglets : clic = sélection, clic sur la LED = on/off, glisser = réordonner la chaîne.
class EffectTabs : public juce::Component, private juce::Timer
{
public:
    explicit EffectTabs (BeatRackProcessor& p);
    ~EffectTabs() override;

    std::function<void (int effect)> onSelect;
    void setSelected (int e) { selected = e; repaint(); }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    BeatRackProcessor& proc;
    int selected = 0;
    int dragFrom = -1, dropPos = -1;
    float dragX = 0.0f;
    bool dragging = false;

    juce::Rectangle<float> tabRect (int pos) const;
    juce::Rectangle<float> ledRect (int pos) const;
    int posAt (float x) const;
    bool isOn (int e) const;
    void timerCallback() override { repaint(); }
};
} // namespace br
