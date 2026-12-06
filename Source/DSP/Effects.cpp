#include "Effects.h"
#include "History.h"
#include "../Params.h"
#include <cmath>

namespace br
{
namespace
{
constexpr float kPi = 3.14159265358979f;

struct ParamReader
{
    juce::AudioProcessorValueTreeState& s;
    int e;
    std::atomic<float>* get (const char* n) const
    {
        auto* p = s.getRawParameterValue (pid (e, n));
        jassert (p != nullptr);
        return p;
    }
};

double divBeats (std::atomic<float>* choice)
{
    const auto& d = divisions();
    return d[(size_t) juce::jlimit (0, (int) d.size() - 1, (int) choice->load())].beats;
}

// Rampe linéaire simple 0..1
struct Ramp
{
    float v = 0.0f, step = 0.01f;
    void setTime (double sr, double ms) { step = (float) (1.0 / juce::jmax (1.0, sr * ms * 0.001)); }
    inline float next (bool up) noexcept
    {
        v = up ? juce::jmin (1.0f, v + step) : juce::jmax (0.0f, v - step);
        return v;
    }
};

struct OnePoleLP
{
    float z = 0.0f, a = 1.0f;
    void set (double sr, double hz) { a = (float) (1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * hz / sr)); }
    inline float lp (float x) noexcept { z += a * (x - z); return z; }
    inline float hp (float x) noexcept { return x - lp (x); }
};

struct Svf
{
    float ic1 = 0.0f, ic2 = 0.0f;
    inline void tick (float v0, float a1, float a2, float a3, float k, float& lp, float& bp, float& hp) noexcept
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        lp = v2; bp = v1; hp = v0 - k * v1 - v2;
    }
};

// Fenêtre de fondu aux bords d'une tranche (évite les clics des stutter / reverse)
inline float edgeWindow (double pos, double len, double fade) noexcept
{
    if (len <= 2.0 * fade) fade = len * 0.5;
    if (pos < fade) return (float) (pos / fade);
    if (pos > len - fade) return (float) juce::jmax (0.0, (len - pos) / fade);
    return 1.0f;
}

// Lecture par index absolu dans l'historique. Toute discontinuité (index lu != index attendu)
// déclenche un fondu enchaîné entre la "continuation" de l'ancienne lecture et la nouvelle.
class DeclickReader
{
public:
    void prepare (double sr) { fadeLen = juce::jmax (16, (int) (sr * 0.003)); reset(); }
    void reset() { last = -1; fade = 0; }
    inline void read (const History& h, long long idx, int dir, float gain, float& a, float& b) noexcept
    {
        if (last >= 0 && idx != last + dir)
        {
            oldIdx = last + dir;
            oldDir = lastDir;
            oldGain = lastGain;
            fade = fadeLen;
        }
        h.readAbs (idx, a, b);
        a *= gain; b *= gain;
        if (fade > 0)
        {
            float oa, ob;
            h.readAbs (oldIdx, oa, ob);
            const float g = (float) fade / (float) fadeLen;
            a = a * (1.0f - g) + oa * oldGain * g;
            b = b * (1.0f - g) + ob * oldGain * g;
            oldIdx += oldDir;
            --fade;
        }
        last = idx; lastDir = dir; lastGain = gain;
    }
private:
    long long last = -1, oldIdx = 0;
    int lastDir = 1, oldDir = 1, fade = 0, fadeLen = 128;
    float lastGain = 1.0f, oldGain = 1.0f;
};

//==============================================================================
class VolumeFx : public Effect
{
public:
    VolumeFx (ParamReader p) : pMin (p.get ("min")), pMax (p.get ("max")) {}
    void block (double s) override { spb = s; lo = pMin->load(); hi = pMax->load(); }
    void process (float& l, float& r, const Mod& m) override
    {
        const float g = lo + (hi - lo) * m.main;
        blend (l, r, l * g, r * g, m.amount());
    }
private:
    std::atomic<float> *pMin, *pMax;
    float lo = 0, hi = 1;
};

