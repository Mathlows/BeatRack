#include "CurveBank.h"
#include "Presets.h"

namespace br
{
CurveBank::CurveBank()
{
    for (auto& s : slots)
        for (auto& t : s.tables) t.assign (kTableSize, 0.0f);
    for (int e = 0; e < kNumSlots; ++e) resetSlot (e, 0);
}

void CurveBank::render (const Curve& c, std::vector<float>& t)
{
    for (int i = 0; i < kTableSize; ++i)
    {
        t[(size_t) i] = c.eval ((float) i / (float) (kTableSize - 1));
    }
}

void CurveBank::set (int e, int lane, int p, const Curve& c)
{
    auto& s = slot (e, lane, p);
    s.curve = c;
    const int back = 1 - s.front.load (std::memory_order_relaxed);
    render (c, s.tables[(size_t) back]);
    s.front.store (back, std::memory_order_release);
    ++version;
}

void CurveBank::resetSlot (int s, int type)
{
    for (int p = 0; p < kNumPatterns; ++p)
    {
        auto preset = defaultPattern (juce::jmax (0, type), p);
        set (s, kLaneMain, p, preset.main);
        set (s, kLaneMix, p, preset.mix ? *preset.mix : Curve::flat (1.0f));
    }
}

void CurveBank::copySlot (int from, int to)
{
    if (from == to) return;
    for (int l = 0; l < kNumLanes; ++l)
        for (int p = 0; p < kNumPatterns; ++p)
            set (to, l, p, get (from, l, p));
}

void CurveBank::swapSlots (int a, int b)
{
    if (a == b) return;
    for (int l = 0; l < kNumLanes; ++l)
        for (int p = 0; p < kNumPatterns; ++p)
        {
            const Curve ca = get (a, l, p), cb = get (b, l, p);
            set (a, l, p, cb);
            set (b, l, p, ca);
        }
}

juce::ValueTree CurveBank::toValueTree() const
{
    juce::ValueTree v ("CURVES");
    v.setProperty ("format", 2, nullptr);
    for (int e = 0; e < kNumSlots; ++e)
        for (int l = 0; l < kNumLanes; ++l)
            for (int p = 0; p < kNumPatterns; ++p)
            {
                juce::ValueTree c ("C");
                c.setProperty ("slot", e, nullptr);
                c.setProperty ("lane", l, nullptr);
                c.setProperty ("pattern", p, nullptr);
                c.setProperty ("pts", get (e, l, p).toString(), nullptr);
                v.appendChild (c, nullptr);
            }
    return v;
}

void CurveBank::fromValueTree (const juce::ValueTree& v)
{
    if (! v.isValid()) return;
    for (auto c : v)
    {
        const int e = c.getProperty ("slot", -1);
        const int l = c.getProperty ("lane");
        const int p = c.getProperty ("pattern");
        if (e < 0 || e >= kNumSlots || l < 0 || l >= kNumLanes || p < 0 || p >= kNumPatterns) continue;
        set (e, l, p, Curve::fromString (c.getProperty ("pts").toString()));
    }
}

void CurveBank::fromLegacyValueTree (const juce::ValueTree& v, std::function<int (const juce::String&)> slotForKey)
{
    if (! v.isValid()) return;
    for (auto c : v)
    {
        const int e = slotForKey (c.getProperty ("fx").toString());
        const int l = c.getProperty ("lane");
        const int p = c.getProperty ("pattern");
        if (e < 0 || e >= kNumSlots || l < 0 || l >= kNumLanes || p < 0 || p >= kNumPatterns) continue;
        set (e, l, p, Curve::fromString (c.getProperty ("pts").toString()));
    }
}
} // namespace br
