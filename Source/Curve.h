#pragma once
#include <juce_core/juce_core.h>
#include <vector>

namespace br
{
struct CurvePoint
{
    float x = 0, y = 0;
    float bend = 0;   // courbure du segment qui part de ce point, -1..1 (>0 = bombé vers le haut)
};

// Courbe "à la Serum" : points libres + courbure par segment. x et y dans [0, 1].
// Deux points peuvent partager le même x (marche verticale).
class Curve
{
public:
    std::vector<CurvePoint> pts;

    Curve();
    static Curve flat (float y);
    static Curve fromList (std::initializer_list<CurvePoint> l);

    float eval (float x) const;
    static float bendShape (float t, float bend, float y0, float y1);

    void normalise();               // tri, bornes, extrémités x=0 / x=1
    void flipHorizontal();
    void flipVertical();
    void shift (float dx);          // décalage circulaire

    enum class PaintShape { Step, RampUp, RampDown, Triangle };
    void paint (float x0, float x1, float y, PaintShape shape);   // remplace la zone [x0,x1]

    juce::String toString() const;
    static Curve fromString (const juce::String& s);

    bool operator== (const Curve& o) const;

    static constexpr int kMaxPoints = 512;
};
} // namespace br
