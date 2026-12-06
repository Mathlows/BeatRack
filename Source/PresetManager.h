#pragma once
#include "PluginProcessor.h"

namespace br
{
// Presets globaux (tout le plugin) et presets d'effet (réglages + 8 patterns d'un effet).
// Fichiers utilisateur : Documents/BeatRack/Presets/Global/*.brpreset et Documents/BeatRack/Presets/<Effet>/*.brfx
class PresetManager
{
public:
    explicit PresetManager (BeatRackProcessor& p) : proc (p) {}

    static juce::File rootDir();
    static void setRootDirOverride (const juce::File& dir);   // tests
    static juce::File globalDir();
    static juce::File effectDir (int effect);

    struct Entry
    {
        juce::String name;
        bool factory = false;
        int factoryIndex = -1;
        juce::File file;
    };

    // --- Global ---
    std::vector<Entry> globalList() const;
    bool loadGlobal (const Entry& e);
    bool saveGlobal (const juce::String& name);
    void step (int delta);     // preset global précédent / suivant
    juce::String currentGlobal() const { return proc.presetNames.global; }

    // --- Effet ---
    std::vector<Entry> effectList (int effect) const;
    bool loadEffect (int effect, const Entry& e);
    bool saveEffect (int effect, const juce::String& name);
    juce::String currentEffect (int effect) const { return proc.presetNames.fx[(size_t) effect]; }

    static bool deleteEntry (const Entry& e);
    static juce::String legalName (const juce::String& name);

    // Remet tout / un effet aux valeurs par défaut (sans toucher au on/off de l'effet)
    void resetAll();
    void resetEffect (int effect);

    static juce::StringArray factoryGlobalNames();

private:
    BeatRackProcessor& proc;
    void buildFactoryGlobal (int index);
    void setParam (int effect, const char* id, float value);
    static std::vector<Entry> scan (const juce::File& dir, const juce::String& ext);
};
} // namespace br
