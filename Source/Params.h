#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>

namespace br
{
// Les littéraux du code source sont en UTF-8 : toujours passer par ici pour du texte accentué.
inline juce::String u8s (const char* s) { return juce::String::fromUTF8 (s); }

// Types d'effets disponibles dans le menu "+"
enum EffectId
{
    Volume = 0, Filter, Pan, Width, Stutter, Scratch, Turntable, Reverse, Pitch, Crush, Echo, Reverb,
    Trans,
    Time,
    NumEffects
};

// La chaîne est faite de 12 emplacements (slots). Chaque slot contient un effet de n'importe quel type
// (le même type peut être utilisé plusieurs fois). Le nombre de paramètres est fixe pour l'hôte :
// chaque slot a ses paramètres communs + 6 paramètres génériques dont le sens dépend du type.
constexpr int kNumSlots    = 12;
constexpr int kNumGeneric  = 6;
constexpr int kNoEffect    = -1;

constexpr int kNumPatterns = 8;
constexpr int kNumLanes    = 2;   // 0 = courbe principale, 1 = courbe de mix (dry/wet)
constexpr int kLaneMain    = 0;
constexpr int kLaneMix     = 1;

enum LfoMode     { ModeSync = 0, ModeTrig, ModeEnv };
enum TriggerMode { TrigAlways = 0, TrigMidi };
enum ReverseMode { RevInPlace = 0, RevCdj };
enum FilterType  { FltLP = 0, FltHP, FltBP, FltNotch, FltLP24, FltHP24, FltCombPlus, FltCombMinus, FltFlanger, FltPhaser, NumFilterTypes };

// Latence ajoutée par le Reverse "sur place" (anticipation) : longueur max d'un passage inversé.
constexpr double kLookaheadSeconds = 2.0;

struct EffectInfo
{
    const char* key;          // identifiant (presets, état)
    const char* name;         // nom affiché
    juce::uint32 colour;      // ARGB
    const char* laneTop;      // légende haut de la courbe
    const char* laneBottom;   // légende bas de la courbe
};

const EffectInfo& effectInfo (int type);
int effectFromKey (const juce::String& key);   // -1 si inconnu

struct Division { const char* name; double beats; };
const std::vector<Division>& divisions();
juce::StringArray divisionNames();
int divisionIndex (const char* name);

// Paramètres communs à tous les slots
enum class ParamKind { Float, Choice, Bool };
const juce::StringArray& commonParamNames();   // on, mix, rate, mode, trigger, pattern, smooth, mixlane
bool isCommonParam (const juce::String& name);

// Paramètre propre à un type d'effet, stocké dans un paramètre générique du slot (valeur normalisée 0..1)
struct SpecDef
{
    const char* id;
    const char* label;
    ParamKind kind;
    juce::NormalisableRange<float> range;
    float def;
    juce::StringArray choices;
    std::function<juce::String (float)> text;

    float toNorm (float real) const { return range.convertTo0to1 (range.snapToLegalValue (real)); }
    float fromNorm (float n) const { return range.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, n)); }
    juce::String textFor (float real) const;
    float parse (const juce::String& s) const;   // texte -> valeur réelle
};
const std::vector<SpecDef>& specDefs (int type);
int specIndex (int type, const juce::String& id);   // -1 si absent

// IDs des paramètres de slot : "s3_mix", "s3_p1"...
juce::String slotPid (int slot, const juce::String& commonName);
juce::String genericPid (int slot, int k);

// Ancien format (v0.4 et avant) : "stutter_gate"
juce::String legacyPid (int type, const char* name);

using SlotTypes = std::array<std::atomic<int>, kNumSlots>;
juce::AudioProcessorValueTreeState::ParameterLayout createLayout (const SlotTypes& types);

// Notes MIDI : note % 12 = position de l'onglet (C = 1er onglet), octave = pattern (C0 = pattern 1 ... C7 = pattern 8).
// Notes sous C0 (et au-dessus de B7) : relance sans changer de pattern.
constexpr int kFirstPatternNote = 24;
inline void noteToSlot (int note, int& pos, int& pattern)
{
    pos = note % 12;
    pattern = note >= kFirstPatternNote ? (note - kFirstPatternNote) / 12 : -1;
    if (pattern >= kNumPatterns) pattern = -1;
}
juce::String noteName (int note);   // nom Ableton (C3 = 60)
} // namespace br