//==============================================================================
class FilterFx : public Effect
{
public:
    FilterFx (ParamReader p) : pType (p.get ("type")), pMin (p.get ("min")), pMax (p.get ("max")), pReso (p.get ("reso")) {}
    void reset() override { f[0] = f[1] = {}; counter = 0; }
    void block (double s) override
    {
        spb = s;
        type = (int) pType->load();
        lo = pMin->load(); hi = pMax->load();
        const float reso = pReso->load();
        k = 1.0f / (0.6f + reso * reso * 14.0f);
    }
    void process (float& l, float& r, const Mod& m) override
    {
        if (counter-- <= 0)
        {
            counter = 8;
            const float fc = juce::jlimit (16.0f, (float) (sr * 0.45), lo * std::pow (hi / juce::jmax (1.0f, lo), m.main));
            const float g = std::tan (kPi * fc / (float) sr);
            a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
        }
        float lp, bp, hp, outL, outR;
        f[0].tick (l, a1, a2, a3, k, lp, bp, hp);
        outL = type == 0 ? lp : type == 1 ? hp : bp;
        f[1].tick (r, a1, a2, a3, k, lp, bp, hp);
        outR = type == 0 ? lp : type == 1 ? hp : bp;
        blend (l, r, outL, outR, m.amount());
    }
private:
    std::atomic<float> *pType, *pMin, *pMax, *pReso;
    Svf f[2];
    int type = 0, counter = 0;
    float lo = 200, hi = 20000, k = 1.0f, a1 = 1, a2 = 0, a3 = 0;
};

//==============================================================================
class PanFx : public Effect
{
public:
    PanFx (ParamReader p) : pMin (p.get ("min")), pMax (p.get ("max")) {}
    void block (double s) override { spb = s; lo = pMin->load(); hi = pMax->load(); }
    void process (float& l, float& r, const Mod& m) override
    {
        const float pan = juce::jlimit (-1.0f, 1.0f, lo + (hi - lo) * m.main);
        const float th = (pan + 1.0f) * kPi * 0.25f;
        const float gl = juce::jmin (1.0f, std::cos (th) * 1.41421356f);
        const float gr = juce::jmin (1.0f, std::sin (th) * 1.41421356f);
        blend (l, r, l * gl, r * gr, m.amount());
    }
private:
    std::atomic<float> *pMin, *pMax;
    float lo = -1, hi = 1;
};

//==============================================================================
class WidthFx : public Effect
{
public:
    WidthFx (ParamReader p) : pMin (p.get ("min")), pMax (p.get ("max")) {}
    void block (double s) override { spb = s; lo = pMin->load(); hi = pMax->load(); }
    void process (float& l, float& r, const Mod& m) override
    {
        const float w = lo + (hi - lo) * m.main;
        const float mid = (l + r) * 0.5f, side = (l - r) * 0.5f * w;
        blend (l, r, mid + side, mid - side, m.amount());
    }
private:
    std::atomic<float> *pMin, *pMax;
    float lo = 0, hi = 2;
};

//==============================================================================
// Beat repeat : à l'enclenchement on enregistre une tranche (qu'on entend en direct), puis on la boucle.
class StutterFx : public Effect
{
public:
    StutterFx (ParamReader p) : pSlice (p.get ("slice")), pRoll (p.get ("roll")), pGate (p.get ("gate")), pDecay (p.get ("decay")) {}
    void prepare (double s) override { sr = s; hist.prepare (20.0, s); eng.setTime (s, 2.0); reader.prepare (s); }
    void reset() override { hist.clear(); engaged = false; eng.v = 0; reader.reset(); }
    void block (double s) override
    {
        spb = s;
        sliceBeats = divBeats (pSlice);
        roll = pRoll->load() > 0.5f;
        gate = pGate->load();
        decay = pDecay->load();
    }
    void idle (float l, float r) override { hist.push (l, r); engaged = false; eng.v = 0; reader.reset(); }

