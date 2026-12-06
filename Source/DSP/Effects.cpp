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
    int type, slot;
    std::vector<std::unique_ptr<PV>>* store;
    const PV* get (const char* n) const
    {
        const int k = specIndex (type, n);
        jassert (k >= 0);
        auto pv = std::make_unique<PV>();
        pv->norm = s.getRawParameterValue (genericPid (slot, juce::jmax (0, k)));
        pv->range = specDefs (type)[(size_t) juce::jmax (0, k)].range;
        jassert (pv->norm != nullptr);
        store->push_back (std::move (pv));
        return store->back().get();
    }
};

double divBeats (const PV* choice)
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
    const PV *pMin, *pMax;
    float lo = 0, hi = 1;
};

//==============================================================================
class FilterFx : public Effect
{
public:
    FilterFx (ParamReader p) : pType (p.get ("type")), pMin (p.get ("min")), pMax (p.get ("max")), pReso (p.get ("reso")) {}
    void prepare (double s) override
    {
        sr = s;
        int n = 1;
        while (n < (int) (s * 0.06) + 4) n <<= 1;
        for (auto& b : buf) b.assign ((size_t) n, 0.0f);
        mask = n - 1;
        reset();
    }
    void reset() override
    {
        for (auto& x : f) x = {};
        for (auto& x : f2) x = {};
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        for (auto& c : ap) c.fill (0.0f);
        last[0] = last[1] = 0.0f;
        w = 0; counter = 0; dSm = -1.0f; apA = 0.0f;
    }
    void block (double s) override
    {
        spb = s;
        type = juce::jlimit (0, NumFilterTypes - 1, (int) pType->load());
        lo = pMin->load(); hi = pMax->load();
        reso = pReso->load();
        k = 1.0f / (0.6f + reso * reso * 14.0f);
    }
    void process (float& l, float& r, const Mod& m) override
    {
        const float fc = juce::jlimit (16.0f, (float) (sr * 0.45), lo * std::pow (hi / juce::jmax (1.0f, lo), m.main));
        float outL = l, outR = r;
        if (type <= FltHP24)
        {
            if (counter-- <= 0)
            {
                counter = 8;
                const float g = std::tan (kPi * fc / (float) sr);
                a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
                b1 = 1.0f / (1.0f + g * (g + kButter)); b2 = g * b1; b3 = g * b2;
            }
            outL = svf (0, l);
            outR = svf (1, r);
        }
        else if (type == FltPhaser)
        {
            if (counter-- <= 0)
            {
                counter = 8;
                const float t = std::tan (kPi * juce::jmin (fc, (float) (sr * 0.4)) / (float) sr);
                apA = (t - 1.0f) / (t + 1.0f);
            }
            const float fb = reso * 0.85f;
            outL = phaser (0, l, fb);
            outR = phaser (1, r, fb);
        }
        else
        {
            // Comb / Flanger : ligne à retard de 1 / fc
            const float target = juce::jlimit (1.0f, (float) (mask - 2), (float) (sr / fc));
            if (dSm < 0.0f) dSm = target;
            dSm += (target - dSm) * 0.002f;
            const float g = type == FltFlanger ? reso * 0.9f : 0.5f + 0.48f * reso;
            const float sign = type == FltCombMinus ? -1.0f : 1.0f;
            const float norm = std::sqrt (1.0f - g * g);
            float io[2] = { l, r };
            for (int c = 0; c < 2; ++c)
            {
                const float d = readDelay (c, dSm);
                const float x = io[c];
                if (type == FltFlanger)
                {
                    buf[(size_t) c][(size_t) w] = x + g * d;
                    io[c] = 0.7f * (x + d);
                }
                else
                {
                    const float y = x + sign * g * d;
                    buf[(size_t) c][(size_t) w] = y;
                    io[c] = y * norm;
                }
            }
            w = (w + 1) & mask;
            outL = io[0]; outR = io[1];
        }
        blend (l, r, outL, outR, m.amount());
    }
private:
    const PV *pType, *pMin, *pMax, *pReso;
    Svf f[2], f2[2];
    std::array<std::vector<float>, 2> buf;
    std::array<std::array<float, 6>, 2> ap {};
    float last[2] {};
    int type = 0, counter = 0, mask = 0, w = 0;
    float lo = 200, hi = 20000, k = 1.0f, reso = 0.2f, a1 = 1, a2 = 0, a3 = 0, b1 = 1, b2 = 0, b3 = 0, dSm = -1.0f, apA = 0.0f;
    static constexpr float kButter = 1.41421356f;

