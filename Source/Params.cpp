#include "Params.h"

namespace br
{
static const EffectInfo kEffects[NumEffects] = {
    { "volume",    "Volume",    0xff4fd1c5, "Max",        "Min" },
    { "filter",    "Filter",    0xff5b8def, "Cutoff max", "Cutoff min" },
    { "pan",       "Pan",       0xff9f7aea, "Max (R)",    "Min (L)" },
    { "width",     "Width",     0xffd53f8c, "Max",        "Min" },
    { "stutter",   "Stutter",   0xfff56565, "ON",         "OFF" },
    { "scratch",   "Scratch",   0xffed8936, "Passé (range)", "Live" },
    { "turntable", "Turntable", 0xffecc94b, "+1x",        "-Rev speed (milieu = stop)" },
    { "reverse",   "Reverse",   0xff48bb78, "ON",         "OFF" },
    { "pitch",     "Pitch",     0xff38b2ac, "Max",        "Min" },
    { "crush",     "Crush",     0xffa0aec0, "100%",       "0%" },
    { "echo",      "Echo",      0xff667eea, "Send 100%",  "Send 0%" },
    { "reverb",    "Reverb",    0xffb794f4, "Send 100%",  "Send 0%" },
    { "trans",     "Trans",     0xfffc8181, "Court (Short)", "OFF" },
    { "time",      "Time",      0xfff6ad55, "Range en arrière", "Live" },
};

juce::String noteName (int note)
{
    static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (n[note % 12]) + juce::String (note / 12 - 2);
}

const EffectInfo& effectInfo (int id) { return kEffects[juce::jlimit (0, NumEffects - 1, id)]; }

int effectFromKey (const juce::String& key)
{
    for (int e = 0; e < NumEffects; ++e)
        if (key == kEffects[e].key) return e;
    return -1;
}

const std::vector<Division>& divisions()
{
    static const std::vector<Division> d = {
        { "8 bars", 32.0 }, { "4 bars", 16.0 }, { "2 bars", 8.0 }, { "1 bar", 4.0 },
        { "1/2", 2.0 }, { "1/2T", 4.0 / 3.0 }, { "1/4D", 1.5 }, { "1/4", 1.0 }, { "1/4T", 2.0 / 3.0 },
        { "1/8D", 0.75 }, { "1/8", 0.5 }, { "1/8T", 1.0 / 3.0 }, { "1/16D", 0.375 }, { "1/16", 0.25 },
        { "1/16T", 1.0 / 6.0 }, { "1/32", 0.125 }, { "1/64", 0.0625 }
    };
    return d;
}

juce::StringArray divisionNames()
{
    juce::StringArray s;
    for (auto& d : divisions()) s.add (d.name);
    return s;
}

int divisionIndex (const char* name)
{
    auto& d = divisions();
    for (size_t i = 0; i < d.size(); ++i)
        if (juce::String (d[i].name) == name) return (int) i;
    return 3;
}

juce::String legacyPid (int effect, const char* name)
{
    return juce::String (effectInfo (effect).key) + "_" + name;
}

juce::String slotPid (int slot, const juce::String& name) { return "s" + juce::String (slot + 1) + "_" + name; }
juce::String genericPid (int slot, int k) { return "s" + juce::String (slot + 1) + "_p" + juce::String (k + 1); }

const juce::StringArray& commonParamNames()
{
    static const juce::StringArray n { "on", "mix", "rate", "mode", "trigger", "pattern", "smooth", "mixlane" };
    return n;
}
bool isCommonParam (const juce::String& name) { return commonParamNames().contains (name); }

juce::String SpecDef::textFor (float v) const
{
    if (kind == ParamKind::Bool) return v > 0.5f ? "On" : "Off";
    if (kind == ParamKind::Choice) return choices[juce::jlimit (0, choices.size() - 1, juce::roundToInt (v))];
    return text ? text (v) : juce::String (v, 2);
}

float SpecDef::parse (const juce::String& s) const
{
    if (kind == ParamKind::Bool) return (s.trim().equalsIgnoreCase ("on") || s.getFloatValue() > 0.5f) ? 1.0f : 0.0f;
    if (kind == ParamKind::Choice)
    {
        const int i = choices.indexOf (s.trim(), true);
        return i >= 0 ? (float) i : (float) s.getIntValue();
    }
    auto t = s.trim();
    float v = t.getFloatValue();
    if (t.endsWithIgnoreCase ("khz")) v *= 1000.0f;
    else if (t.endsWith ("%")) v *= 0.01f;
    return range.snapToLegalValue (v);
}

namespace
{
using Txt = std::function<juce::String (float)>;
Txt percent() { return [] (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; }; }
Txt hz() { return [] (float v) { return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; }; }
Txt semis() { return [] (float v) { return juce::String (v, 1) + " st"; }; }
Txt speedX() { return [] (float v) { return juce::String (v, 2) + "x"; }; }
Txt db() { return [] (float v) { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; }; }

juce::NormalisableRange<float> lin (float lo, float hi, float step = 0.0f) { return { lo, hi, step }; }
juce::NormalisableRange<float> freqRange (float lo, float hi)
{
    juce::NormalisableRange<float> r (lo, hi);
    r.setSkewForCentre (std::sqrt (lo * hi));
    return r;
}
juce::NormalisableRange<float> steps (int n) { return { 0.0f, (float) juce::jmax (1, n - 1), 1.0f }; }

SpecDef F (const char* id, const char* label, juce::NormalisableRange<float> r, float def, Txt t)
{
    return { id, label, ParamKind::Float, r, def, {}, std::move (t) };
}
SpecDef C (const char* id, const char* label, juce::StringArray choices, int def)
{
    return { id, label, ParamKind::Choice, steps (choices.size()), (float) def, choices, {} };
}
SpecDef B (const char* id, const char* label, bool def)
{
    return { id, label, ParamKind::Bool, steps (2), def ? 1.0f : 0.0f, {}, {} };
}
SpecDef D (const char* id, const char* label, const char* def) { return C (id, label, divisionNames(), divisionIndex (def)); }
} // namespace

const std::vector<SpecDef>& specDefs (int e)
{
    static const std::vector<std::vector<SpecDef>> all = [] {
        std::vector<std::vector<SpecDef>> p ((size_t) NumEffects);
        p[Volume]    = { F ("min", "Min", lin (0, 1), 0.0f, percent()), F ("max", "Max", lin (0, 1), 1.0f, percent()) };
        p[Filter]    = { C ("type", "Type", { "Low pass", "High pass", "Band pass", "Notch", "LP 24", "HP 24",
                                              "Comb +", "Comb -", "Flanger", "Phaser" }, 0),
                         F ("min", "Cutoff min", freqRange (20, 20000), 200.0f, hz()),
                         F ("max", "Cutoff max", freqRange (20, 20000), 20000.0f, hz()),
                         F ("reso", "Reso / Fdbk", lin (0, 1), 0.2f, percent()) };
        p[Pan]       = { F ("min", "Min", lin (-1, 1), -1.0f, percent()), F ("max", "Max", lin (-1, 1), 1.0f, percent()) };
        p[Width]     = { F ("min", "Min", lin (0, 2), 0.0f, percent()), F ("max", "Max", lin (0, 2), 2.0f, percent()) };
        p[Stutter]   = { D ("slice", "Slice", "1/16"), B ("roll", "Roll", false),
                         F ("gate", "Gate", lin (0.05f, 1), 1.0f, percent()), F ("decay", "Decay", lin (0, 1), 0.0f, percent()) };
        p[Scratch]   = { D ("range", "Range", "1/4"), F ("maxspeed", "Max speed", lin (1, 8, 0.01f), 3.0f, speedX()),
                         F ("tone", "Tone", freqRange (1000, 20000), 9000.0f, hz()), F ("level", "Level", lin (-24, 6, 0.1f), 0.0f, db()) };
        p[Turntable] = { F ("revspeed", "Rev speed", lin (0.5f, 4), 2.0f, speedX()), F ("level", "Level", lin (-24, 6, 0.1f), 0.0f, db()) };
        p[Reverse]   = { C ("revmode", "Type", { "Sur place", "CDJ" }, 0) };
        p[Pitch]     = { F ("min", "Min", lin (-24, 24, 0.01f), -12.0f, semis()), F ("max", "Max", lin (-24, 24, 0.01f), 12.0f, semis()) };
        juce::NormalisableRange<float> down (1, 64, 0.1f, 0.5f);
        p[Crush]     = { F ("bits", "Bits", lin (1, 16, 0.1f), 4.0f, [] (float v) { return juce::String (v, 1) + " bits"; }),
                         F ("down", "Downsample", down, 12.0f, [] (float v) { return juce::String (v, 1) + "x"; }) };
        p[Echo]      = { D ("time", "Time", "1/8D"), F ("feedback", "Feedback", lin (0, 0.98f), 0.55f, percent()),
                         B ("pingpong", "Ping-pong", true), F ("tone", "Tone", freqRange (500, 20000), 7000.0f, hz()),
                         F ("lowcut", "Low cut", freqRange (20, 2000), 150.0f, hz()), F ("duck", "Dry duck", lin (0, 1), 0.0f, percent()) };
        p[Reverb]    = { F ("size", "Size", lin (0, 1), 0.8f, percent()), F ("damp", "Damping", lin (0, 1), 0.4f, percent()),
                         F ("width", "Width", lin (0, 1), 1.0f, percent()), F ("lowcut", "Low cut", freqRange (20, 2000), 250.0f, hz()),
                         F ("duck", "Dry duck", lin (0, 1), 0.0f, percent()) };
        p[Trans]     = { D ("long", "Long", "1/4"), D ("short", "Short", "1/32"),
                         F ("duty", "Duty", lin (0.05f, 0.95f), 0.5f, percent()), F ("depth", "Depth", lin (0, 1), 1.0f, percent()) };
        p[Time]      = { B ("rangesync", "Range = Rate", true), D ("range", "Range", "1 bar") };
        for (auto& v : p) { jassert ((int) v.size() <= kNumGeneric); juce::ignoreUnused (v); }
        return p;
    }();
    return all[(size_t) juce::jlimit (0, NumEffects - 1, e)];
}

int specIndex (int type, const juce::String& id)
{
    if (type < 0 || type >= NumEffects) return -1;
    const auto& d = specDefs (type);
    for (int i = 0; i < (int) d.size(); ++i)
        if (id == d[(size_t) i].id) return i;
    return -1;
}

namespace
{
using APF = juce::AudioParameterFloat;
using APC = juce::AudioParameterChoice;
using APB = juce::AudioParameterBool;
using API = juce::AudioParameterInt;
using Attr = juce::AudioParameterFloatAttributes;
juce::ParameterID P (const juce::String& id) { return { id, 2 }; }
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createLayout (const SlotTypes& types)
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    const auto divs = divisionNames();