    void process (float& l, float& r, const Mod& m) override
    {
        hist.push (l, r);
        const bool want = m.active && (roll ? m.main > 0.05f : m.main > 0.5f);
        if (want && (! engaged || m.retrig || m.wrapped))
        {
            engaged = true;
            start = hist.totalWritten() - 1;   // l'échantillon courant est le premier de la tranche
            elapsed = 0;
        }
        if (! want) engaged = false;

        const float e = eng.next (engaged);
        if (e <= 0.0f) { reader.reset(); return; }

        double lenD = sliceBeats * spb;
        if (roll)
        {
            const int lvl = juce::jlimit (0, 3, (int) ((m.main - 0.05f) / 0.95f * 4.0f));
            lenD /= (double) (1 << lvl);
        }
        const long long len = juce::jmax (32LL, (long long) std::llround (lenD));
        if ((double) elapsed > hist.maxDelay() - (double) len) { start = hist.totalWritten() - 1; elapsed = 0; }

        const long long pos = elapsed % len;
        const long long rep = elapsed / len;
        float g = 1.0f;
        if (gate < 0.999f)
        {
            const double gateLen = (double) len * gate;
            g = pos < (long long) gateLen ? edgeWindow ((double) pos, gateLen, juce::jmin (64.0, gateLen * 0.2)) : 0.0f;
        }
        if (decay > 0.0f) g *= std::pow (1.0f - decay * 0.5f, (float) rep);

        float sl, sr2;
        reader.read (hist, start + pos, 1, g, sl, sr2);
        ++elapsed;
        blend (l, r, sl, sr2, e * m.amount());
    }
private:
    std::atomic<float> *pSlice, *pRoll, *pGate, *pDecay;
    History hist;
    Ramp eng;
    DeclickReader reader;
    bool engaged = false, roll = false;
    long long start = 0, elapsed = 0;
    double sliceBeats = 0.25;
    float gate = 1, decay = 0;
};

//==============================================================================
// Courbe = position de lecture dans le passé (0 = live, 1 = Range dans le passé). Dessiner = scratcher.
// Une marche verticale dans la courbe = une coupe (saut avec fondu), pas un balayage.
class ScratchFx : public Effect
{
public:
    ScratchFx (ParamReader p) : pRange (p.get ("range")) {}
    void prepare (double s) override
    {
        sr = s;
        hist.prepare (20.0, s);
        tap.setFade ((int) (s * 0.004));
        maxCoef = 1.0 - std::exp (-1.0 / (s * 0.004));
        reset();
    }
    void reset() override { hist.clear(); pos = 0.0; lastRaw = 0.0; jumping = false; tap.delay = 0.0; }
    void block (double s) override { spb = s; range = divBeats (pRange) * spb; }
    void idle (float l, float r) override { hist.push (l, r); pos = 0.0; lastRaw = 0.0; tap.delay = 0.0; jumping = false; }
    void process (float& l, float& r, const Mod& m) override
    {
        hist.push (l, r);
        const double raw = m.active ? (double) m.mainRaw * range : 0.0;
        // Pente brute > ~200x la vitesse normale : c'est une marche, on attend la fin puis on saute.
        const bool steep = std::abs (raw - lastRaw) > juce::jmax (64.0, range / 150.0);
        lastRaw = raw;
        if (steep) jumping = true;
        else if (jumping)
        {
            jumping = false;
            pos = raw;
            tap.jumpTo (pos);
        }
        if (! jumping)
        {
            const double coef = juce::jmin ((double) m.smoothCoef, maxCoef);   // au moins 4 ms : arrondit les changements de sens
            pos += (raw - pos) * coef;
            const double inc = pos - tap.delay;
            tap.advance (inc);
        }
        else
        {
            tap.advance (1.0);   // pendant la marche (< 1 ms) : la tête reste immobile sur le disque
        }
        tap.clamp (0.0, hist.maxDelay());
        float wl, wr;
        tap.read (hist, wl, wr);
        blend (l, r, wl, wr, m.amount());
    }
private:
    std::atomic<float>* pRange;
    History hist;
    XfadeTap tap;
    double range = 22050, pos = 0.0, lastRaw = 0.0, maxCoef = 0.005;
    bool jumping = false;
};