    inline float svf (int c, float x) noexcept
    {
        float lp, bp, hp;
        f[c].tick (x, a1, a2, a3, k, lp, bp, hp);
        switch (type)
        {
            case FltLP: return lp;
            case FltHP: return hp;
            case FltBP: return bp;
            case FltNotch: return lp + hp;
            case FltLP24: { float l2, b, h; f2[c].tick (lp, b1, b2, b3, kButter, l2, b, h); return l2; }
            case FltHP24: { float l2, b, h; f2[c].tick (hp, b1, b2, b3, kButter, l2, b, h); return h; }
            default: return x;
        }
    }
    inline float phaser (int c, float x, float fb) noexcept
    {
        float y = x + fb * last[c];
        for (auto& z : ap[(size_t) c])
        {
            const float o = apA * y + z;
            z = y - apA * o;
            y = o;
        }
        last[c] = y;
        return 0.5f * (x + y);
    }
    inline float readDelay (int c, float d) const noexcept
    {
        const float pos = (float) w - d;
        const int i0 = (int) std::floor (pos);
        const float fr = pos - (float) i0;
        const auto& b = buf[(size_t) c];
        const float x0 = b[(size_t) (i0 & mask)], x1 = b[(size_t) ((i0 + 1) & mask)];
        return x0 + (x1 - x0) * fr;
    }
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
    const PV *pMin, *pMax;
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
    const PV *pMin, *pMax;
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
    const PV *pSlice, *pRoll, *pGate, *pDecay;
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
// - vitesse limitée à "Max speed" (au-delà ça part dans les aigus)
// - lecture anti-repliement quand ça va vite + filtre "Tone" qui s'assombrit avec la vitesse (son de vinyle)
// - une marche verticale dans la courbe = une coupe (saut avec fondu), pas un balayage
// - "Level" ne s'applique que quand la lecture s'écarte du live
class ScratchFx : public Effect
{
public:
    ScratchFx (ParamReader p) : pRange (p.get ("range")), pMax (p.get ("maxspeed")), pTone (p.get ("tone")), pLevel (p.get ("level")) {}
    void prepare (double s) override
    {
        sr = s;
        hist.prepare (20.0, s);
        tap.setFade ((int) (s * 0.004));
        maxCoef = 1.0 - std::exp (-1.0 / (s * 0.004));
        devRamp.setTime (s, 15.0);
        reset();
    }
    void reset() override { hist.clear(); pos = 0.0; lastRaw = 0.0; jumping = false; tap.reset(); lp1[0] = lp1[1] = lp2[0] = lp2[1] = 0.0f; devRamp.v = 0; }
    void block (double s) override
    {
        spb = s;
        range = divBeats (pRange) * spb;
        maxSpeed = pMax->load();
        tone = pTone->load();
        level = juce::Decibels::decibelsToGain (pLevel->load());
    }
    void idle (float l, float r) override { hist.push (l, r); pos = 0.0; lastRaw = 0.0; jumping = false; tap.reset(); devRamp.v = 0; }
    void process (float& l, float& r, const Mod& m) override
    {
        hist.push (l, r);
        const double raw = m.active ? (double) m.mainRaw * range : 0.0;
        // Pente brute énorme : c'est une marche, on attend la fin puis on saute.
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
            const double coef = juce::jmin ((double) m.smoothCoef, maxCoef);
            double step = (raw - pos) * coef;
            // vitesse = 1 - step, bornée à [-maxSpeed, +maxSpeed]
            step = juce::jlimit (1.0 - maxSpeed, 1.0 + maxSpeed, step);
            pos += step;
            tap.advance (pos - tap.delay);
        }
        else
            tap.advance (1.0);   // pendant la marche (< 1 ms) : la tête reste immobile sur le disque
        tap.clamp (0.0, hist.maxDelay());

        float wl, wr;
        tap.readAA (hist, wl, wr);

