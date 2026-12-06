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
    static juce::File effectDir (int type);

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

    // --- Effet (par slot ; les fichiers sont rangés par type d'effet) ---
    std::vector<Entry> effectList (int slot) const;
    bool loadEffect (int slot, const Entry& e);
    bool saveEffect (int slot, const juce::String& name);
    juce::String currentEffect (int slot) const { return proc.presetNames.fx[(size_t) slot]; }

    static bool deleteEntry (const Entry& e);
    static juce::String legalName (const juce::String& name);

    // Remet tout (un Volume seul) / un slot aux valeurs par défaut (sans toucher à son on/off)
    void resetAll();
    void resetEffect (int slot);

    static juce::StringArray factoryGlobalNames();

private:
    BeatRackProcessor& proc;
    void buildFactoryGlobal (int index);
    void setParam (int slot, const char* id, float value);
    static std::vector<Entry> scan (const juce::File& dir, const juce::String& ext);
};
} // namespace br