//==============================================================================
// Courbe = vitesse de lecture (haut = +1x, milieu = arrêt, bas = -Rev speed). Tape stop, spinback, baby scratch...
class TurntableFx : public Effect
{
public:
    TurntableFx (ParamReader p) : pRev (p.get ("revspeed")) {}
    void prepare (double s) override
    {
        sr = s;
        hist.prepare (20.0, s);
        tap.setFade ((int) (s * 0.008));
        dc.set (s, 15.0);
        dc2.set (s, 15.0);
    }
    void reset() override { hist.clear(); tap.delay = 0; wasActive = false; }
    void block (double s) override { spb = s; rev = pRev->load(); }
    void idle (float l, float r) override { hist.push (l, r); tap.delay = 0; wasActive = false; }
    void process (float& l, float& r, const Mod& m) override
    {
        hist.push (l, r);
        if (m.active && (! wasActive || m.retrig || m.wrapped)) tap.jumpTo (0.0);
        if (! m.active && wasActive) tap.jumpTo (0.0);
        wasActive = m.active;

        const float c = m.main;
        const float speed = m.active ? (c >= 0.5f ? (c - 0.5f) * 2.0f : -(0.5f - c) * 2.0f * rev) : 1.0f;
        tap.advance (1.0 - speed);
        tap.clamp (0.0, hist.maxDelay());

        float wl, wr;
        tap.read (hist, wl, wr);
        // à l'arrêt la tête lit toujours le même échantillon : on coupe le continu et on atténue
        const float g = juce::jmin (1.0f, std::abs (speed) * 6.0f);
        wl = dc.hp (wl) * g;
        wr = dc2.hp (wr) * g;
        blend (l, r, wl, wr, m.amount());
    }
private:
    std::atomic<float>* pRev;
    History hist;
    XfadeTap tap;
    OnePoleLP dc, dc2;
    float rev = 2.0f;
    bool wasActive = false;
};

//==============================================================================
// Joue à l'envers la tranche qui précède l'enclenchement.
class ReverseFx : public Effect
{
public:
    ReverseFx (ParamReader p) : pSlice (p.get ("slice")) {}
    void prepare (double s) override { sr = s; hist.prepare (20.0, s); eng.setTime (s, 2.0); reader.prepare (s); }
    void reset() override { hist.clear(); engaged = false; eng.v = 0; reader.reset(); }
    void block (double s) override { spb = s; sliceBeats = divBeats (pSlice); }
    void idle (float l, float r) override { hist.push (l, r); engaged = false; eng.v = 0; reader.reset(); }
    void process (float& l, float& r, const Mod& m) override
    {
        hist.push (l, r);
        const bool want = m.active && m.main > 0.5f;
        const long long len = juce::jmax (64LL, (long long) std::llround (sliceBeats * spb));
        if (want && (! engaged || m.retrig || m.wrapped)) { engaged = true; anchor = hist.totalWritten() - 1; k = 0; }
        if (! want) engaged = false;
        const float e = eng.next (engaged);
        if (e <= 0.0f) { reader.reset(); return; }
        if (k >= len) { anchor = hist.totalWritten() - 1; k = 0; }

        float wl, wr;
        reader.read (hist, anchor - k, -1, 1.0f, wl, wr);
        ++k;
        blend (l, r, wl, wr, e * m.amount());
    }
private:
    std::atomic<float>* pSlice;
    History hist;
    Ramp eng;
    DeclickReader reader;
    bool engaged = false;
    long long anchor = 0, k = 0;
    double sliceBeats = 1.0;
};