        // Tone : passe-bas 12 dB/oct, plus sombre quand la vitesse monte
        const float sp = (float) std::abs (tap.speed());
        if (--toneCounter <= 0)
        {
            toneCounter = 16;
            const float fc = juce::jlimit (300.0f, (float) (sr * 0.45), tone / std::sqrt (juce::jmax (1.0f, sp)));
            toneA = 1.0f - std::exp (-2.0f * kPi * fc / (float) sr);
        }
        lp1[0] += toneA * (wl - lp1[0]); lp2[0] += toneA * (lp1[0] - lp2[0]);
        lp1[1] += toneA * (wr - lp1[1]); lp2[1] += toneA * (lp1[1] - lp2[1]);

        // l'effet "s'entend" dès que la tête n'est plus collée au live
        const float dev = devRamp.next (tap.delay > 2.0 || std::abs (tap.speed() - 1.0) > 0.01);
        const float g = 1.0f + (level - 1.0f) * dev;
        // le filtre Tone n'agit que pendant le scratch, pour ne pas colorer les passages sans effet
        wl = (wl + (lp2[0] - wl) * dev) * g;
        wr = (wr + (lp2[1] - wr) * dev) * g;
        blend (l, r, wl, wr, m.amount());
    }
private:
    const PV *pRange, *pMax, *pTone, *pLevel;
    History hist;
    XfadeTap tap;
    Ramp devRamp;
    double range = 22050, pos = 0.0, lastRaw = 0.0, maxCoef = 0.005, maxSpeed = 3.0;
    float tone = 9000.0f, level = 1.0f, toneA = 1.0f;
    float lp1[2] {}, lp2[2] {};
    int toneCounter = 0;
    bool jumping = false;
};

//==============================================================================
// Courbe = vitesse de lecture (haut = +1x, milieu = arrêt, bas = -Rev speed). Tape stop, spinback, baby scratch...
class TurntableFx : public Effect
{
public:
    TurntableFx (ParamReader p) : pRev (p.get ("revspeed")), pLevel (p.get ("level")) {}
    void prepare (double s) override
    {
        sr = s;
        hist.prepare (20.0, s);
        tap.setFade ((int) (s * 0.008));
        dc.set (s, 15.0);
        dc2.set (s, 15.0);
        devRamp.setTime (s, 15.0);
        gCoef = (float) (1.0 - std::exp (-1.0 / (s * 0.002)));
    }
    void reset() override { hist.clear(); tap.reset(); wasActive = false; devRamp.v = 0; }
    void block (double s) override { spb = s; rev = pRev->load(); level = juce::Decibels::decibelsToGain (pLevel->load()); }
    void idle (float l, float r) override { hist.push (l, r); tap.reset(); wasActive = false; devRamp.v = 0; }
    void process (float& l, float& r, const Mod& m) override
    {
        hist.push (l, r);
        // Retour au live au début de chaque cycle / note : la courbe repart sans le retard du lissage,
        // sinon la platine "redémarre" et garde un décalage sur les passages à vitesse normale.
        const bool restart = m.active && (! wasActive || m.retrig || m.wrapped);
        if (restart) { tap.jumpTo (0.0); cSm = m.mainRaw; }
        if (! m.active && wasActive) tap.jumpTo (0.0);
        wasActive = m.active;

        cSm += (m.mainRaw - cSm) * m.smoothCoef;
        const float c = cSm;
        const float speed = m.active ? (c >= 0.5f ? (c - 0.5f) * 2.0f : -(0.5f - c) * 2.0f * rev) : 1.0f;
        tap.advance (1.0 - speed);
        tap.clamp (0.0, hist.maxDelay());

        float wl, wr;
        tap.readAA (hist, wl, wr);
        // à l'arrêt la tête lit toujours le même échantillon : on coupe le continu et on atténue
        float g = juce::jmin (1.0f, std::abs (speed) * 6.0f);
        // Level : seulement quand la platine s'écarte de la lecture normale
        const float dev = devRamp.next (tap.delay > 2.0 || std::abs (speed - 1.0f) > 0.01f);
        g *= 1.0f + (level - 1.0f) * dev;
        gSm += (g - gSm) * gCoef;   // pas de saut de volume au redémarrage du cycle
        g = gSm;
        // filtre anti-continu seulement pendant l'effet (sinon il toucherait les basses du son normal)
        const float hl = dc.hp (wl), hr = dc2.hp (wr);
        wl = (wl + (hl - wl) * dev) * g;
        wr = (wr + (hr - wr) * dev) * g;
        blend (l, r, wl, wr, m.amount());
    }
private:
    const PV *pRev, *pLevel;
    History hist;
    XfadeTap tap;
    OnePoleLP dc, dc2;
    Ramp devRamp;
    float rev = 2.0f, level = 1.0f, cSm = 1.0f, gSm = 1.0f, gCoef = 0.01f;
    bool wasActive = false;
};

