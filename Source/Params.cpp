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

juce::String pid (int effect, const char* name)
{
    return juce::String (effectInfo (effect).key) + "_" + name;
}

const std::vector<SpecificParam>& specificParams (int e)
{
    static const std::vector<SpecificParam> p[NumEffects] = {
        /* Volume    */ { { "min", "Min", ParamKind::Float }, { "max", "Max", ParamKind::Float } },
        /* Filter    */ { { "type", "Type", ParamKind::Choice }, { "min", "Cutoff min", ParamKind::Float },
                          { "max", "Cutoff max", ParamKind::Float }, { "reso", "Resonance", ParamKind::Float } },
        /* Pan       */ { { "min", "Min", ParamKind::Float }, { "max", "Max", ParamKind::Float } },
        /* Width     */ { { "min", "Min", ParamKind::Float }, { "max", "Max", ParamKind::Float } },
        /* Stutter   */ { { "slice", "Slice", ParamKind::Choice }, { "roll", "Roll", ParamKind::Bool },
                          { "gate", "Gate", ParamKind::Float }, { "decay", "Decay", ParamKind::Float } },
        /* Scratch   */ { { "range", "Range", ParamKind::Choice }, { "maxspeed", "Max speed", ParamKind::Float },
                          { "tone", "Tone", ParamKind::Float }, { "level", "Level", ParamKind::Float } },
        /* Turntable */ { { "revspeed", "Rev speed", ParamKind::Float }, { "level", "Level", ParamKind::Float } },
        /* Reverse   */ { { "revmode", "Type", ParamKind::Choice } },
        /* Pitch     */ { { "min", "Min", ParamKind::Float }, { "max", "Max", ParamKind::Float } },
        /* Crush     */ { { "bits", "Bits", ParamKind::Float }, { "down", "Downsample", ParamKind::Float } },
        /* Echo      */ { { "time", "Time", ParamKind::Choice }, { "feedback", "Feedback", ParamKind::Float },
                          { "pingpong", "Ping-pong", ParamKind::Bool }, { "tone", "Tone", ParamKind::Float },
                          { "lowcut", "Low cut", ParamKind::Float }, { "duck", "Dry duck", ParamKind::Float } },
        /* Reverb    */ { { "size", "Size", ParamKind::Float }, { "damp", "Damping", ParamKind::Float },
                          { "width", "Width", ParamKind::Float }, { "lowcut", "Low cut", ParamKind::Float },
                          { "duck", "Dry duck", ParamKind::Float } },
        /* Trans     */ { { "long", "Long", ParamKind::Choice }, { "short", "Short", ParamKind::Choice },
                          { "duty", "Duty", ParamKind::Float }, { "depth", "Depth", ParamKind::Float } },
        /* Time      */ { { "rangesync", "Range = Rate", ParamKind::Bool }, { "range", "Range", ParamKind::Choice } },
    };
    return p[juce::jlimit (0, NumEffects - 1, e)];
}

