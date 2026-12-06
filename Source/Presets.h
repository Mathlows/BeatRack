#pragma once
#include "Curve.h"
#include <optional>

namespace br
{
struct ShapePreset
{
    juce::String name;
    Curve main;
    std::optional<Curve> mix;   // si présent : applique aussi la courbe de mix (et active la mix lane)
};

// Formes génériques (valables pour toute courbe)
const std::vector<ShapePreset>& genericPresets();
// Formes propres à un effet (scratch, tape stop, stutter...)
const std::vector<ShapePreset>& effectPresets (int effect);
// Les 8 patterns par défaut d'un effet
ShapePreset defaultPattern (int effect, int pattern);

Curve gateCurve (int steps, float duty, float on = 1.0f, float off = 0.0f);
} // namespace br