//==============================================================================
// Reverse "CDJ" (mode slip) : à l'enclenchement le son repart en arrière depuis ce point, à vitesse 1x.
// Au relâchement on revient au live, là où la lecture serait arrivée.
// (Le mode "Sur place" est géré par le processeur, avec anticipation.)
class ReverseFx : public Effect
{
public:
    ReverseFx (ParamReader) {}
    void prepare (double s) override { sr = s; hist.prepare (20.0, s); eng.setTime (s, 3.0); reader.prepare (s); }
    void reset() override { hist.clear(); engaged = false; eng.v = 0; reader.reset(); }
    void idle (float l, float r) override { hist.push (l, r); engaged = false; eng.v = 0; reader.reset(); }
    void process (float& l, float& r, const Mod& m) override
    {
        hist.push (l, r);
        const bool want = m.active && m.main > 0.5f;
        if (want && (! engaged || m.retrig)) { engaged = true; anchor = hist.totalWritten() - 1; k = 0; }
        if (! want) engaged = false;
        const float e = eng.next (engaged);
        if (e <= 0.0f) { reader.reset(); return; }
        // on lit à reculons : le retard grandit de 2 échantillons par échantillon
        if ((double) (2 * k) > hist.maxDelay() - 8.0) { anchor = hist.totalWritten() - 1; k = 0; }
        float wl, wr;
        reader.read (hist, anchor - k, -1, 1.0f, wl, wr);
        ++k;
        blend (l, r, wl, wr, e * m.amount());
    }
private:
    History hist;
    Ramp eng;
    DeclickReader reader;
    bool engaged = false;
    long long anchor = 0, k = 0;
};

//==============================================================================
// Time (façon Gross Beat / TimeShaper) : la courbe = décalage dans le passé, son neutre.
// Palier = repeat, rampe = ralenti, montée rapide = marche arrière. Les sauts sont des coupes en fondu.
// La 2e courbe (mix lane) sert ici de courbe de Volume.
class TimeFx : public Effect
{
public:
    TimeFx (ParamReader p) : pSync (p.get ("rangesync")), pRange (p.get ("range")) {}
    void prepare (double s) override
    {
        sr = s;
        hist.prepare (40.0, s);
        tap.setFade ((int) (s * 0.003));
        velCoef = 1.0 - std::exp (-1.0 / (s * 0.0015));
        posCoef = 1.0 - std::exp (-1.0 / (s * 0.003));
        reset();
    }
    void reset() override { hist.clear(); pos = 0.0; vel = 0.0; lastRaw = 0.0; jumping = false; tap.reset(); }
    void block (double s) override { spb = s; rangeSync = pSync->load() > 0.5f; rangeBeats = divBeats (pRange); }
    void idle (float l, float r) override { hist.push (l, r); pos = 0.0; vel = 0.0; lastRaw = 0.0; jumping = false; tap.reset(); }
    void process (float& l, float& r, const Mod& m) override
    {
        hist.push (l, r);
        const double range = (rangeSync ? m.cycleBeats : rangeBeats) * spb;
        const double raw = m.active ? juce::jlimit (0.0, hist.maxDelay(), (double) m.mainRaw * range) : 0.0;
        // une vraie courbe ne dépasse jamais ~30x la vitesse normale : au-delà c'est une marche (coupe)
        const double delta = raw - lastRaw;
        const bool steep = std::abs (delta) > 24.0;
        lastRaw = raw;
        if (steep) jumping = true;
        else if (jumping)
        {
            jumping = false;
            pos = raw;
            vel = 0.0;
            tap.jumpTo (pos);
        }
        // On lisse la VITESSE (coins arrondis, ~1,5 ms) et on corrige l'écart de position :
        // la tête suit la courbe exactement sur les rampes (pas de retard), sans "tic" aux changements de sens.
        if (! jumping)
        {
            vel += (delta - vel) * velCoef;
            pos += vel + (raw - pos) * posCoef;
            tap.advance (pos - tap.delay);
        }
        else
            tap.advance (1.0);
        tap.clamp (0.0, hist.maxDelay());

        float wl, wr;
        tap.readAA (hist, wl, wr);
        const float vol = m.mixLane;   // courbe Volume (lissée par Smooth)
        blend (l, r, wl * vol, wr * vol, m.presence * m.mix);
    }
private:
    const PV *pSync, *pRange;
    History hist;
    XfadeTap tap;
    double rangeBeats = 4.0, pos = 0.0, vel = 0.0, lastRaw = 0.0, velCoef = 0.01, posCoef = 0.007;
    bool rangeSync = true, jumping = false;
};

