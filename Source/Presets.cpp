#include "Presets.h"
#include "Params.h"

namespace br
{
namespace
{
constexpr float kSineBend = 0.147f;

Curve sine (float lo = 0.0f, float hi = 1.0f, int cycles = 1)
{
    Curve c;
    c.pts.clear();
    const float mid = (lo + hi) * 0.5f;
    for (int i = 0; i < cycles; ++i)
    {
        const float o = (float) i / (float) cycles, w = 1.0f / (float) cycles;
        c.pts.push_back ({ o, mid, kSineBend });
        c.pts.push_back ({ o + w * 0.25f, hi, kSineBend });
        c.pts.push_back ({ o + w * 0.5f, mid, -kSineBend });
        c.pts.push_back ({ o + w * 0.75f, lo, -kSineBend });
    }
    c.pts.push_back ({ 1.0f, mid, 0.0f });
    c.normalise();
    return c;
}

Curve triangle (int cycles = 1)
{
    Curve c;
    c.pts.clear();
    for (int i = 0; i < cycles; ++i)
    {
        const float o = (float) i / (float) cycles, w = 1.0f / (float) cycles;
        c.pts.push_back ({ o, 0.0f, 0.0f });
        c.pts.push_back ({ o + w * 0.5f, 1.0f, 0.0f });
    }
    c.pts.push_back ({ 1.0f, 0.0f, 0.0f });
    c.normalise();
    return c;
}

Curve duck (int beats)
{
    Curve c;
    c.pts.clear();
    for (int i = 0; i < beats; ++i)
    {
        const float o = (float) i / (float) beats, w = 1.0f / (float) beats;
        c.pts.push_back ({ o, 1.0f, 0.0f });
        c.pts.push_back ({ o, 0.0f, 0.55f });
        c.pts.push_back ({ o + w, 1.0f, 0.0f });
    }
    c.normalise();
    return c;
}

// Ouvert (y = on) uniquement entre start et end, off ailleurs
Curve window (float start, float end, float on = 1.0f, float off = 0.0f)
{
    Curve c;
    c.pts.clear();
    c.pts.push_back ({ 0.0f, start <= 0.0f ? on : off, 0.0f });
    if (start > 0.0f) { c.pts.push_back ({ start, off, 0.0f }); c.pts.push_back ({ start, on, 0.0f }); }
    if (end < 1.0f) { c.pts.push_back ({ end, on, 0.0f }); c.pts.push_back ({ end, off, 0.0f }); }
    c.pts.push_back ({ 1.0f, end >= 1.0f ? on : off, 0.0f });
    c.normalise();
    return c;
}

// Alternance de deux valeurs avec transitions lissées (mouvements de scratch)
Curve strokes (int n, float a, float b, float bend = 0.25f)
{
    Curve c;
    c.pts.clear();
    for (int i = 0; i <= n; ++i)
        c.pts.push_back ({ (float) i / (float) n, (i % 2 == 0) ? a : b, (i % 2 == 0) ? bend : -bend });
    c.normalise();
    return c;
}

Curve staircase (const std::vector<float>& levels)
{
    Curve c;
    c.pts.clear();
    const float w = 1.0f / (float) levels.size();
    for (size_t i = 0; i < levels.size(); ++i)
    {
        c.pts.push_back ({ (float) i * w, levels[i], 0.0f });
        c.pts.push_back ({ (float) (i + 1) * w, levels[i], 0.0f });
    }
    c.normalise();
    return c;
}

ShapePreset sp (const char* n, Curve c) { return { n, std::move (c), std::nullopt }; }
ShapePreset sp (const char* n, Curve c, Curve m) { return { n, std::move (c), std::move (m) }; }
} // namespace

Curve gateCurve (int steps, float duty, float on, float off)
{
    Curve c;
    c.pts.clear();
    const float w = 1.0f / (float) steps;
    for (int i = 0; i < steps; ++i)
    {
        const float o = (float) i * w;
        c.pts.push_back ({ o, on, 0.0f });
        c.pts.push_back ({ o + w * duty, on, 0.0f });
        c.pts.push_back ({ o + w * duty, off, 0.0f });
        c.pts.push_back ({ o + w, off, 0.0f });
    }
    c.normalise();
    return c;
}

const std::vector<ShapePreset>& genericPresets()
{
    static const std::vector<ShapePreset> p = {
        sp ("Sine", sine()),
        sp ("Sine x2", sine (0.0f, 1.0f, 2)),
        sp ("Triangle", triangle()),
        sp ("Saw up", Curve::fromList ({ { 0, 0, 0 }, { 1, 1, 0 } })),
        sp ("Saw down", Curve::fromList ({ { 0, 1, 0 }, { 1, 0, 0 } })),
        sp ("Square", window (0.0f, 0.5f)),
        sp ("Ramp up (exp)", Curve::fromList ({ { 0, 0, -0.45f }, { 1, 1, 0 } })),
        sp ("Ramp down (exp)", Curve::fromList ({ { 0, 1, -0.45f }, { 1, 0, 0 } })),
        sp ("Gate 1/4", gateCurve (4, 0.5f)),
        sp ("Gate 1/8", gateCurve (8, 0.5f)),
        sp ("Gate 1/16", gateCurve (16, 0.5f)),
        sp ("Duck x4", duck (4)),
        sp ("Last beat", window (0.75f, 1.0f)),
        sp ("Last 2 beats", window (0.5f, 1.0f)),
        sp ("Flat max", Curve::flat (1.0f)),
        sp ("Flat mid", Curve::flat (0.5f)),
        sp ("Flat min", Curve::flat (0.0f)),
    };
    return p;
}

const std::vector<ShapePreset>& effectPresets (int e)
{
    static const std::vector<ShapePreset> empty;
    static const std::vector<ShapePreset> p[NumEffects] = {
        /* Volume */ {
            sp ("Gate 1/16", gateCurve (16, 0.5f)),
            sp ("Gate 1/8", gateCurve (8, 0.5f)),
            sp ("Duck x4", duck (4)),
            sp ("Trance gate", staircase ({ 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0 })),
            sp ("Fade out", Curve::fromList ({ { 0, 1, -0.3f }, { 1, 0, 0 } })),
            sp ("Fade in", Curve::fromList ({ { 0, 0, 0.3f }, { 1, 1, 0 } })),
            sp ("Cut last beat", window (0.0f, 0.75f)),
            sp ("Stop 2nd half", window (0.0f, 0.5f)),
        },
        /* Filter */ {
            sp ("Sweep up", Curve::fromList ({ { 0, 0, 0 }, { 1, 1, 0 } })),
            sp ("Sweep down", Curve::fromList ({ { 0, 1, 0 }, { 1, 0, 0 } })),
            sp ("Sine", sine()),
            sp ("Wobble 1/8", sine (0.0f, 1.0f, 8)),
            sp ("Open last beat", window (0.75f, 1.0f, 0.0f, 1.0f)),
            sp ("Steps", staircase ({ 0.2f, 0.4f, 0.6f, 0.8f, 1.0f, 0.8f, 0.6f, 0.4f })),
            sp ("Duck x4", duck (4)),
            sp ("Open", Curve::flat (1.0f)),
        },
        /* Pan */ {
            sp ("Auto pan", sine()),
            sp ("Auto pan x2", sine (0.0f, 1.0f, 2)),
            sp ("Ping-pong 1/8", gateCurve (8, 0.5f)),
            sp ("Ping-pong 1/16", gateCurve (16, 0.5f)),
            sp ("Triangle", triangle()),
            sp ("Fast auto pan", sine (0.0f, 1.0f, 8)),
            sp ("Gentle", sine (0.3f, 0.7f, 1)),
            sp ("Center", Curve::flat (0.5f)),
        },
        /* Width */ {
            sp ("Collapse", Curve::fromList ({ { 0, 0.5f, 0 }, { 1, 0, 0 } })),
            sp ("Expand", Curve::fromList ({ { 0, 0.5f, 0 }, { 1, 1, 0 } })),
            sp ("Breathe", sine (0.25f, 1.0f)),
            sp ("Mono last beat", window (0.75f, 1.0f, 0.0f, 0.5f)),
            sp ("Gate wide 1/8", gateCurve (8, 0.5f, 1.0f, 0.5f)),
            sp ("Mono", Curve::flat (0.0f)),
            sp ("Wide", Curve::flat (1.0f)),
            sp ("Normal", Curve::flat (0.5f)),
        },
        /* Stutter */ {
            sp ("Last beat", window (0.75f, 1.0f)),
            sp ("Last 2 beats", window (0.5f, 1.0f)),
            sp ("Beat 2 & 4", staircase ({ 0, 1, 0, 1 })),
            sp ("Roll build (Roll ON)", staircase ({ 0, 0, 0, 0, 0.3f, 0.3f, 0.55f, 0.8f })),
            sp ("Off-beats 1/8", staircase ({ 0, 1, 0, 1, 0, 1, 0, 1 })),
            sp ("Downbeat", window (0.0f, 0.25f)),
            sp ("Last 1/8", window (0.875f, 1.0f)),
            sp ("Always", Curve::flat (1.0f)),
        },
        /* Scratch (offset dans le passé, Range par défaut = 1/2) */ {
            sp ("Baby", strokes (8, 0.0f, 1.0f, 0.2f)),
            sp ("Baby fast", strokes (16, 0.0f, 1.0f, 0.2f)),
            sp ("Rewind", Curve::fromList ({ { 0, 0, 0 }, { 0.75f, 0, 0.4f }, { 0.875f, 1, 0 }, { 1, 1, 0 } })),
            sp ("Drag (slow down)", Curve::fromList ({ { 0, 0, 0 }, { 1, 1, 0 } })),
            sp ("Stab", Curve::fromList ({ { 0, 0, 0 }, { 0.75f, 0, 0.3f }, { 0.8125f, 1, -0.3f }, { 0.875f, 0, 0 }, { 1, 0, 0 } })),
            sp ("Wobble", sine (0.0f, 0.15f, 8)),
            sp ("Scribble", strokes (32, 0.0f, 0.25f, 0.1f)),
            sp ("Off", Curve::flat (0.0f)),
        },
        /* Turntable (vitesse : haut = +1x, milieu = stop, bas = -Rev speed) */ {
            sp ("Tape stop", Curve::fromList ({ { 0, 1, 0 }, { 0.5f, 1, 0.35f }, { 1, 0.5f, 0 } })),
            sp ("Tape start", Curve::fromList ({ { 0, 0.5f, -0.35f }, { 0.5f, 1, 0 }, { 1, 1, 0 } })),
            sp ("Spinback", Curve::fromList ({ { 0, 1, 0 }, { 0.6f, 1, 0 }, { 0.625f, 0.0f, 0.3f }, { 1, 0.5f, 0 } })),
            sp ("Brake", Curve::fromList ({ { 0, 1, 0 }, { 0.75f, 1, 0.2f }, { 0.8125f, 0.5f, 0 }, { 1, 0.5f, 0 } })),
            sp ("Baby", strokes (8, 1.0f, 0.25f, 0.3f)),
            sp ("Chirp", strokes (8, 1.0f, 0.25f, 0.3f), gateCurve (4, 0.5f)),
            sp ("Transformer", Curve::flat (1.0f), gateCurve (16, 0.5f)),
            sp ("Half speed", Curve::flat (0.75f)),
        },
        /* Reverse */ {
            sp ("Last beat", window (0.75f, 1.0f)),
            sp ("Last 2 beats", window (0.5f, 1.0f)),
            sp ("Beat 2 & 4", staircase ({ 0, 1, 0, 1 })),
            sp ("Beat 4", window (0.75f, 1.0f)),
            sp ("Second half", window (0.5f, 1.0f)),
            sp ("Off-beats", staircase ({ 0, 1, 0, 1, 0, 1, 0, 1 })),
            sp ("Last 1/8", window (0.875f, 1.0f)),
            sp ("Always", Curve::flat (1.0f)),
        },
        /* Pitch (milieu = 0 st avec Min/Max symétriques) */ {
            sp ("Riser", Curve::fromList ({ { 0, 0.5f, -0.3f }, { 1, 1, 0 } })),
            sp ("Drop", Curve::fromList ({ { 0, 0.5f, 0.3f }, { 1, 0, 0 } })),
            sp ("Riser last beat", Curve::fromList ({ { 0, 0.5f, 0 }, { 0.75f, 0.5f, -0.2f }, { 1, 1, 0 } })),
            sp ("Vibrato", sine (0.47f, 0.53f, 16)),
            sp ("Octave jump", window (0.5f, 1.0f, 1.0f, 0.5f)),
            sp ("Steps", staircase ({ 0.5f, 0.5f, 0.6f, 0.65f, 0.75f, 0.85f, 0.9f, 1.0f })),
            sp ("Wobble", sine (0.4f, 0.6f, 4)),
            sp ("Zero", Curve::flat (0.5f)),
        },
        /* Crush */ {
            sp ("Ramp up", Curve::fromList ({ { 0, 0, -0.3f }, { 1, 1, 0 } })),
            sp ("Last beat", window (0.75f, 1.0f)),
            sp ("Gate 1/8", gateCurve (8, 0.5f)),
            sp ("Pulse 1/4", duck (4)),
            sp ("Half", Curve::flat (0.5f)),
            sp ("Sine", sine()),
            sp ("Second half", window (0.5f, 1.0f)),
            sp ("Full", Curve::flat (1.0f)),
        },
        /* Echo (send) */ {
            sp ("Throw last beat", window (0.75f, 1.0f)),
            sp ("Throw last 1/8", window (0.875f, 1.0f)),
            sp ("Echo out", Curve::fromList ({ { 0, 0, -0.3f }, { 1, 1, 0 } })),
            sp ("Beat 2 & 4", staircase ({ 0, 1, 0, 1 })),
            sp ("Off-beats 1/8", staircase ({ 0, 1, 0, 1, 0, 1, 0, 1 })),
            sp ("Last 2 beats", window (0.5f, 1.0f)),
            sp ("Constant 50%", Curve::flat (0.5f)),
            sp ("Constant", Curve::flat (1.0f)),
        },
        /* Reverb (send) */ {
            sp ("Throw last beat", window (0.75f, 1.0f)),
            sp ("Swell", Curve::fromList ({ { 0, 0, -0.4f }, { 1, 1, 0 } })),
            sp ("Throw last 1/8", window (0.875f, 1.0f)),
            sp ("Beat 2 & 4", staircase ({ 0, 1, 0, 1 })),
            sp ("Downbeat", window (0.0f, 0.125f)),
            sp ("Last 2 beats", window (0.5f, 1.0f)),
            sp ("Constant 30%", Curve::flat (0.3f)),
            sp ("Constant", Curve::flat (1.0f)),
        },
        /* Trans (paliers avec Long 1/4, Short 1/32 : bas = off, puis 1/4, 1/8, 1/16, 1/32) */ {
            sp ("1/8 tout le cycle", Curve::flat (0.45f)),
            sp ("1/16 dernier temps", window (0.75f, 1.0f, 0.65f, 0.0f)),
            sp ("Build 1/4 > 1/32", staircase ({ 0, 0, 0.2f, 0.2f, 0.45f, 0.45f, 0.65f, 0.9f })),
            sp ("1/8 deuxieme moitie", window (0.5f, 1.0f, 0.45f, 0.0f)),
            sp ("1/4 tout le cycle", Curve::flat (0.2f)),
            sp ("1/16 tout le cycle", Curve::flat (0.65f)),
            sp ("1/32 dernier 1/8", window (0.875f, 1.0f, 0.9f, 0.0f)),
            sp ("Off", Curve::flat (0.0f)),
        },
        /* Time (Range = Rate : 1 = un cycle entier en arrière) */ {
            sp ("Half speed", Curve::fromList ({ { 0, 0, 0 }, { 1, 0.5f, 0 } })),
            sp ("Repeat 1er temps", staircase ({ 0.0f, 0.25f, 0.5f, 0.75f })),
            sp ("Tape stop (2e moitie)", Curve::fromList ({ { 0, 0, 0 }, { 0.5f, 0, -0.45f }, { 1, 0.25f, 0 } })),
            sp ("Repeat 1/16 dernier temps", staircase ({ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.0f, 0.0625f, 0.125f, 0.1875f })),
            sp ("Reverse dernier temps", Curve::fromList ({ { 0, 0, 0 }, { 0.75f, 0, 0 }, { 1, 0.5f, 0 } })),
            sp ("Half speed x2", Curve::fromList ({ { 0, 0, 0 }, { 0.5f, 0.25f, 0 }, { 0.5f, 0, 0 }, { 1, 0.25f, 0 } })),
            sp ("Rewind dernier temps", Curve::fromList ({ { 0, 0, 0 }, { 0.75f, 0, 0 }, { 1, 1, 0 } })),
            sp ("Repeat 1/8", staircase ({ 0.0f, 0.125f, 0.25f, 0.375f, 0.5f, 0.625f, 0.75f, 0.875f })),
        },
    };
    if (e < 0 || e >= NumEffects) return empty;
    return p[e];
}

ShapePreset defaultPattern (int e, int pattern)
{
    auto& list = effectPresets (e);
    if (pattern >= 0 && pattern < (int) list.size())
        return list[(size_t) pattern];
    return sp ("Flat", Curve::flat (1.0f));
}
} // namespace br