    layout.add (std::make_unique<APF> (juce::ParameterID { "out", 1 }, "Output", juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
                                       Attr().withStringFromValueFunction ([] (float v, int) { return "Out " + juce::String (v, 1) + " dB"; })));

    for (int s = 0; s < kNumSlots; ++s)
    {
        const juce::String n = juce::String (s + 1) + " ";
        auto grp = std::make_unique<juce::AudioProcessorParameterGroup> ("slot" + juce::String (s + 1), "Slot " + juce::String (s + 1), "|");
        grp->addChild (std::make_unique<APB> (P (slotPid (s, "on")), n + "On", false));
        grp->addChild (std::make_unique<APF> (P (slotPid (s, "mix")), n + "Mix", juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f,
                                              Attr().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; })));
        grp->addChild (std::make_unique<APC> (P (slotPid (s, "rate")), n + "Rate", divs, divisionIndex ("1 bar")));
        grp->addChild (std::make_unique<APC> (P (slotPid (s, "mode")), n + "Mode", juce::StringArray { "Sync", "Trig", "Env" }, 0));
        grp->addChild (std::make_unique<APC> (P (slotPid (s, "trigger")), n + "Trigger", juce::StringArray { "Always", "MIDI" }, 0));
        grp->addChild (std::make_unique<API> (P (slotPid (s, "pattern")), n + "Pattern", 1, kNumPatterns, 1));
        grp->addChild (std::make_unique<APF> (P (slotPid (s, "smooth")), n + "Smooth", juce::NormalisableRange<float> (0.0f, 200.0f, 0.0f, 0.4f), 2.0f,
                                              Attr().withStringFromValueFunction ([] (float v, int) { return juce::String (v, v < 10.0f ? 1 : 0) + " ms"; })));
        grp->addChild (std::make_unique<APB> (P (slotPid (s, "mixlane")), n + "Mix lane", false));

        for (int k = 0; k < kNumGeneric; ++k)
        {
            const auto* typesPtr = &types;
            auto spec = [typesPtr, s, k] () -> const SpecDef* {
                const int t = (*typesPtr)[(size_t) s].load();
                if (t < 0) return nullptr;
                const auto& d = specDefs (t);
                return k < (int) d.size() ? &d[(size_t) k] : nullptr;
            };
            auto attr = Attr()
                .withStringFromValueFunction ([spec] (float v, int) {
                    if (auto* d = spec()) return d->textFor (d->fromNorm (v));
                    return juce::String ("-");
                })
                .withValueFromStringFunction ([spec] (const juce::String& t) {
                    if (auto* d = spec()) return d->toNorm (d->parse (t));
                    return t.getFloatValue();
                });
            grp->addChild (std::make_unique<APF> (P (genericPid (s, k)), n + "Param " + juce::String (k + 1),
                                                  juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f, attr));
        }
        layout.add (std::move (grp));
    }
    return layout;
}
} // namespace br
