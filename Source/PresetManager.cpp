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

void PresetManager::setParam (int slot, const char* id, float value)
{
    if (slot < 0)
    {
        if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (id)))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (value));
            p->endChangeGesture();
        }
        return;
    }
    proc.setSlotValue (slot, id, value);
}

void PresetManager::resetAll()
{
    if (auto* p = proc.apvts.getParameter ("out")) p->setValueNotifyingHost (p->getDefaultValue());
    for (int s = 0; s < kNumSlots; ++s)
        if (proc.getSlotType (s) >= 0) proc.setSlotType (s, kNoEffect);
    proc.setSlotType (0, Volume);
    std::array<int, kNumSlots> o;
    for (int i = 0; i < kNumSlots; ++i) o[(size_t) i] = i;
    proc.setOrder (o);
    proc.updateLatencyState();
    for (auto& n : proc.presetNames.fx) n.clear();
}

void PresetManager::resetEffect (int s)
{
    const int t = proc.getSlotType (s);
    if (t < 0) return;
    const bool on = proc.slotValue (s, "on") > 0.5f;
    for (auto& name : commonParamNames())
        if (name != "on")
            if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (slotPid (s, name))))
                p->setValueNotifyingHost (p->getDefaultValue());
    for (auto& d : specDefs (t)) proc.setSlotValue (s, d.id, d.def);
    proc.setSlotValue (s, "on", on ? 1.0f : 0.0f);
    proc.curves.resetSlot (s, t);
}

void PresetManager::buildFactoryGlobal (int index)
{
    resetAll();
    const auto div = [] (const char* n) { return (float) divisionIndex (n); };
    auto add = [this] (int type) {
        // le Volume de départ est remplacé par le premier effet du preset
        if (proc.visibleSlots().size() == 1 && proc.getSlotType (0) == Volume && proc.slotValue (0, "on") < 0.5f)
        {
            proc.setSlotType (0, type);
            proc.setSlotValue (0, "on", 1.0f);
            return 0;
        }
        return proc.addEffect (type);
    };
    switch (index)
    {
        case 1: // Echo out : la dernière mesure part dans l'écho, le son sec est coupé
        {
            const int s = add (Echo);
            setParam (s, "rate", div ("4 bars"));
            setParam (s, "feedback", 0.62f);
            setParam (s, "duck", 1.0f);
            setParam (s, "time", div ("1/4D"));
            proc.curves.set (s, kLaneMain, 0, Curve::fromList ({ { 0, 0, 0 }, { 0.75f, 0, 0 }, { 0.75f, 1, 0 }, { 1, 1, 0 } }));
            break;
        }
        case 2: // Tape stop sur la dernière demi-mesure de 4 mesures
        {
            const int s = add (Turntable);
            setParam (s, "rate", div ("4 bars"));
            proc.curves.set (s, kLaneMain, 0, Curve::fromList ({ { 0, 1, 0 }, { 0.875f, 1, 0.35f }, { 1, 0.5f, 0 } }));
            break;
        }
        case 3: // Montée : stutter qui accélère + filtre passe-haut qui s'ouvre, sur 2 mesures
        {
            const int s = add (Stutter);
            setParam (s, "rate", div ("2 bars"));
            setParam (s, "roll", 1);
            setParam (s, "slice", div ("1/4"));
            setParam (s, "pattern", 4);    // "Roll build"
            const int f = add (Filter);
            setParam (f, "rate", div ("2 bars"));
            setParam (f, "type", FltHP);
            setParam (f, "min", 20.0f);
            setParam (f, "max", 1500.0f);
            proc.curves.set (f, kLaneMain, 0, Curve::fromList ({ { 0, 0, 0 }, { 0.5f, 0, -0.3f }, { 1, 1, 0 } }));
            break;
        }
        case 4: // Trans 1/16 sur le dernier temps + reverse sur place de la dernière mesure sur 4
        {
            const int r = add (Reverse);
            setParam (r, "rate", div ("4 bars"));
            proc.curves.set (r, kLaneMain, 0, Curve::fromList ({ { 0, 0, 0 }, { 0.9375f, 0, 0 }, { 0.9375f, 1, 0 }, { 1, 1, 0 } }));
            const int t = add (Trans);
            setParam (t, "pattern", 2);      // "1/16 dernier temps"
            break;
        }
        case 5: // Les effets principaux prêts à être joués depuis le piano roll (C = 1er onglet, C# = 2e...)
        {
            for (int type : { Volume, Filter, Stutter, Echo, Reverb, Turntable, Reverse, Time, Trans, Pan })
            {
                const int s = add (type);
                setParam (s, "trigger", (float) TrigMidi);
                setParam (s, "mode", (float) ModeTrig);
                if (type == Reverse) setParam (s, "revmode", (float) RevCdj);   // pas de latence pour jouer en direct
            }
            break;
        }
        default: break;
    }
    proc.updateLatencyState();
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
    tree.removeProperty ("uiSlot", nullptr);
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
std::vector<PresetManager::Entry> PresetManager::effectList (int slot) const
{
    std::vector<Entry> out;
    out.push_back ({ u8s ("Défaut"), true, 0, {} });
    const int t = proc.getSlotType (slot);
    if (t >= 0)
        for (auto& e : scan (effectDir (t), ".brfx")) out.push_back (e);
    return out;
}

bool PresetManager::loadEffect (int slot, const Entry& e)
{
    if (proc.getSlotType (slot) < 0) return false;
    if (e.factory)
    {
        resetEffect (slot);
        proc.presetNames.fx[(size_t) slot] = u8s ("Défaut");
        proc.syncPatternsFromParams();
        return true;
    }
    auto xml = juce::XmlDocument::parse (e.file);
    if (xml == nullptr) return false;
    if (! proc.applyEffectTree (slot, juce::ValueTree::fromXml (*xml))) return false;
    proc.presetNames.fx[(size_t) slot] = e.name;
    ++proc.presetNames.version;
    proc.updateLatencyState();
    return true;
}

bool PresetManager::saveEffect (int slot, const juce::String& name)
{
    const auto n = legalName (name);
    const int t = proc.getSlotType (slot);
    if (n.isEmpty() || t < 0) return false;
    effectDir (t).createDirectory();
    auto f = effectDir (t).getChildFile (n + ".brfx");
    if (auto xml = proc.createEffectTree (slot).createXml(); xml != nullptr && xml->writeTo (f))
    {
        proc.presetNames.fx[(size_t) slot] = n;
        ++proc.presetNames.version;
        return true;
    }
    return false;
}
} // namespace br
