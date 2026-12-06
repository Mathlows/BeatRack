#include "CurveBank.h"
#include "Presets.h"

namespace br
{
CurveBank::CurveBank()
{
    for (auto& s : slots)
        for (auto& t : s.tables) t.assign (kTableSize, 0.0f);
    resetToDefaults();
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

void CurveBank::resetToDefaults()
{
    for (int e = 0; e < NumEffects; ++e)
        for (int p = 0; p < kNumPatterns; ++p)
        {
            auto preset = defaultPattern (e, p);
            set (e, kLaneMain, p, preset.main);
            set (e, kLaneMix, p, preset.mix ? *preset.mix : Curve::flat (1.0f));
        }
}

juce::ValueTree CurveBank::toValueTree() const
{
    juce::ValueTree v ("CURVES");
    for (int e = 0; e < NumEffects; ++e)
        for (int l = 0; l < kNumLanes; ++l)
            for (int p = 0; p < kNumPatterns; ++p)
            {
                juce::ValueTree c ("C");
                c.setProperty ("fx", effectInfo (e).key, nullptr);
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
        const auto key = c.getProperty ("fx").toString();
        int e = -1;
        for (int i = 0; i < NumEffects; ++i)
            if (key == effectInfo (i).key) e = i;
        const int l = c.getProperty ("lane");
        const int p = c.getProperty ("pattern");
        if (e < 0 || l < 0 || l >= kNumLanes || p < 0 || p >= kNumPatterns) continue;
        set (e, l, p, Curve::fromString (c.getProperty ("pts").toString()));
    }
}
} // namespace br
