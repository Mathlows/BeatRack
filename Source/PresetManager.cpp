#include "PresetManager.h"
#include "Presets.h"

namespace br
{
static juce::File& rootOverride()
{
    static juce::File f;
    return f;
}
void PresetManager::setRootDirOverride (const juce::File& dir) { rootOverride() = dir; }

juce::File PresetManager::rootDir()
{
    if (rootOverride() != juce::File()) return rootOverride();
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("BeatRack").getChildFile ("Presets");
}
juce::File PresetManager::globalDir() { return rootDir().getChildFile ("Global"); }
juce::File PresetManager::effectDir (int e) { return rootDir().getChildFile (effectInfo (e).name); }

juce::String PresetManager::legalName (const juce::String& name)
{
    return juce::File::createLegalFileName (name.trim()).substring (0, 80);
}

std::vector<PresetManager::Entry> PresetManager::scan (const juce::File& dir, const juce::String& ext)
{
    std::vector<Entry> out;
    if (! dir.isDirectory()) return out;
    auto files = dir.findChildFiles (juce::File::findFiles, false, "*" + ext);
    files.sort();
    for (auto& f : files)
        out.push_back ({ f.getFileNameWithoutExtension(), false, -1, f });
    return out;
}

bool PresetManager::deleteEntry (const Entry& e)
{
    return ! e.factory && e.file.existsAsFile() && e.file.moveToTrash();
}

//==============================================================================
juce::StringArray PresetManager::factoryGlobalNames()
{
    return { "Init", "Echo out (fin de 4 mesures)", "Tape stop (fin de 4 mesures)", "Build stutter + filtre",
             "Trans 1/16 + reverse fin de phrase", "Tout au MIDI (Trigger MIDI, Trig)" };
}

std::vector<PresetManager::Entry> PresetManager::globalList() const
{
    std::vector<Entry> out;
    auto names = factoryGlobalNames();
    for (int i = 0; i < names.size(); ++i) out.push_back ({ names[i], true, i, {} });
    for (auto& e : scan (globalDir(), ".brpreset")) out.push_back (e);
    return out;
}

void PresetManager::setParam (int e, const char* id, float value)
{
    if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (e < 0 ? juce::String (id) : pid (e, id))))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (value));
        p->endChangeGesture();
    }
}