//==============================================================================
// Pitch shifter à lignes à retard (deux têtes en fondu, fenêtre ~50 ms)
class PitchFx : public Effect
{
public:
    PitchFx (ParamReader p) : pMin (p.get ("min")), pMax (p.get ("max")) {}
    void prepare (double s) override { sr = s; hist.prepare (1.0, s); window = s * 0.05; }
    void reset() override { hist.clear(); ph = 0; }
    void block (double s) override { spb = s; lo = pMin->load(); hi = pMax->load(); }
    void idle (float l, float r) override { hist.push (l, r); }
    void process (float& l, float& r, const Mod& m) override
    {
        hist.push (l, r);
        const float st = lo + (hi - lo) * m.main;
        const double ratio = std::pow (2.0, st / 12.0);
        ph += (1.0 - ratio) / window;
        ph -= std::floor (ph);
        const double ph2 = ph + 0.5 - std::floor (ph + 0.5);
        float a1, b1, a2, b2;
        hist.read (3.0 + ph * window, a1, b1);
        hist.read (3.0 + ph2 * window, a2, b2);
        const float g1 = std::sin (kPi * (float) ph), g2 = std::sin (kPi * (float) ph2);
        const float w1 = g1 * g1, w2 = g2 * g2;
        blend (l, r, a1 * w1 + a2 * w2, b1 * w1 + b2 * w2, m.amount());
    }
private:
    std::atomic<float> *pMin, *pMax;
    History hist;
    double ph = 0.0, window = 2400.0;
    float lo = -12, hi = 12;
};

//==============================================================================
class CrushFx : public Effect
{
public:
    CrushFx (ParamReader p) : pBits (p.get ("bits")), pDown (p.get ("down")) {}
    void block (double s) override { spb = s; bits = pBits->load(); down = pDown->load(); }
    void process (float& l, float& r, const Mod& m) override
    {
        const float a = m.main;
        const float b = 16.0f - a * (16.0f - bits);
        const float steps = std::pow (2.0f, b - 1.0f);
        const float factor = 1.0f + a * (down - 1.0f);
        counter += 1.0f;
        if (counter >= factor) { counter -= factor; hl = l; hr = r; }
        const float ol = std::round (hl * steps) / steps, orr = std::round (hr * steps) / steps;
        blend (l, r, ol, orr, m.amount());
    }
private:
    std::atomic<float> *pBits, *pDown;
    float bits = 4, down = 12, counter = 0, hl = 0, hr = 0;
};

