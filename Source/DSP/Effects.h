#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <memory>

namespace br
{
// État de modulation d'un effet pour un échantillon.
struct Mod
{
    float main = 0.0f;     // courbe principale (lissée), 0..1
    float mainRaw = 0.0f;  // courbe principale brute (non lissée)
    float smoothCoef = 1.0f; // coefficient du lissage (paramètre Smooth)
    float mixLane = 1.0f;  // courbe de mix (lissée), 0..1 (1 si mix lane désactivée)
    float presence = 1.0f; // on/off + gate MIDI, lissé 0..1
    float mix = 1.0f;      // paramètre Mix
    bool active = false;   // effet allumé ET (trigger Always OU note MIDI tenue)
    bool retrig = false;   // note MIDI reçue sur cet échantillon
    bool wrapped = false;  // la courbe vient de reboucler (début de cycle)
    double ppq = 0.0;      // position dans le morceau (en noires) de cet échantillon
    double cycleBeats = 4.0; // longueur de la courbe (Rate), en noires

    float amount() const noexcept { return presence * mix * mixLane; }
};

// Valeur réelle d'un paramètre spécifique (stocké normalisé dans un paramètre générique du slot)
struct PV
{
    std::atomic<float>* norm = nullptr;
    juce::NormalisableRange<float> range;
    float load() const noexcept { return range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, norm->load (std::memory_order_relaxed))); }
};

class Effect
{
public:
    int type = -1;
    std::vector<std::unique_ptr<PV>> params;   // possédés par l'effet

    virtual ~Effect() = default;
    virtual void prepare (double sampleRate) { sr = sampleRate; }
    virtual void reset() {}
    virtual void block (double samplesPerBeat) { spb = samplesPerBeat; }   // lecture des paramètres
    virtual void process (float& l, float& r, const Mod& m) = 0;
    virtual void idle (float, float) {}  // effet éteint : alimente quand même les buffers d'historique

protected:
    double sr = 44100.0, spb = 22050.0;
    static inline void blend (float& l, float& r, float wl, float wr, float amt) noexcept
    {
        l += (wl - l) * amt;
        r += (wr - r) * amt;
    }
};

std::unique_ptr<Effect> createEffect (int type, int slot, juce::AudioProcessorValueTreeState& apvts);
} // namespace br
