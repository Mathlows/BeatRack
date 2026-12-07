#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../PluginProcessor.h"
#include "CurveEditor.h"
#include "EffectTabs.h"
#include "Style.h"
#include "../PresetManager.h"
#include "../Updater.h"
#include <optional>

namespace br
{
class MidiMapOverlay : public juce::Component
{
public:
    explicit MidiMapOverlay (BeatRackProcessor& p) : proc (p) {}
    BeatRackProcessor& proc;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { setVisible (false); }
};

class BeatRackEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit BeatRackEditor (BeatRackProcessor&);
    ~BeatRackEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // utilisé par les tests (captures d'écran)
    void showEffect (int slot, int l = kLaneMain) { selectEffect (slot); setLane (l); }

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    BeatRackProcessor& proc;
    BeatRackLookAndFeel lnf;

    EffectTabs tabs;
    CurveEditor curve;

    juce::TextButton laneMain { "Shape" }, laneMix { "Mix" };
    juce::ToggleButton mixLaneToggle { "Mix lane" };
    std::array<juce::TextButton, kNumPatterns> patternBtns;
    juce::TextButton copyBtn { "Copy" }, pasteBtn { "Paste" };

    std::array<juce::TextButton, 5> toolBtns;
    juce::TextButton gridMinus { "-" }, gridPlus { "+" }, gridYMinus { "-" }, gridYPlus { "+" };
    juce::Label gridLabel, gridYLabel;
    juce::ToggleButton scopeBtn { "Scope" };
    juce::ToggleButton snapBtn { "Snap" };
    juce::TextButton shapesBtn { "Shapes" }, flipHBtn { "Retourner" }, flipVBtn { "Inverser" },
                     shiftL { "<" }, shiftR { ">" }, undoBtn { "Undo" }, clearBtn { "Clear" };

    // Presets
    PresetManager presets;
    juce::TextButton gPrev { "<" }, gNext { ">" }, gName, gSave { "Save" };
    juce::TextButton fxPresetBtn, fxSaveBtn { "Save" };
    int lastPresetVersion = -1, lastPresetEffect = -1;
    void showGlobalMenu();
    void showEffectMenu();
    void askName (const juce::String& title, const juce::String& initial, std::function<void (juce::String)> done);
    void confirm (const juce::String& title, const juce::String& message, const juce::String& okText, std::function<void()> onOk);
    void saveGlobalAs();
    void saveEffectAs();
    void refreshPresetLabels();
    juce::Rectangle<int> descArea;

    juce::Slider outKnob;
    juce::TextButton midiBtn { "MIDI map" };
    juce::TextButton updateBtn;
    bool updateBusy = false;
    void refreshUpdateButton();
    void onUpdateClicked();
    void offerUpdate (const ReleaseInfo& r);
    std::unique_ptr<SliderAttachment> outAtt;
    std::unique_ptr<ButtonAttachment> mixLaneAtt;

    struct Control
    {
        std::unique_ptr<juce::Label> label;
        std::unique_ptr<juce::Component> comp;
        std::unique_ptr<SliderAttachment> sa;
        std::unique_ptr<ComboAttachment> ca;
        std::unique_ptr<ButtonAttachment> ba;
        std::unique_ptr<juce::ParameterAttachment> pa;
        bool wide = false;
    };
    std::vector<Control> controls;

    MidiMapOverlay overlay { proc };
    juce::TooltipWindow tooltipWindow { this, 500 };

    int effect = 0, lane = kLaneMain;   // effect = slot affiché
    int shownType = -1;
    int type() const { return juce::jmax (0, proc.getSlotType (effect)); }
    bool shownLatency = false;
    std::optional<std::pair<Curve, Curve>> clipboard;
    juce::Rectangle<int> headerArea, controlsArea, toolbarArea;

    void selectEffect (int e);
    void setLane (int l);
    void buildControls();
    void addControl (const juce::String& paramId, const juce::String& label, ParamKind kind, const SpecDef* spec = nullptr);
    void showShapesMenu();
    Curve neutralCurve() const;
    void timerCallback() override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatRackEditor)
};
} // namespace br