//==============================================================================
// Écho synchro, la courbe pilote le "send" : la queue continue quand la courbe retombe (echo out).
class EchoFx : public Effect
{
public:
    EchoFx (ParamReader p)
        : pTime (p.get ("time")), pFb (p.get ("feedback")), pPing (p.get ("pingpong")),
          pTone (p.get ("tone")), pLow (p.get ("lowcut")), pDuck (p.get ("duck")) {}
    void prepare (double s) override
    {
        sr = s;
        dl.prepare (12.0, s);
        dr.prepare (12.0, s);
        timeSmooth = -1.0;
    }
    void reset() override { dl.clear(); dr.clear(); for (auto& f : filt) f = {}; timeSmooth = -1.0; }
    void block (double s) override
    {
        spb = s;
        targetTime = juce::jlimit (16.0, dl.maxDelay() - 4.0, divBeats (pTime) * spb);
        if (timeSmooth < 0.0) timeSmooth = targetTime;
        fb = pFb->load(); ping = pPing->load() > 0.5f; duck = pDuck->load();
        const double tone = pTone->load(), low = pLow->load();
        filt[0].set (sr, tone); filt[1].set (sr, tone);
        filt[2].set (sr, low); filt[3].set (sr, low);
    }
    void process (float& l, float& r, const Mod& m) override
    {
        timeSmooth += (targetTime - timeSmooth) * 0.0005;
        const float send = m.main * m.presence;
        float yl, yr, unused;
        dl.read (timeSmooth - 1.0, yl, unused);
        dr.read (timeSmooth - 1.0, yr, unused);
        yl = filt[2].hp (filt[0].lp (yl));
        yr = filt[3].hp (filt[1].lp (yr));

        float wl, wr;
        if (ping)
        {
            const float in = (l + r) * 0.5f * send;
            wl = in + yr * fb;
            wr = yl * fb;
        }
        else
        {
            wl = l * send + yl * fb;
            wr = r * send + yr * fb;
        }
        dl.push (std::tanh (wl), 0.0f);
        dr.push (std::tanh (wr), 0.0f);

        const float dry = 1.0f - duck * send;
        const float wet = m.mix * m.mixLane * m.presence;
        l = l * dry + yl * wet;
        r = r * dry + yr * wet;
    }
private:
    std::atomic<float> *pTime, *pFb, *pPing, *pTone, *pLow, *pDuck;
    History dl, dr;
    OnePoleLP filt[4];
    double targetTime = 10000, timeSmooth = -1.0;
    float fb = 0.5f, duck = 0.0f;
    bool ping = true;
};

//==============================================================================
class ReverbFx : public Effect
{
public:
    ReverbFx (ParamReader p)
        : pSize (p.get ("size")), pDamp (p.get ("damp")), pWidth (p.get ("width")), pLow (p.get ("lowcut")), pDuck (p.get ("duck")) {}
    void prepare (double s) override { sr = s; verb.setSampleRate (s); verb.reset(); }
    void reset() override { verb.reset(); }
    void block (double s) override
    {
        spb = s;
        juce::Reverb::Parameters rp;
        rp.roomSize = pSize->load();
        rp.damping = pDamp->load();
        rp.width = pWidth->load();
        rp.wetLevel = 0.33f;
        rp.dryLevel = 0.0f;
        verb.setParameters (rp);
        hp[0].set (sr, pLow->load()); hp[1].set (sr, pLow->load());
        duck = pDuck->load();
    }
    void process (float& l, float& r, const Mod& m) override
    {
        const float send = m.main * m.presence;
        float a = hp[0].hp (l) * send, b = hp[1].hp (r) * send;
        verb.processStereo (&a, &b, 1);
        const float dry = 1.0f - duck * send;
        const float wet = m.mix * m.mixLane * m.presence;
        l = l * dry + a * wet;
        r = r * dry + b * wet;
    }
private:
    std::atomic<float> *pSize, *pDamp, *pWidth, *pLow, *pDuck;
    juce::Reverb verb;
    OnePoleLP hp[2];
    float duck = 0;
};
} // namespace

std::unique_ptr<Effect> createEffect (int id, juce::AudioProcessorValueTreeState& apvts)
{
    ParamReader p { apvts, id };
    switch (id)
    {
        case Volume:    return std::make_unique<VolumeFx> (p);
        case Filter:    return std::make_unique<FilterFx> (p);
        case Pan:       return std::make_unique<PanFx> (p);
        case Width:     return std::make_unique<WidthFx> (p);
        case Stutter:   return std::make_unique<StutterFx> (p);
        case Scratch:   return std::make_unique<ScratchFx> (p);
        case Turntable: return std::make_unique<TurntableFx> (p);
        case Reverse:   return std::make_unique<ReverseFx> (p);
        case Pitch:     return std::make_unique<PitchFx> (p);
        case Crush:     return std::make_unique<CrushFx> (p);
        case Echo:      return std::make_unique<EchoFx> (p);
        case Reverb:    return std::make_unique<ReverbFx> (p);
        default:        jassertfalse; return nullptr;
    }
}
} // namespace br
