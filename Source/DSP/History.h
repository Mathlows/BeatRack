#pragma once
#include <juce_core/juce_core.h>
#include <vector>
#include <cmath>

namespace br
{
// Buffer circulaire stéréo, lecture fractionnaire (Hermite 4 points).
class History
{
public:
    void prepare (double seconds, double sr)
    {
        int n = 1;
        while (n < (int) (seconds * sr) + 8) n <<= 1;
        l.assign ((size_t) n, 0.0f);
        r.assign ((size_t) n, 0.0f);
        mask = n - 1;
        w = 0;
        written = 0;
    }
    void clear() { std::fill (l.begin(), l.end(), 0.0f); std::fill (r.begin(), r.end(), 0.0f); written = 0; }

    inline void push (float a, float b) noexcept
    {
        l[(size_t) w] = a;
        r[(size_t) w] = b;
        w = (w + 1) & mask;
        ++written;
    }

    int capacity() const noexcept { return mask + 1; }
    long long totalWritten() const noexcept { return written; }
    double maxDelay() const noexcept { return (double) capacity() - 8.0; }

    // delay = nombre d'échantillons dans le passé ; 0 = dernier échantillon écrit.
    inline void read (double delay, float& a, float& b) const noexcept
    {
        delay = juce::jlimit (0.0, maxDelay(), delay);
        // On lit autour de pos = (w - 1) - delay. Hermite a besoin de pos-1 .. pos+2 :
        // pour delay < 2 on retombe sur une interpolation linéaire (pas d'échantillon "futur").
        const double pos = (double) (w - 1) - delay;
        const double fl = std::floor (pos);
        const float f = (float) (pos - fl);
        const int i0 = (int) fl;
        if (delay < 2.0)
        {
            const int a0 = i0 & mask, a1 = (i0 + 1) & mask;   // a1 <= dernier écrit tant que delay >= 0
            a = l[(size_t) a0] + (l[(size_t) a1] - l[(size_t) a0]) * f;
            b = r[(size_t) a0] + (r[(size_t) a1] - r[(size_t) a0]) * f;
            return;
        }
        const int im1 = (i0 - 1) & mask, ia = i0 & mask, ip1 = (i0 + 1) & mask, ip2 = (i0 + 2) & mask;
        a = hermite (f, l[(size_t) im1], l[(size_t) ia], l[(size_t) ip1], l[(size_t) ip2]);
        b = hermite (f, r[(size_t) im1], r[(size_t) ia], r[(size_t) ip1], r[(size_t) ip2]);
    }

    // Lecture par position absolue (index d'échantillon depuis le début, entier)
    inline void readAbs (long long absIndex, float& a, float& b) const noexcept
    {
        const long long d = (written - 1) - absIndex;
        read ((double) juce::jmax (0LL, d), a, b);
    }

private:
    static inline float hermite (float t, float xm1, float x0, float x1, float x2) noexcept
    {
        const float c0 = x0;
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * t + c2) * t + c1) * t + c0;
    }

    std::vector<float> l, r;
    int mask = 0, w = 0;
    long long written = 0;
};

// Lecteur à deux têtes : un saut de position se fait en fondu enchaîné (pas de clic).
// readAA() filtre l'aliasing quand la tête va vite (moyenne sur l'intervalle parcouru).
class XfadeTap
{
public:
    double delay = 0.0;

    void setFade (int samples) { fadeLen = juce::jmax (1, samples); }
    void jumpTo (double newDelay)
    {
        // l'ancienne tête continue à SA vitesse pendant le fondu (pas de cassure de vitesse audible)
        oldInc = delay - prevDelay;
        oldDelay = delay;
        delay = newDelay;
        prevDelay = newDelay;
        fade = fadeLen;
    }
    void reset (double d = 0.0) { delay = prevDelay = oldDelay = d; oldInc = 0.0; fade = 0; }
    void advance (double inc) { prevDelay = delay; delay += inc; oldDelay += oldInc; }
    void clamp (double lo, double hi)
    {
        delay = juce::jlimit (lo, hi, delay);
        oldDelay = juce::jlimit (lo, hi, oldDelay);
    }
    // Vitesse de lecture du dernier pas (1 = normal, 0 = arrêt, < 0 = arrière)
    double speed() const noexcept { return 1.0 - (delay - prevDelay); }

    inline void read (const History& h, float& a, float& b) noexcept
    {
        h.read (delay, a, b);
        mixOld (h, a, b);
    }

    inline void readAA (const History& h, float& a, float& b) noexcept
    {
        const double s = speed();
        const double as = std::abs (s);
        if (as <= 1.25)
            h.read (delay, a, b);
        else
        {
            // N lectures réparties sur l'intervalle parcouru pendant cet échantillon = filtre anti-repliement
            const int n = juce::jmin (24, (int) std::ceil (as * 1.5));
            float sa = 0.0f, sb = 0.0f;
            for (int j = 0; j < n; ++j)
            {
                float x, y;
                h.read (delay + s * ((j + 0.5) / n), x, y);
                sa += x; sb += y;
            }
            a = sa / (float) n;
            b = sb / (float) n;
        }
        mixOld (h, a, b);
    }

private:
    inline void mixOld (const History& h, float& a, float& b) noexcept
    {
        if (fade > 0)
        {
            float oa, ob;
            h.read (oldDelay, oa, ob);
            const float g = (float) fade / (float) fadeLen; // poids de l'ancienne tête
            a = a * (1.0f - g) + oa * g;
            b = b * (1.0f - g) + ob * g;
            --fade;
        }
    }

    double oldDelay = 0.0, prevDelay = 0.0, oldInc = 0.0;
    int fade = 0, fadeLen = 256;
};
} // namespace br
