#include "Curve.h"
#include <algorithm>
#include <cmath>

namespace br
{
Curve::Curve() { pts = { { 0.0f, 0.5f, 0.0f }, { 1.0f, 0.5f, 0.0f } }; }

Curve Curve::flat (float y)
{
    Curve c;
    c.pts = { { 0.0f, y, 0.0f }, { 1.0f, y, 0.0f } };
    return c;
}

Curve Curve::fromList (std::initializer_list<CurvePoint> l)
{
    Curve c;
    c.pts.assign (l.begin(), l.end());
    c.normalise();
    return c;
}

// Exponentielle normalisée. bend > 0 bombe la courbe vers le haut quel que soit le sens du segment.
float Curve::bendShape (float t, float bend, float y0, float y1)
{
    if (std::abs (bend) < 1.0e-4f || y0 == y1)
        return t;
    const float dir = y1 > y0 ? 1.0f : -1.0f;
    const float a = -bend * dir * 12.0f;
    return (std::exp (a * t) - 1.0f) / (std::exp (a) - 1.0f);
}

float Curve::eval (float x) const
{
    if (pts.empty()) return 0.0f;
    if (x <= pts.front().x) return pts.front().y;
    if (x >= pts.back().x) return pts.back().y;

    // dernier segment dont le début est <= x
    auto it = std::upper_bound (pts.begin(), pts.end(), x, [] (float v, const CurvePoint& p) { return v < p.x; });
    const auto& b = *it;
    const auto& a = *(it - 1);
    const float w = b.x - a.x;
    if (w <= 0.0f) return b.y;
    const float t = (x - a.x) / w;
    return a.y + (b.y - a.y) * bendShape (t, a.bend, a.y, b.y);
}

void Curve::normalise()
{
    for (auto& p : pts)
    {
        p.x = juce::jlimit (0.0f, 1.0f, p.x);
        p.y = juce::jlimit (0.0f, 1.0f, p.y);
        p.bend = juce::jlimit (-1.0f, 1.0f, p.bend);
    }
    std::stable_sort (pts.begin(), pts.end(), [] (const CurvePoint& a, const CurvePoint& b) { return a.x < b.x; });

    if (pts.empty()) pts.push_back ({ 0.0f, 0.5f, 0.0f });
    if (pts.front().x > 0.0f) pts.insert (pts.begin(), { 0.0f, pts.front().y, 0.0f });
    if (pts.back().x < 1.0f || pts.size() < 2) pts.push_back ({ 1.0f, pts.back().y, 0.0f });

    // Pas plus de deux points au même x (garde le premier et le dernier)
    std::vector<CurvePoint> out;
    out.reserve (pts.size());
    for (size_t i = 0; i < pts.size(); ++i)
    {
        const bool samePrev = i > 0 && pts[i].x == pts[i - 1].x;
        const bool sameNext = i + 1 < pts.size() && pts[i].x == pts[i + 1].x;
        if (samePrev && sameNext) continue;
        // point identique au précédent : inutile
        if (! out.empty() && out.back().x == pts[i].x && out.back().y == pts[i].y) { out.back().bend = pts[i].bend; continue; }
        out.push_back (pts[i]);
    }
    if (out.size() < 2) out.push_back ({ 1.0f, out.back().y, 0.0f });
    out.front().x = 0.0f;
    out.back().x = 1.0f;
    if ((int) out.size() > kMaxPoints) out.resize (kMaxPoints), out.back().x = 1.0f;
    pts = std::move (out);
}

void Curve::flipHorizontal()
{
    std::vector<CurvePoint> r;
    r.reserve (pts.size());
    for (int i = (int) pts.size() - 1; i >= 0; --i)
    {
        CurvePoint p = pts[(size_t) i];
        p.x = 1.0f - p.x;
        // le segment qui partait du point précédent (i-1) part maintenant de ce point, sens inversé
        p.bend = i > 0 ? pts[(size_t) i - 1].bend : 0.0f;
        r.push_back (p);
    }
    pts = std::move (r);
    normalise();
}

void Curve::flipVertical()
{
    for (auto& p : pts) { p.y = 1.0f - p.y; p.bend = -p.bend; }
}

void Curve::shift (float dx)
{
    // Décalage circulaire : new(x) = old(x - dx). On duplique la courbe sur [0, 2] et on extrait [1 - dx, 2 - dx].
    dx = dx - std::floor (dx);
    if (dx <= 0.0f) return;
    std::vector<CurvePoint> ext;
    for (auto p : pts) ext.push_back (p);
    for (auto p : pts) { p.x += 1.0f; ext.push_back (p); }

    const float a = 1.0f - dx, b = 2.0f - dx;
    auto segmentBend = [&] (float x) {
        for (size_t i = 0; i + 1 < ext.size(); ++i)
            if (ext[i].x <= x && x < ext[i + 1].x) return ext[i].bend;
        return 0.0f;
    };
    auto evalExt = [&] (float x) { return eval (x >= 1.0f ? x - 1.0f : x); };

    std::vector<CurvePoint> r;
    bool hasA = false, hasB = false;
    for (auto& p : ext) if (p.x == a) { r.push_back (p); hasA = true; }
    if (! hasA) r.push_back ({ a, evalExt (a), segmentBend (a) });
    for (auto& p : ext) if (p.x > a && p.x < b) r.push_back (p);
    for (auto& p : ext) if (p.x == b) { r.push_back (p); hasB = true; }
    if (! hasB) r.push_back ({ b, evalExt (b), 0.0f });
    for (auto& p : r) p.x -= a;
    pts = std::move (r);
    normalise();
}

void Curve::paint (float x0, float x1, float y, PaintShape shape)
{
    if (x1 < x0) std::swap (x0, x1);
    x0 = juce::jlimit (0.0f, 1.0f, x0);
    x1 = juce::jlimit (0.0f, 1.0f, x1);
    y = juce::jlimit (0.0f, 1.0f, y);
    if (x1 - x0 <= 0.0f) return;

    const float leftY = eval (x0 - 1.0e-6f);
    const float rightY = eval (x1 + 1.0e-6f);

    std::vector<CurvePoint> r;
    for (auto& p : pts) if (p.x < x0) r.push_back (p);
    // fin du segment précédent à x0 : il faut couper la courbure proprement -> point intermédiaire
    if (x0 > 0.0f)
    {
        if (! r.empty()) r.back().bend = 0.0f;
        r.push_back ({ x0, leftY, 0.0f });
    }

    switch (shape)
    {
        case PaintShape::Step:     r.push_back ({ x0, y, 0.0f }); r.push_back ({ x1, y, 0.0f }); break;
        case PaintShape::RampUp:   r.push_back ({ x0, 0.0f, 0.0f }); r.push_back ({ x1, y, 0.0f }); break;
        case PaintShape::RampDown: r.push_back ({ x0, y, 0.0f }); r.push_back ({ x1, 0.0f, 0.0f }); break;
        case PaintShape::Triangle: r.push_back ({ x0, 0.0f, 0.0f }); r.push_back ({ (x0 + x1) * 0.5f, y, 0.0f }); r.push_back ({ x1, 0.0f, 0.0f }); break;
    }

    if (x1 < 1.0f) r.push_back ({ x1, rightY, 0.0f });
    for (auto& p : pts) if (p.x > x1) r.push_back (p);
    pts = std::move (r);
    normalise();
}

juce::String Curve::toString() const
{
    juce::String s;
    for (auto& p : pts)
        s << juce::String (p.x, 5) << "," << juce::String (p.y, 5) << "," << juce::String (p.bend, 4) << ";";
    return s;
}

Curve Curve::fromString (const juce::String& s)
{
    Curve c;
    c.pts.clear();
    for (auto& tok : juce::StringArray::fromTokens (s, ";", ""))
    {
        auto v = juce::StringArray::fromTokens (tok, ",", "");
        if (v.size() >= 2)
            c.pts.push_back ({ v[0].getFloatValue(), v[1].getFloatValue(), v.size() > 2 ? v[2].getFloatValue() : 0.0f });
    }
    c.normalise();
    return c;
}

bool Curve::operator== (const Curve& o) const
{
    if (pts.size() != o.pts.size()) return false;
    for (size_t i = 0; i < pts.size(); ++i)
        if (pts[i].x != o.pts[i].x || pts[i].y != o.pts[i].y || pts[i].bend != o.pts[i].bend) return false;
    return true;
}
} // namespace br
