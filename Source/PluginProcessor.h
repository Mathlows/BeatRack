#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Params.h"
#include "CurveBank.h"
#include "DSP/Effects.h"
#include "DSP/History.h"
#include <array>
#include <atomic>

namespace br
{
class BeatRackProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    BeatRackProcessor();
    ~BeatRackProcessor() override { stopTimer(); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "BeatRack"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // État complet (preset global) et état d'un effet (preset d'effet). Thread UI.
    juce::ValueTree createStateTree();
    void applyStateTree (const juce::ValueTree& state, bool restoreUi);
    juce::ValueTree createEffectTree (int effect);
    bool applyEffectTree (int effect, const juce::ValueTree& tree);
    void syncPatternsFromParams();   // après un chargement : aligne les patterns joués sur les paramètres

    // Nom des presets chargés (affichage, sauvegardé avec le projet)
    struct PresetNames
    {
        juce::String global;
        std::array<juce::String, NumEffects> fx;
        std::atomic<int> version { 0 };   // incrémenté à chaque chargement
    } presetNames;

    //==============================================================================
    juce::AudioProcessorValueTreeState apvts;
    CurveBank curves;

    // Ordre de la chaîne : position -> id d'effet (12 x 4 bits dans un entier atomique)
    std::array<int, NumEffects> getOrder() const;
    void setOrder (const std::array<int, NumEffects>& o);
    void moveEffect (int fromPos, int toPos);

    // Pattern actuellement joué (choisi par le paramètre ou par MIDI)
    int getCurrentPattern (int e) const { return rt[(size_t) e].patternUi.load(); }
    void selectPattern (int e, int p);   // thread UI

    // Infos pour l'affichage
    struct Meter { std::atomic<float> phase { 0 }, main { 0 }, mix { 1 }; std::atomic<bool> active { false }; };
    std::array<Meter, NumEffects> meters;

    // UI : effet / lane affichés (sauvegardés avec le projet)
    std::atomic<int> uiEffect { 0 };

    // Reverse "sur place" : active la latence d'anticipation si besoin (thread UI / timer)
    void updateLatencyState();
    bool isLookaheadActive() const { return lookaheadOn.load(); }

private:
    struct Runtime
    {
        double phase = 0.0;
        int pattern = 0;
        int lastPatternParam = -1;
        int held = 0;
        bool retrigPending = false;
        float mainSm = 0.0f, mixSm = 1.0f;
        float presence = 0.0f;
        std::atomic<int> patternUi { 0 };
        std::atomic<int> patternRequest { -1 };
        std::atomic<float>* on = nullptr, *mix = nullptr, *rate = nullptr, *mode = nullptr, *trigger = nullptr,
                          *patternP = nullptr, *smooth = nullptr, *mixlane = nullptr;
    };
    std::array<Runtime, NumEffects> rt;
    std::array<std::unique_ptr<Effect>, NumEffects> fx;
    std::atomic<juce::uint64> orderBits { 0 };
    std::atomic<float>* outGain = nullptr;

    double sr = 44100.0;
    double internalPpq = 0.0;
    float presenceStep = 0.001f;
    float outSm = 1.0f;

    // --- Anticipation (Reverse sur place) ---
    std::atomic<bool> lookaheadOn { false };
    bool lastLookahead = false;
    int laSamples = 88200;
    History pre;                                   // entrée brute, en avance de laSamples
    struct RevEvent { long long t; bool start; };
    std::array<RevEvent, 512> revEvents {};
    int revHead = 0, revCount = 0;
    struct DelayedNote { long long t; int effect, pattern; bool on; };
    std::array<DelayedNote, 1024> delayed {};
    int delHead = 0, delCount = 0;
    bool aheadGate = false, inRegion = false;
    long long regTs = 0, regTe = 0;
    float revPresence = 0.0f;
    long long nextEventTime (long long ts) const;
    void timerCallback() override { updateLatencyState(); }

    void applyNote (int effect, int pattern, bool on);
    void allNotesOff();
    static juce::uint64 encodeOrder (const std::array<int, NumEffects>& o);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatRackProcessor)
};
} // namespace br
