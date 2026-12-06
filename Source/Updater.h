#pragma once
#include <juce_core/juce_core.h>
#include <functional>

namespace br
{
// Mise à jour depuis les releases GitHub (Mathlows/BeatRack).
struct ReleaseInfo
{
    bool ok = false;            // la requête a abouti
    juce::String error;
    juce::String version;       // "0.6.0" (sans le v)
    juce::String notes;         // texte de la release
    juce::String pageUrl;       // page web de la release
    juce::String assetUrl;      // zip pour cette plateforme
    juce::String assetName;
    bool isNewer = false;       // plus récent que la version installée
};

juce::String currentVersion();
bool isNewerVersion (const juce::String& candidate, const juce::String& current);
// platform : "Windows" ou "macOS" (nom présent dans le zip de la release)
ReleaseInfo parseRelease (const juce::String& json, const juce::String& platform, const juce::String& current);
juce::String platformName();

namespace Updater
{
    // Les rappels sont appelés sur le thread UI.
    void check (std::function<void (const ReleaseInfo&)> done);
    void install (const ReleaseInfo& info, std::function<void (bool ok, const juce::String& message)> done);

    // Résultat de la dernière vérification (thread UI)
    const ReleaseInfo* lastResult();
    bool autoCheckDone();
    void setAutoCheckDone();
}
} // namespace br
