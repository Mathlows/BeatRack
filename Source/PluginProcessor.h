#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Params.h"
#include "CurveBank.h"
#include "DSP/Effects.h"
#include <array>
#include <atomic>

namespace br
{
class BeatRackProcessor : public juce::AudioProcessor
{
public:
    BeatRackProcessor();
    ~BeatRackProcessor() override = default;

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

    void handleMidi (const juce::MidiMessage& m);
    static juce::uint64 encodeOrder (const std::array<int, NumEffects>& o);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BeatRackProcessor)
};
} // namespace br