namespace
{
using APF = juce::AudioParameterFloat;
using APC = juce::AudioParameterChoice;
using APB = juce::AudioParameterBool;
using API = juce::AudioParameterInt;
using Attr = juce::AudioParameterFloatAttributes;

juce::ParameterID P (int e, const char* n) { return { pid (e, n), 1 }; }
juce::String nm (int e, const char* n) { return juce::String (effectInfo (e).name) + " " + n; }

Attr percent()
{
    return Attr().withStringFromValueFunction ([] (float v, int) { return juce::String (juce::roundToInt (v * 100.0f)) + " %"; });
}
Attr hz()
{
    return Attr().withStringFromValueFunction ([] (float v, int) {
        return v >= 1000.0f ? juce::String (v / 1000.0f, 1) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz"; });
}
Attr semis()
{
    return Attr().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " st"; });
}
Attr speedX()
{
    return Attr().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2) + "x"; });
}
Attr db()
{
    return Attr().withStringFromValueFunction ([] (float v, int) { return (v > 0.0f ? "+" : "") + juce::String (v, 1) + " dB"; });
}
juce::NormalisableRange<float> freqRange (float lo, float hi)
{
    juce::NormalisableRange<float> r (lo, hi);
    r.setSkewForCentre (std::sqrt (lo * hi));
    return r;
}
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    const auto divs = divisionNames();

    layout.add (std::make_unique<APF> (juce::ParameterID { "out", 1 }, "Output", juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
                                       Attr().withStringFromValueFunction ([] (float v, int) { return "Out " + juce::String (v, 1) + " dB"; })));

    for (int e = 0; e < NumEffects; ++e)
    {
        auto grp = std::make_unique<juce::AudioProcessorParameterGroup> (effectInfo (e).key, effectInfo (e).name, "|");
        grp->addChild (std::make_unique<APB> (P (e, "on"), nm (e, "On"), false));
        grp->addChild (std::make_unique<APF> (P (e, "mix"), nm (e, "Mix"), juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f, percent()));
        grp->addChild (std::make_unique<APC> (P (e, "rate"), nm (e, "Rate"), divs, divisionIndex ("1 bar")));
        grp->addChild (std::make_unique<APC> (P (e, "mode"), nm (e, "Mode"), juce::StringArray { "Sync", "Trig", "Env" }, 0));
        grp->addChild (std::make_unique<APC> (P (e, "trigger"), nm (e, "Trigger"), juce::StringArray { "Always", "MIDI" }, 0));
        grp->addChild (std::make_unique<API> (P (e, "pattern"), nm (e, "Pattern"), 1, kNumPatterns, 1));
        grp->addChild (std::make_unique<APF> (P (e, "smooth"), nm (e, "Smooth"), juce::NormalisableRange<float> (0.0f, 200.0f, 0.0f, 0.4f), 2.0f,
                                              Attr().withStringFromValueFunction ([] (float v, int) { return juce::String (v, v < 10.0f ? 1 : 0) + " ms"; })));
        grp->addChild (std::make_unique<APB> (P (e, "mixlane"), nm (e, "Mix lane"), false));

        switch (e)
        {
            case Volume:
                grp->addChild (std::make_unique<APF> (P (e, "min"), nm (e, "Min"), juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f, percent()));
                grp->addChild (std::make_unique<APF> (P (e, "max"), nm (e, "Max"), juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f, percent()));
                break;
            case Filter:
                grp->addChild (std::make_unique<APC> (P (e, "type"), nm (e, "Type"), juce::StringArray { "Low pass", "High pass", "Band pass" }, 0));
                grp->addChild (std::make_unique<APF> (P (e, "min"), nm (e, "Cutoff min"), freqRange (20.0f, 20000.0f), 200.0f, hz()));
                grp->addChild (std::make_unique<APF> (P (e, "max"), nm (e, "Cutoff max"), freqRange (20.0f, 20000.0f), 20000.0f, hz()));
                grp->addChild (std::make_unique<APF> (P (e, "reso"), nm (e, "Resonance"), juce::NormalisableRange<float> (0.0f, 1.0f), 0.2f, percent()));
                break;
            case Pan:
                grp->addChild (std::make_unique<APF> (P (e, "min"), nm (e, "Min"), juce::NormalisableRange<float> (-1.0f, 1.0f), -1.0f, percent()));
                grp->addChild (std::make_unique<APF> (P (e, "max"), nm (e, "Max"), juce::NormalisableRange<float> (-1.0f, 1.0f), 1.0f, percent()));
                break;
            case Width:
                grp->addChild (std::make_unique<APF> (P (e, "min"), nm (e, "Min"), juce::NormalisableRange<float> (0.0f, 2.0f), 0.0f, percent()));
                grp->addChild (std::make_unique<APF> (P (e, "max"), nm (e, "Max"), juce::NormalisableRange<float> (0.0f, 2.0f), 2.0f, percent()));
                break;
            case Stutter:
                grp->addChild (std::make_unique<APC> (P (e, "slice"), nm (e, "Slice"), divs, divisionIndex ("1/16")));
                grp->addChild (std::make_unique<APB> (P (e, "roll"), nm (e, "Roll"), false));
                grp->addChild (std::make_unique<APF> (P (e, "gate"), nm (e, "Gate"), juce::NormalisableRange<float> (0.05f, 1.0f), 1.0f, percent()));
                grp->addChild (std::make_unique<APF> (P (e, "decay"), nm (e, "Decay"), juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f, percent()));
                break;
            case Scratch:
                grp->addChild (std::make_unique<APC> (P (e, "range"), nm (e, "Range"), divs, divisionIndex ("1/4")));
                grp->addChild (std::make_unique<APF> (P (e, "maxspeed"), nm (e, "Max speed"), juce::NormalisableRange<float> (1.0f, 8.0f, 0.01f), 3.0f, speedX()));
                grp->addChild (std::make_unique<APF> (P (e, "tone"), nm (e, "Tone"), freqRange (1000.0f, 20000.0f), 9000.0f, hz()));
                grp->addChild (std::make_unique<APF> (P (e, "level"), nm (e, "Level"), juce::NormalisableRange<float> (-24.0f, 6.0f, 0.1f), 0.0f, db()));
                break;
            case Turntable:
                grp->addChild (std::make_unique<APF> (P (e, "revspeed"), nm (e, "Rev speed"), juce::NormalisableRange<float> (0.5f, 4.0f), 2.0f, speedX()));
                grp->addChild (std::make_unique<APF> (P (e, "level"), nm (e, "Level"), juce::NormalisableRange<float> (-24.0f, 6.0f, 0.1f), 0.0f, db()));
                break;
            case Reverse:
                grp->addChild (std::make_unique<APC> (P (e, "revmode"), nm (e, "Type"), juce::StringArray { "Sur place", "CDJ" }, 0));
                break;
            case Pitch:
                grp->addChild (std::make_unique<APF> (P (e, "min"), nm (e, "Min"), juce::NormalisableRange<float> (-24.0f, 24.0f, 0.01f), -12.0f, semis()));
                grp->addChild (std::make_unique<APF> (P (e, "max"), nm (e, "Max"), juce::NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 12.0f, semis()));
                break;
            case Crush:
                grp->addChild (std::make_unique<APF> (P (e, "bits"), nm (e, "Bits"), juce::NormalisableRange<float> (1.0f, 16.0f, 0.1f), 4.0f,
                                                      Attr().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " bits"; })));
                grp->addChild (std::make_unique<APF> (P (e, "down"), nm (e, "Downsample"), juce::NormalisableRange<float> (1.0f, 64.0f, 0.1f, 0.5f), 12.0f,
                                                      Attr().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + "x"; })));
                break;
            case Echo:
                grp->addChild (std::make_unique<APC> (P (e, "time"), nm (e, "Time"), divs, divisionIndex ("1/8D")));
                grp->addChild (std::make_unique<APF> (P (e, "feedback"), nm (e, "Feedback"), juce::NormalisableRange<float> (0.0f, 0.98f), 0.55f, percent()));
                grp->addChild (std::make_unique<APB> (P (e, "pingpong"), nm (e, "Ping-pong"), true));
                grp->addChild (std::make_unique<APF> (P (e, "tone"), nm (e, "Tone"), freqRange (500.0f, 20000.0f), 7000.0f, hz()));
                grp->addChild (std::make_unique<APF> (P (e, "lowcut"), nm (e, "Low cut"), freqRange (20.0f, 2000.0f), 150.0f, hz()));
                grp->addChild (std::make_unique<APF> (P (e, "duck"), nm (e, "Dry duck"), juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f, percent()));
                break;
            case Reverb:
                grp->addChild (std::make_unique<APF> (P (e, "size"), nm (e, "Size"), juce::NormalisableRange<float> (0.0f, 1.0f), 0.8f, percent()));
                grp->addChild (std::make_unique<APF> (P (e, "damp"), nm (e, "Damping"), juce::NormalisableRange<float> (0.0f, 1.0f), 0.4f, percent()));
                grp->addChild (std::make_unique<APF> (P (e, "width"), nm (e, "Width"), juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f, percent()));
                grp->addChild (std::make_unique<APF> (P (e, "lowcut"), nm (e, "Low cut"), freqRange (20.0f, 2000.0f), 250.0f, hz()));
                grp->addChild (std::make_unique<APF> (P (e, "duck"), nm (e, "Dry duck"), juce::NormalisableRange<float> (0.0f, 1.0f), 0.0f, percent()));
                break;
            case Trans:
                grp->addChild (std::make_unique<APC> (P (e, "long"), nm (e, "Long"), divs, divisionIndex ("1/4")));
                grp->addChild (std::make_unique<APC> (P (e, "short"), nm (e, "Short"), divs, divisionIndex ("1/32")));
                grp->addChild (std::make_unique<APF> (P (e, "duty"), nm (e, "Duty"), juce::NormalisableRange<float> (0.05f, 0.95f), 0.5f, percent()));
                grp->addChild (std::make_unique<APF> (P (e, "depth"), nm (e, "Depth"), juce::NormalisableRange<float> (0.0f, 1.0f), 1.0f, percent()));
                break;
            case Time:
                grp->addChild (std::make_unique<APB> (P (e, "rangesync"), nm (e, "Range = Rate"), true));
                grp->addChild (std::make_unique<APC> (P (e, "range"), nm (e, "Range"), divs, divisionIndex ("1 bar")));
                break;
            default: break;
        }
        layout.add (std::move (grp));
    }
    return layout;
}
} // namespace br