void PresetManager::resetAll()
{
    for (auto* p : proc.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            rp->setValueNotifyingHost (rp->getDefaultValue());
    proc.curves.resetToDefaults();
    std::array<int, NumEffects> o;
    for (int i = 0; i < NumEffects; ++i) o[(size_t) i] = i;
    proc.setOrder (o);
    for (auto& n : proc.presetNames.fx) n.clear();
}

void PresetManager::resetEffect (int e)
{
    const juce::String prefix = juce::String (effectInfo (e).key) + "_";
    for (auto* p : proc.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (rp->paramID.startsWith (prefix) && rp->paramID != prefix + "on")
                rp->setValueNotifyingHost (rp->getDefaultValue());
    for (int p = 0; p < kNumPatterns; ++p)
    {
        auto preset = defaultPattern (e, p);
        proc.curves.set (e, kLaneMain, p, preset.main);
        proc.curves.set (e, kLaneMix, p, preset.mix ? *preset.mix : Curve::flat (1.0f));
    }
}

void PresetManager::buildFactoryGlobal (int index)
{
    resetAll();
    const auto div = [] (const char* n) { return (float) divisionIndex (n); };
    switch (index)
    {
        case 1: // Echo out : la dernière mesure part dans l'écho, le son sec est coupé
            setParam (Echo, "on", 1);
            setParam (Echo, "rate", div ("4 bars"));
            setParam (Echo, "feedback", 0.62f);
            setParam (Echo, "duck", 1.0f);
            setParam (Echo, "time", div ("1/4D"));
            proc.curves.set (Echo, kLaneMain, 0, Curve::fromList ({ { 0, 0, 0 }, { 0.75f, 0, 0 }, { 0.75f, 1, 0 }, { 1, 1, 0 } }));
            break;
        case 2: // Tape stop sur la dernière demi-mesure de 4 mesures
            setParam (Turntable, "on", 1);
            setParam (Turntable, "rate", div ("4 bars"));
            proc.curves.set (Turntable, kLaneMain, 0, Curve::fromList ({ { 0, 1, 0 }, { 0.875f, 1, 0.35f }, { 1, 0.5f, 0 } }));
            break;
        case 3: // Montée : stutter qui accélère + filtre passe-haut qui s'ouvre, sur 2 mesures
            setParam (Stutter, "on", 1);
            setParam (Stutter, "rate", div ("2 bars"));
            setParam (Stutter, "roll", 1);
            setParam (Stutter, "slice", div ("1/4"));
            setParam (Stutter, "pattern", 4);    // "Roll build"
            setParam (Filter, "on", 1);
            setParam (Filter, "rate", div ("2 bars"));
            setParam (Filter, "type", 1);
            setParam (Filter, "min", 20.0f);
            setParam (Filter, "max", 1500.0f);
            proc.curves.set (Filter, kLaneMain, 0, Curve::fromList ({ { 0, 0, 0 }, { 0.5f, 0, -0.3f }, { 1, 1, 0 } }));
            break;
        case 4: // Trans 1/16 sur le dernier temps + reverse sur place de la dernière mesure sur 4
            setParam (Trans, "on", 1);
            setParam (Trans, "pattern", 2);      // "1/16 dernier temps"
            setParam (Reverse, "on", 1);
            setParam (Reverse, "rate", div ("4 bars"));
            proc.curves.set (Reverse, kLaneMain, 0, Curve::fromList ({ { 0, 0, 0 }, { 0.9375f, 0, 0 }, { 0.9375f, 1, 0 }, { 1, 1, 0 } }));
            break;
        case 5: // Tous les effets prêts à être joués depuis le piano roll
            for (int e = 0; e < NumEffects; ++e)
            {
                setParam (e, "on", 1);
                setParam (e, "trigger", (float) TrigMidi);
                setParam (e, "mode", (float) ModeTrig);
            }
            setParam (Reverse, "revmode", (float) RevCdj);   // pas de latence pour jouer en direct
            break;
        default: break;
    }
    proc.syncPatternsFromParams();
}

bool PresetManager::loadGlobal (const Entry& e)
{
    if (e.factory)
    {
        buildFactoryGlobal (e.factoryIndex);
        proc.presetNames.global = e.name;
        ++proc.presetNames.version;
        return true;
    }
    auto xml = juce::XmlDocument::parse (e.file);
    if (xml == nullptr) return false;
    auto tree = juce::ValueTree::fromXml (*xml);
    if (! tree.hasType (proc.apvts.state.getType())) return false;
    proc.applyStateTree (tree, false);
    proc.presetNames.global = e.name;
    ++proc.presetNames.version;
    return true;
}

bool PresetManager::saveGlobal (const juce::String& name)
{
    const auto n = legalName (name);
    if (n.isEmpty()) return false;
    globalDir().createDirectory();
    proc.presetNames.global = n;
    auto tree = proc.createStateTree();
    tree.removeProperty ("uiEffect", nullptr);
    auto f = globalDir().getChildFile (n + ".brpreset");
    if (auto xml = tree.createXml(); xml != nullptr && xml->writeTo (f))
    {
        ++proc.presetNames.version;
        return true;
    }
    return false;
}

void PresetManager::step (int delta)
{
    auto list = globalList();
    if (list.empty()) return;
    int idx = -1;
    for (int i = 0; i < (int) list.size(); ++i)
        if (list[(size_t) i].name == currentGlobal()) idx = i;
    idx = idx < 0 ? 0 : (idx + delta + (int) list.size()) % (int) list.size();
    loadGlobal (list[(size_t) idx]);
}

//==============================================================================
std::vector<PresetManager::Entry> PresetManager::effectList (int effect) const
{
    std::vector<Entry> out;
    out.push_back ({ u8s ("Défaut"), true, 0, {} });
    for (auto& e : scan (effectDir (effect), ".brfx")) out.push_back (e);
    return out;
}

bool PresetManager::loadEffect (int effect, const Entry& e)
{
    if (e.factory)
    {
        resetEffect (effect);
        proc.presetNames.fx[(size_t) effect] = u8s ("Défaut");
        proc.syncPatternsFromParams();
        return true;
    }
    auto xml = juce::XmlDocument::parse (e.file);
    if (xml == nullptr) return false;
    if (! proc.applyEffectTree (effect, juce::ValueTree::fromXml (*xml))) return false;
    proc.presetNames.fx[(size_t) effect] = e.name;
    ++proc.presetNames.version;
    return true;
}

bool PresetManager::saveEffect (int effect, const juce::String& name)
{
    const auto n = legalName (name);
    if (n.isEmpty()) return false;
    effectDir (effect).createDirectory();
    auto f = effectDir (effect).getChildFile (n + ".brfx");
    if (auto xml = proc.createEffectTree (effect).createXml(); xml != nullptr && xml->writeTo (f))
    {
        proc.presetNames.fx[(size_t) effect] = n;
        ++proc.presetNames.version;
        return true;
    }
    return false;
}
} // namespace br
