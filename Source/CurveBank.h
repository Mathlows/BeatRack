#pragma once
#include "Curve.h"
#include "Params.h"
#include <array>
#include <atomic>

namespace br
{
// Stocke toutes les courbes (slot x lane x pattern).
// Le thread UI édite les points ; le thread audio lit une table pré-calculée (double buffer, sans verrou).
class CurveBank
{
public:
    static constexpr int kTableSize = 4096;

    CurveBank();

    const Curve& get (int e, int lane, int p) const { return slot (e, lane, p).curve; }
    void set (int e, int lane, int p, const Curve& c);   // thread UI uniquement
    void resetSlot (int slot, int type);       // les 8 patterns par défaut d'un type d'effet
    void copySlot (int from, int to);
    void swapSlots (int a, int b);

    inline float lookup (int e, int lane, int p, double phase) const noexcept
    {
        const auto& s = slot (e, lane, p);
        const float* t = s.tables[(size_t) s.front.load (std::memory_order_acquire)].data();
        const double pos = juce::jlimit (0.0, 1.0, phase) * (kTableSize - 1);
        const int i = (int) pos;
        if (i >= kTableSize - 1) return t[kTableSize - 1];
        const float f = (float) (pos - i);
        return t[i] + (t[i + 1] - t[i]) * f;
    }

    juce::ValueTree toValueTree() const;
    void fromValueTree (const juce::ValueTree& v);
    // ancien format (une courbe par type d'effet) : slotForKey renvoie le slot d'un type, ou -1
    void fromLegacyValueTree (const juce::ValueTree& v, std::function<int (const juce::String&)> slotForKey);

    // incrémenté à chaque modification (l'UI s'en sert pour se redessiner)
    std::atomic<int> version { 0 };

private:
    struct Slot
    {
        Curve curve;
        std::array<std::vector<float>, 2> tables;
        std::atomic<int> front { 0 };
    };
    std::array<Slot, kNumSlots * kNumLanes * kNumPatterns> slots;

    static int index (int e, int lane, int p) { return (e * kNumLanes + lane) * kNumPatterns + p; }
    Slot& slot (int e, int lane, int p) { return slots[(size_t) index (e, lane, p)]; }
    const Slot& slot (int e, int lane, int p) const { return slots[(size_t) index (e, lane, p)]; }
    static void render (const Curve& c, std::vector<float>& t);
};
} // namespace br
