#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace br
{
// Les littéraux du code source sont en UTF-8 : toujours passer par ici pour du texte accentué.
inline juce::String u8s (const char* s) { return juce::String::fromUTF8 (s); }

// L'ordre des IDs = la note MIDI dans l'octave (C = Volume ... B = Reverb).
enum EffectId
{
    Volume = 0, Filter, Pan, Width, Stutter, Scratch, Turntable, Reverse, Pitch, Crush, Echo, Reverb,
    NumEffects
};

constexpr int kNumPatterns = 8;
constexpr int kNumLanes    = 2;   // 0 = courbe principale, 1 = courbe de mix (dry/wet)
constexpr int kLaneMain    = 0;
constexpr int kLaneMix     = 1;

enum LfoMode     { ModeSync = 0, ModeTrig, ModeEnv };
enum TriggerMode { TrigAlways = 0, TrigMidi };

struct EffectInfo
{
    const char* key;          // préfixe des paramètres
    const char* name;         // nom affiché
    juce::uint32 colour;      // ARGB
    const char* laneTop;      // légende haut de la courbe
    const char* laneBottom;   // légende bas de la courbe
};

const EffectInfo& effectInfo (int id);

struct Division { const char* name; double beats; };
const std::vector<Division>& divisions();
juce::StringArray divisionNames();
int divisionIndex (const char* name);

juce::String pid (int effect, const char* name);   // ex: "stutter_rate"

// Paramètre "spécifique" d'un effet, utilisé par l'UI pour construire la barre de contrôles.
enum class ParamKind { Float, Choice, Bool };
struct SpecificParam { const char* id; const char* label; ParamKind kind; };
const std::vector<SpecificParam>& specificParams (int effect);

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

// Notes MIDI : note % 12 = effet, (note - 24) / 12 = pattern (C0..C7 dans Ableton).
constexpr int kFirstPatternNote = 24;
} // namespace br