//==============================================================================
// Trans (façon DJM) : coupe le son en rythme, calé sur la grille du morceau.
// La courbe choisit la valeur rythmique par paliers (bas = off, puis Long -> Short), comme les touches beat.
class TransFx : public Effect
{
public:
    TransFx (ParamReader p) : pLong (p.get ("long")), pShort (p.get ("short")), pDuty (p.get ("duty")), pDepth (p.get ("depth")) {}
    void prepare (double s) override { sr = s; gate.setTime (s, 1.5); on.setTime (s, 3.0); }
    void reset() override { gate.v = 1.0f; on.v = 0.0f; }
    void block (double s) override
    {
        spb = s;
        longBeats = divBeats (pLong);
        shortBeats = juce::jmin (longBeats, divBeats (pShort));
        steps = 1;
        while (steps < 8 && longBeats / (double) (1 << steps) >= shortBeats * 0.999) ++steps;
        duty = pDuty->load();
        depth = pDepth->load();
    }
    void process (float& l, float& r, const Mod& m) override
    {
        const bool engaged = m.active && m.main >= kOff;
        const float e = on.next (engaged);
        if (e <= 0.0f) { gate.v = 1.0f; return; }
        const int k = juce::jlimit (0, steps - 1, (int) ((m.main - kOff) / (1.0f - kOff) * (float) steps));
        const double len = longBeats / (double) (1 << k);
        const double ph = m.ppq / len - std::floor (m.ppq / len);
        const float g = gate.next (ph < duty);
        const float gain = 1.0f - depth * (1.0f - g);
        blend (l, r, l * gain, r * gain, e * m.amount());
    }
    static constexpr float kOff = 0.1f;
private:
    const PV *pLong, *pShort, *pDuty, *pDepth;
    Ramp gate, on;
    double longBeats = 1.0, shortBeats = 0.125;
    int steps = 4;
    float duty = 0.5f, depth = 1.0f;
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
    const PV *pMin, *pMax;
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
    const PV *pBits, *pDown;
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
    const PV *pTime, *pFb, *pPing, *pTone, *pLow, *pDuck;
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
    const PV *pSize, *pDamp, *pWidth, *pLow, *pDuck;
    juce::Reverb verb;
    OnePoleLP hp[2];
    float duck = 0;
};
} // namespace

std::unique_ptr<Effect> createEffect (int id, int slot, juce::AudioProcessorValueTreeState& apvts)
{
    std::vector<std::unique_ptr<PV>> store;
    ParamReader p { apvts, id, slot, &store };
    std::unique_ptr<Effect> fx;
    switch (id)
    {
        case Volume:    fx = std::make_unique<VolumeFx> (p); break;
        case Filter:    fx = std::make_unique<FilterFx> (p); break;
        case Pan:       fx = std::make_unique<PanFx> (p); break;
        case Width:     fx = std::make_unique<WidthFx> (p); break;
        case Stutter:   fx = std::make_unique<StutterFx> (p); break;
        case Scratch:   fx = std::make_unique<ScratchFx> (p); break;
        case Turntable: fx = std::make_unique<TurntableFx> (p); break;
        case Reverse:   fx = std::make_unique<ReverseFx> (p); break;
        case Pitch:     fx = std::make_unique<PitchFx> (p); break;
        case Crush:     fx = std::make_unique<CrushFx> (p); break;
        case Echo:      fx = std::make_unique<EchoFx> (p); break;
        case Reverb:    fx = std::make_unique<ReverbFx> (p); break;
        case Trans:     fx = std::make_unique<TransFx> (p); break;
        case Time:      fx = std::make_unique<TimeFx> (p); break;
        default:        return nullptr;
    }
    fx->type = id;
    fx->params = std::move (store);
    return fx;
}
} // namespace br
