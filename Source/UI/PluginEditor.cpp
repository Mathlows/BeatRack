#include "PluginEditor.h"
#include "../Presets.h"

namespace br
{
namespace
{
const char* description (int e)
{
    switch (e)
    {
        case Volume:    return "Gain piloté par la courbe : gate, trance gate, ducking, coupures.";
        case Filter:    return "Filtre (LP, HP, BP, Notch, 24 dB, Comb, Flanger, Phaser) : la courbe balaie la fréquence entre Cutoff min et max. Reso / Fdbk = résonance ou réinjection.";
        case Pan:       return "Auto-pan : la courbe place le son entre Min (gauche) et Max (droite).";
        case Width:     return "Largeur stéréo : 0 % = mono, 100 % = normal, 200 % = élargi.";
        case Stutter:   return "Beat repeat : au-dessus du milieu, la tranche (Slice) est capturée puis répétée. Roll ON : plus c'est haut, plus c'est court.";
        case Scratch:   return "Scratch dessiné : la courbe = position dans le passé (bas = live, haut = Range en arrière). Max speed / Tone adoucissent, Level dose le volume du scratch.";
        case Turntable: return "Platine : la courbe = vitesse (haut = 1x, milieu = arrêt, bas = marche arrière). Level ne touche que les passages ralentis / arrêtés.";
        case Reverse:   return "Au-dessus du milieu : Sur place = le passage est joué à l'envers à sa place (2 s de latence, en tête de chaîne). CDJ = repart en arrière depuis ce point.";
        case Pitch:     return "Transposition entre Min et Max (demi-tons). Milieu = 0 st si Min / Max sont symétriques.";
        case Crush:     return "Bitcrusher + downsample : la courbe dose l'intensité.";
        case Echo:      return "Écho synchro en envoi : la queue continue après la courbe (echo out). Dry duck coupe le son sec pendant l'envoi.";
        case Reverb:    return "Reverb en envoi : la courbe dose l'envoi, la queue continue (reverb throw).";
        case Time:      return "Time (façon Gross Beat / TimeShaper) : courbe = décalage dans le passé. Palier = repeat, rampe = ralenti, montée rapide = reverse. 2e courbe = Volume.";
        case Trans:     return "Trans (DJM) : coupe le son en rythme sur la grille. La courbe choisit la valeur par paliers (bas = off, puis Long -> Short).";
        default:        return "";
    }
}

const char* kToolNames[] = { "Points", "Step", "Rampe /", "Rampe \\", "Triangle" };
const int kGrids[] = { 1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 64 };
const int kGridsY[] = { 1, 2, 3, 4, 5, 6, 8, 10, 12, 16, 24, 32 };
} // namespace

//==============================================================================
void MidiMapOverlay::paint (juce::Graphics& g)
{
    g.fillAll (col::bg.withAlpha (0.94f));
    auto r = getLocalBounds().reduced (40, 30);
    g.setColour (col::text);
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("MIDI map", r.removeFromTop (30), juce::Justification::centredLeft);
    g.setFont (juce::FontOptions (13.5f));
    g.setColour (col::textDim);
    g.drawFittedText (u8s ("Dans Ableton : sur une piste MIDI, \"MIDI To\" = la piste qui contient BeatRack, puis \"BeatRack\".\n"
                      "La note choisit l'onglet (C = 1er onglet, C# = 2e...), l'octave choisit le pattern. Avec Trigger = MIDI, l'effet ne joue que pendant la note.\n"
                      "En mode Trig / Env, chaque note redémarre la courbe. Notes sous C0 : relance sans changer de pattern. Si tu déplaces un onglet, sa note change."),
                      r.removeFromTop (64), juce::Justification::topLeft, 3);
    r.removeFromTop (10);

    static const char* notes[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const auto slots = proc.visibleSlots();
    const int rowH = juce::jmin (26, r.getHeight() / (kNumSlots + 2));
    const int firstW = 150;
    const int colW = (r.getWidth() - firstW) / kNumPatterns;
    auto header = r.removeFromTop (rowH);
    header.removeFromLeft (firstW);
    g.setColour (col::textDim);
    for (int p = 0; p < kNumPatterns; ++p)
        g.drawText ("Pattern " + juce::String (p + 1), header.removeFromLeft (colW), juce::Justification::centred);

    for (int pos = 0; pos < (int) slots.size(); ++pos)
    {
        const int sl = slots[(size_t) pos];
        const int t = proc.getSlotType (sl);
        auto row = r.removeFromTop (rowH);
        if (pos % 2 == 0) { g.setColour (col::panel); g.fillRect (row); }
        g.setColour (juce::Colour (effectInfo (t).colour));
        g.drawText (juce::String (pos + 1) + ". " + proc.slotName (sl), row.removeFromLeft (firstW).withTrimmedLeft (8), juce::Justification::centredLeft);
        g.setColour (col::text);
        for (int p = 0; p < kNumPatterns; ++p)
            g.drawText (juce::String (notes[pos]) + juce::String (p), row.removeFromLeft (colW), juce::Justification::centred);
    }
    g.setColour (col::textDim);
    g.drawText ("(noms de notes d'Ableton : C3 = note 60)  -  clic pour fermer", r.removeFromTop (24), juce::Justification::centredLeft);
}

//==============================================================================
BeatRackEditor::BeatRackEditor (BeatRackProcessor& p)
    : AudioProcessorEditor (p), proc (p), tabs (p), curve (p), presets (p)
{
    setLookAndFeel (&lnf);

    // --- Presets ---
    for (auto* b : { &gPrev, &gNext, &gName, &gSave, &fxPresetBtn, &fxSaveBtn }) addAndMakeVisible (b);
    gPrev.onClick = [this] { presets.step (-1); refreshPresetLabels(); };
    gNext.onClick = [this] { presets.step (1); refreshPresetLabels(); };
    gName.onClick = [this] { showGlobalMenu(); };
    gSave.onClick = [this] { saveGlobalAs(); };
    fxPresetBtn.onClick = [this] { showEffectMenu(); };
    fxSaveBtn.onClick = [this] { saveEffectAs(); };
    for (auto* b : { &gName, &fxPresetBtn })
    {
        b->getProperties().set ("keepCase", true);
        b->setColour (juce::TextButton::buttonColourId, col::display);
    }
    for (auto* l : { &gridLabel, &gridYLabel }) l->setColour (juce::Label::textColourId, col::text);
    gName.setTooltip ("Preset du plugin entier (tous les effets, courbes et ordre de la chaîne)");
    fxPresetBtn.setTooltip (u8s ("Preset de l'effet affiché (réglages + 8 patterns)"));
    gSave.setTooltip (u8s ("Enregistrer tout le plugin comme preset"));
    fxSaveBtn.setTooltip (u8s ("Enregistrer cet effet comme preset"));

    addAndMakeVisible (tabs);
    addAndMakeVisible (curve);
    tabs.onSelect = [this] (int e) { selectEffect (e); };
    curve.onEdited = [this] { undoBtn.setEnabled (curve.canUndo()); };

    // Lanes
    for (auto* b : { &laneMain, &laneMix }) { addAndMakeVisible (b); b->setClickingTogglesState (false); }
    laneMain.onClick = [this] { setLane (kLaneMain); };
    laneMix.onClick = [this] { setLane (kLaneMix); };
    addAndMakeVisible (mixLaneToggle);
    mixLaneToggle.onClick = [this] { curve.repaint(); };

    // Patterns
    for (int i = 0; i < kNumPatterns; ++i)
    {
        auto& b = patternBtns[(size_t) i];
        b.setButtonText (juce::String (i + 1));
        b.setTooltip ("Pattern " + juce::String (i + 1));
        b.onClick = [this, i] { proc.selectPattern (effect, i); curve.setTarget (effect, lane); };
        addAndMakeVisible (b);
    }
    addAndMakeVisible (copyBtn);
    addAndMakeVisible (pasteBtn);
    copyBtn.onClick = [this] {
        const int pt = proc.getCurrentPattern (effect);
        clipboard = std::make_pair (proc.curves.get (effect, kLaneMain, pt), proc.curves.get (effect, kLaneMix, pt));
    };
    pasteBtn.onClick = [this] {
        if (! clipboard) return;
        const int pt = proc.getCurrentPattern (effect);
        proc.curves.set (effect, kLaneMix, pt, clipboard->second);
        curve.setTarget (effect, kLaneMain);
        curve.apply (clipboard->first);
        curve.setTarget (effect, lane);
    };

    // Outils
    for (int i = 0; i < 5; ++i)
    {
        auto& b = toolBtns[(size_t) i];
        b.setButtonText (kToolNames[i]);
        b.onClick = [this, i] { curve.setTool ((CurveEditor::Tool) i); curve.repaint(); };
        addAndMakeVisible (b);
    }
    toolBtns[0].setTooltip (u8s ("Points : glisser = déplacer, double-clic = ajouter / supprimer, clic droit = supprimer, "
                            "poignée ronde au milieu d'un segment = courbure. Alt = sans grille."));
    toolBtns[1].setTooltip ("Peindre des marches sur la grille");

    for (auto* c : { (juce::Component*) &gridMinus, (juce::Component*) &gridPlus, (juce::Component*) &gridLabel,
                     (juce::Component*) &gridYMinus, (juce::Component*) &gridYPlus, (juce::Component*) &gridYLabel })
        addAndMakeVisible (c);
    for (auto* l : { &gridLabel, &gridYLabel })
    {
        l->setJustificationType (juce::Justification::centred);
        l->setFont (juce::FontOptions (13.0f));
    }
    auto stepGrid = [this] (int dir) {
        int idx = 0;
        for (int i = 0; i < (int) std::size (kGrids); ++i) if (kGrids[i] == curve.getGrid()) idx = i;
        idx = juce::jlimit (0, (int) std::size (kGrids) - 1, idx + dir);
        curve.setGrid (kGrids[idx]);
        gridLabel.setText ("X " + juce::String (kGrids[idx]), juce::dontSendNotification);
    };
    auto stepGridY = [this] (int dir) {
        int idx = 0;
        for (int i = 0; i < (int) std::size (kGridsY); ++i) if (kGridsY[i] == curve.getGridY()) idx = i;
        idx = juce::jlimit (0, (int) std::size (kGridsY) - 1, idx + dir);
        curve.setGridY (kGridsY[idx]);
        gridYLabel.setText ("Y " + juce::String (kGridsY[idx]), juce::dontSendNotification);
    };
    gridMinus.onClick = [stepGrid] { stepGrid (-1); };
    gridPlus.onClick = [stepGrid] { stepGrid (1); };
    gridYMinus.onClick = [stepGridY] { stepGridY (-1); };
    gridYPlus.onClick = [stepGridY] { stepGridY (1); };
    gridLabel.setText ("X " + juce::String (curve.getGrid()), juce::dontSendNotification);
    gridYLabel.setText ("Y " + juce::String (curve.getGridY()), juce::dontSendNotification);
    gridLabel.setTooltip (u8s ("Grille horizontale (temps) : nombre de cases"));
    gridYLabel.setTooltip (u8s ("Grille verticale (valeurs) : nombre de paliers"));

    addAndMakeVisible (scopeBtn);
    scopeBtn.setToggleState (true, juce::dontSendNotification);
    scopeBtn.onClick = [this] { curve.setShowScope (scopeBtn.getToggleState()); };
    scopeBtn.setTooltip (u8s ("Oscilloscope sous la courbe : gris = son entrant, couleur = son après l'effet"));

    addAndMakeVisible (snapBtn);
    snapBtn.setToggleState (true, juce::dontSendNotification);
    snapBtn.onClick = [this] { curve.setSnap (snapBtn.getToggleState()); };

    for (auto* b : { &shapesBtn, &flipHBtn, &flipVBtn, &shiftL, &shiftR, &undoBtn, &clearBtn }) addAndMakeVisible (b);
    shapesBtn.onClick = [this] { showShapesMenu(); };
    flipHBtn.onClick = [this] { auto c = curve.current(); c.flipHorizontal(); curve.apply (c); };
    flipVBtn.onClick = [this] { auto c = curve.current(); c.flipVertical(); curve.apply (c); };
    shiftL.onClick = [this] { auto c = curve.current(); c.shift (-1.0f / (float) curve.getGrid()); curve.apply (c); };
    shiftR.onClick = [this] { auto c = curve.current(); c.shift (1.0f / (float) curve.getGrid()); curve.apply (c); };
    undoBtn.onClick = [this] { curve.undo(); undoBtn.setEnabled (curve.canUndo()); };
    clearBtn.onClick = [this] { curve.apply (neutralCurve()); };
    undoBtn.setEnabled (false);
    flipHBtn.setTooltip ("Retourner horizontalement");
    flipVBtn.setTooltip ("Inverser verticalement");
    shiftL.setTooltip (u8s ("Décaler d'une case vers la gauche"));
    shiftR.setTooltip (u8s ("Décaler d'une case vers la droite"));

    // En-tête
    outKnob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    outKnob.setTextBoxStyle (juce::Slider::TextBoxRight, false, 86, 18);
    outKnob.setColour (juce::Slider::rotarySliderFillColourId, col::accent);
    outKnob.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (outKnob);
    outAtt = std::make_unique<SliderAttachment> (proc.apvts, "out", outKnob);
    addAndMakeVisible (midiBtn);
    midiBtn.onClick = [this] { overlay.setVisible (true); overlay.toFront (false); };

    addAndMakeVisible (updateBtn);
    updateBtn.onClick = [this] { onUpdateClicked(); };
    updateBtn.setTooltip (u8s ("Vérifier s'il existe une nouvelle version de BeatRack et l'installer"));
    refreshUpdateButton();
    if (! Updater::autoCheckDone())   // vérification discrète, une fois par session
    {
        Updater::setAutoCheckDone();
        juce::Component::SafePointer<BeatRackEditor> safe (this);
        Updater::check ([safe] (const ReleaseInfo&) { if (safe != nullptr) safe->refreshUpdateButton(); });
    }

    addChildComponent (overlay);

    setResizable (true, true);
    setResizeLimits (960, 620, 1900, 1200);
    setSize (1120, 700);

    selectEffect (proc.uiSlot.load());
    startTimerHz (15);
}

BeatRackEditor::~BeatRackEditor()
{
    stopTimer();
    controls.clear();
    mixLaneAtt.reset();
    outAtt.reset();
    setLookAndFeel (nullptr);
}

//==============================================================================
void BeatRackEditor::selectEffect (int e)
{
    const auto vis = proc.visibleSlots();
    if (std::find (vis.begin(), vis.end(), e) == vis.end()) e = vis.empty() ? 0 : vis.front();
    effect = e;
    shownType = proc.getSlotType (effect);
    proc.uiSlot = effect;
    tabs.setSelected (effect);

    mixLaneAtt.reset();
    mixLaneAtt = std::make_unique<ButtonAttachment> (proc.apvts, slotPid (effect, "mixlane"), mixLaneToggle);

    laneMix.setButtonText (type() == Time ? "Volume" : "Mix");
    mixLaneToggle.setButtonText (type() == Time ? "Volume lane" : "Mix lane");
    curve.setTarget (effect, lane);
    buildControls();
    refreshPresetLabels();
    resized();
    repaint();
}

void BeatRackEditor::setLane (int l)
{
    lane = l;
    curve.setTarget (effect, lane);
    laneMain.setToggleState (lane == kLaneMain, juce::dontSendNotification);
    laneMix.setToggleState (lane == kLaneMix, juce::dontSendNotification);
}

void BeatRackEditor::addControl (const juce::String& paramId, const juce::String& label, ParamKind kind, const SpecDef* spec)
{
    Control c;
    c.label = std::make_unique<juce::Label> (juce::String(), label);
    c.label->setJustificationType (juce::Justification::centred);
    c.label->setText (upperText (label), juce::dontSendNotification);
    c.label->setFont (juce::Font (juce::FontOptions (10.5f, juce::Font::bold)).withExtraKerningFactor (0.08f));
    c.label->setColour (juce::Label::textColourId, col::textDim);
    c.label->setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (*c.label);
    auto* param = proc.apvts.getParameter (paramId);
    jassert (param != nullptr);

    if (kind == ParamKind::Float)
    {
        auto s = std::make_unique<juce::Slider> (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
        s->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 16);
        s->setColour (juce::Slider::rotarySliderFillColourId, col::accent);
        s->setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (*s);
        c.sa = std::make_unique<SliderAttachment> (proc.apvts, paramId, *s);
        if (spec != nullptr) s->setDoubleClickReturnValue (true, spec->toNorm (spec->def));
        c.comp = std::move (s);
    }
    else if (kind == ParamKind::Choice)
    {
        auto b = std::make_unique<juce::ComboBox>();
        addAndMakeVisible (*b);
        if (spec != nullptr)
        {
            // paramètre générique : index <-> valeur normalisée selon le type de l'effet
            b->addItemList (spec->choices, 1);
            auto* box = b.get();
            c.pa = std::make_unique<juce::ParameterAttachment> (*param, [box, spec] (float v) {
                box->setSelectedItemIndex (juce::roundToInt (spec->fromNorm (v)), juce::dontSendNotification);
            });
            auto* att = c.pa.get();
            box->onChange = [box, att, spec] { att->setValueAsCompleteGesture (spec->toNorm ((float) box->getSelectedItemIndex())); };
            c.pa->sendInitialUpdate();
        }
        else
        {
            if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (param)) b->addItemList (p->choices, 1);
            c.ca = std::make_unique<ComboAttachment> (proc.apvts, paramId, *b);
        }
        c.comp = std::move (b);
        c.wide = true;
    }
    else
    {
        auto t = std::make_unique<juce::ToggleButton> (label);
        addAndMakeVisible (*t);
        c.ba = std::make_unique<ButtonAttachment> (proc.apvts, paramId, *t);
        c.comp = std::move (t);
    }
    controls.push_back (std::move (c));
}

void BeatRackEditor::buildControls()
{
    controls.clear();
    const int t = type();
    addControl (slotPid (effect, "rate"), "Rate", ParamKind::Choice);
    addControl (slotPid (effect, "mode"), "Mode", ParamKind::Choice);
    addControl (slotPid (effect, "trigger"), "Trigger", ParamKind::Choice);
    addControl (slotPid (effect, "smooth"), "Smooth", ParamKind::Float);
    addControl (slotPid (effect, "mix"), t == Echo || t == Reverb ? "Wet" : "Mix", ParamKind::Float);
    const auto& defs = specDefs (t);
    for (int k = 0; k < (int) defs.size(); ++k)
        addControl (genericPid (effect, k), defs[(size_t) k].label, defs[(size_t) k].kind, &defs[(size_t) k]);

    if (overlay.isVisible()) overlay.toFront (false);
    if (auto* tt = dynamic_cast<juce::SettableTooltipClient*> (controls[1].comp.get())) tt->setTooltip (u8s ("Sync : calé sur le morceau.  Trig : redémarre à chaque note MIDI et boucle.  Env : une seule fois par note."));
    if (auto* tt = dynamic_cast<juce::SettableTooltipClient*> (controls[2].comp.get())) tt->setTooltip (u8s ("Always : toujours actif.  MIDI : actif seulement pendant les notes MIDI de cet onglet."));
}

void BeatRackEditor::showShapesMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader (juce::String (effectInfo (type()).name) + " presets");
    const auto& fxp = effectPresets (type());
    for (int i = 0; i < (int) fxp.size(); ++i)
        m.addItem (1 + i, fxp[(size_t) i].name + (fxp[(size_t) i].mix ? "  (+ mix)" : ""));
    m.addSeparator();
    m.addSectionHeader ("Formes");
    const auto& gen = genericPresets();
    for (int i = 0; i < (int) gen.size(); ++i)
        m.addItem (1000 + i, gen[(size_t) i].name);

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&shapesBtn), [this] (int id) {
        if (id <= 0) return;
        const ShapePreset& p = id >= 1000 ? genericPresets()[(size_t) (id - 1000)] : effectPresets (type())[(size_t) (id - 1)];
        if (lane == kLaneMain)
        {
            curve.apply (p.main);
            if (p.mix)
            {
                proc.curves.set (effect, kLaneMix, proc.getCurrentPattern (effect), *p.mix);
                proc.setSlotValue (effect, "mixlane", 1.0f);
            }
        }
        else
        {
            curve.apply (p.mix ? *p.mix : p.main);
        }
    });
}

Curve BeatRackEditor::neutralCurve() const
{
    if (lane == kLaneMix) return Curve::flat (1.0f);
    switch (type())
    {
        case Pan: case Width: case Pitch: return Curve::flat (0.5f);
        case Stutter: case Scratch: case Reverse: case Crush: case Echo: case Reverb: case Trans: case Time: return Curve::flat (0.0f);
        default: return Curve::flat (1.0f);
    }
}

void BeatRackEditor::timerCallback()
{
    const int cur = proc.getCurrentPattern (effect);
    for (int i = 0; i < kNumPatterns; ++i)
        patternBtns[(size_t) i].setToggleState (i == cur, juce::dontSendNotification);
    for (int i = 0; i < 5; ++i)
        toolBtns[(size_t) i].setToggleState ((int) curve.getTool() == i, juce::dontSendNotification);
    laneMain.setToggleState (lane == kLaneMain, juce::dontSendNotification);
    laneMix.setToggleState (lane == kLaneMix, juce::dontSendNotification);
    pasteBtn.setEnabled (clipboard.has_value());
    if (proc.isLookaheadActive() != shownLatency) { shownLatency = proc.isLookaheadActive(); repaint(); }
    {
        const auto vis = proc.visibleSlots();
        if (std::find (vis.begin(), vis.end(), effect) == vis.end() || proc.getSlotType (effect) != shownType)
            selectEffect (effect);   // slot retiré ou type remplacé (preset, menu, hôte)
    }
    if (proc.presetNames.version.load() != lastPresetVersion || effect != lastPresetEffect) refreshPresetLabels();
}

//==============================================================================
void BeatRackEditor::refreshPresetLabels()
{
    lastPresetVersion = proc.presetNames.version.load();
    lastPresetEffect = effect;
    const auto g = presets.currentGlobal();
    gName.setButtonText ((g.isEmpty() ? u8s ("(sans preset)") : g) + juce::String::fromUTF8 (" \xe2\x96\xbe"));
    const auto f = presets.currentEffect (effect);
    fxPresetBtn.setButtonText (juce::String (effectInfo (type()).name) + " : " + (f.isEmpty() ? u8s ("(sans preset)") : f)
                               + juce::String::fromUTF8 (" \xe2\x96\xbe"));
    curve.setTarget (effect, lane);
    repaint();
}

void BeatRackEditor::refreshUpdateButton()
{
    const auto* r = Updater::lastResult();
    const bool avail = r != nullptr && r->isNewer;
    updateBtn.setButtonText (updateBusy ? u8s ("Patiente...") : avail ? u8s ("Mise à jour ") + r->version : u8s ("Mise à jour"));
    updateBtn.setColour (juce::TextButton::buttonColourId, avail ? col::selected : col::panel2);
    updateBtn.setColour (juce::TextButton::textColourOffId, avail ? col::accent : col::text);
    updateBtn.setEnabled (! updateBusy);
}

void BeatRackEditor::onUpdateClicked()
{
    updateBusy = true;
    refreshUpdateButton();
    juce::Component::SafePointer<BeatRackEditor> safe (this);
    Updater::check ([safe] (const ReleaseInfo& r) {
        if (safe == nullptr) return;
        safe->updateBusy = false;
        safe->refreshUpdateButton();
        if (! r.ok)
            juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle (u8s ("Mise à jour"))
                                              .withMessage (u8s ("Impossible de vérifier les mises à jour (") + r.error + ").")
                                              .withButton ("OK").withAssociatedComponent (safe), nullptr);
        else if (! r.isNewer)
            juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle (u8s ("Mise à jour"))
                                              .withMessage (u8s ("BeatRack ") + currentVersion() + u8s (" est à jour."))
                                              .withButton ("OK").withAssociatedComponent (safe), nullptr);
        else
            safe->offerUpdate (r);
    });
}

void BeatRackEditor::offerUpdate (const ReleaseInfo& r)
{
    auto notes = r.notes.trim();
    if (notes.length() > 700) notes = notes.substring (0, 700) + "...";
    const auto msg = u8s ("Version ") + r.version + u8s (" disponible (installée : ") + currentVersion() + ").\n\n"
                     + (notes.isNotEmpty() ? notes + "\n\n" : juce::String())
                     + u8s ("L'installation remplace le plugin ; il faudra ensuite fermer et rouvrir Ableton.");
    juce::Component::SafePointer<BeatRackEditor> safe (this);
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::InfoIcon)
                                      .withTitle (u8s ("Mise à jour disponible"))
                                      .withMessage (msg)
                                      .withButton ("Installer")
                                      .withButton ("Voir la page")
                                      .withButton ("Plus tard")
                                      .withAssociatedComponent (this),
                                  [safe, r] (int choice) {
                                      if (safe == nullptr) return;
                                      if (choice == 2) { juce::URL (r.pageUrl).launchInDefaultBrowser(); return; }
                                      if (choice != 1) return;
                                      safe->updateBusy = true;
                                      safe->refreshUpdateButton();
                                      Updater::install (r, [safe] (bool ok, const juce::String& message) {
                                          if (safe == nullptr) return;
                                          safe->updateBusy = false;
                                          safe->refreshUpdateButton();
                                          juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                                                            .withIconType (ok ? juce::MessageBoxIconType::InfoIcon : juce::MessageBoxIconType::WarningIcon)
                                                                            .withTitle (ok ? u8s ("Mise à jour installée") : u8s ("Mise à jour"))
                                                                            .withMessage (message)
                                                                            .withButton ("OK")
                                                                            .withAssociatedComponent (safe), nullptr);
                                      });
                                  });
}

void BeatRackEditor::askName (const juce::String& title, const juce::String& initial, std::function<void (juce::String)> done)
{
    auto* w = new juce::AlertWindow (title, u8s ("Nom du preset :"), juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", initial);
    w->addButton ("Enregistrer", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Annuler", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([w, done] (int r) {
        std::unique_ptr<juce::AlertWindow> owner (w);
        const auto name = PresetManager::legalName (w->getTextEditorContents ("name"));
        if (r == 1 && name.isNotEmpty()) done (name);
    }), false);
}

void BeatRackEditor::confirm (const juce::String& title, const juce::String& message, const juce::String& okText, std::function<void()> onOk)
{
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                      .withTitle (title)
                                      .withMessage (message)
                                      .withButton (okText)
                                      .withButton ("Annuler")
                                      .withAssociatedComponent (this),
                                  [onOk] (int r) { if (r == 1) onOk(); });
}

void BeatRackEditor::saveGlobalAs()
{
    auto current = presets.currentGlobal();
    for (auto& n : PresetManager::factoryGlobalNames()) if (n == current) current.clear();
    askName ("Enregistrer le preset du plugin", current, [this] (juce::String name) {
        auto doSave = [this, name] {
            if (! presets.saveGlobal (name))
                juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("Erreur").withMessage (u8s ("Impossible d'écrire le preset.")).withButton ("OK"), nullptr);
            refreshPresetLabels();
        };
        if (PresetManager::globalDir().getChildFile (name + ".brpreset").existsAsFile())
            confirm ("Remplacer ?", u8s ("Le preset « ") + name + u8s (" » existe déjà."), "Remplacer", doSave);
        else
            doSave();
    });
}

void BeatRackEditor::saveEffectAs()
{
    const int e = effect;
    auto current = presets.currentEffect (e);
    if (current == u8s ("Défaut")) current.clear();
    askName (u8s ("Enregistrer le preset ") + effectInfo (type()).name, current, [this, e] (juce::String name) {
        auto doSave = [this, e, name] {
            if (! presets.saveEffect (e, name))
                juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("Erreur").withMessage (u8s ("Impossible d'écrire le preset.")).withButton ("OK"), nullptr);
            refreshPresetLabels();
        };
        if (PresetManager::effectDir (proc.getSlotType (e)).getChildFile (name + ".brfx").existsAsFile())
            confirm ("Remplacer ?", u8s ("Le preset « ") + name + u8s (" » existe déjà."), "Remplacer", doSave);
        else
            doSave();
    });
}

void BeatRackEditor::showGlobalMenu()
{
    const auto list = presets.globalList();
    const auto current = presets.currentGlobal();
    juce::PopupMenu m;
    m.addSectionHeader ("Presets d'usine");
    bool userHeader = false;
    int currentUser = -1;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& en = list[(size_t) i];
        if (! en.factory && ! userHeader) { m.addSeparator(); m.addSectionHeader ("Mes presets"); userHeader = true; }
        m.addItem (1 + i, en.name, true, en.name == current);
        if (! en.factory && en.name == current) currentUser = i;
    }
    if (! userHeader) { m.addSeparator(); m.addItem (-1, u8s ("Mes presets : aucun pour l'instant"), false); }
    m.addSeparator();
    m.addItem (9001, u8s ("Enregistrer sous..."));
    if (currentUser >= 0) m.addItem (9002, u8s ("Supprimer « ") + current + u8s (" »"));
    m.addItem (9003, "Ouvrir le dossier des presets");

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&gName), [this, list, currentUser] (int id) {
        if (id >= 1 && id <= (int) list.size()) { presets.loadGlobal (list[(size_t) id - 1]); refreshPresetLabels(); }
        else if (id == 9001) saveGlobalAs();
        else if (id == 9002 && currentUser >= 0)
        {
            const auto en = list[(size_t) currentUser];
            confirm ("Supprimer ?", u8s ("Mettre « ") + en.name + u8s (" » à la corbeille ?"), "Supprimer", [this, en] {
                PresetManager::deleteEntry (en);
                proc.presetNames.global.clear();
                refreshPresetLabels();
            });
        }
        else if (id == 9003) { PresetManager::globalDir().createDirectory(); PresetManager::globalDir().revealToUser(); }
    });
}

void BeatRackEditor::showEffectMenu()
{
    const int e = effect;
    const auto list = presets.effectList (e);
    const auto current = presets.currentEffect (e);
    juce::PopupMenu m;
    m.addSectionHeader (juce::String (effectInfo (type()).name) + u8s (" : usine"));
    bool userHeader = false;
    int currentUser = -1;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& en = list[(size_t) i];
        if (! en.factory && ! userHeader) { m.addSeparator(); m.addSectionHeader ("Mes presets " + juce::String (effectInfo (type()).name)); userHeader = true; }
        m.addItem (1 + i, en.name, true, en.name == current);
        if (! en.factory && en.name == current) currentUser = i;
    }
    if (! userHeader) { m.addSeparator(); m.addItem (-1, u8s ("Mes presets : aucun pour l'instant"), false); }
    m.addSeparator();
    m.addItem (9001, u8s ("Enregistrer sous..."));
    if (currentUser >= 0) m.addItem (9002, u8s ("Supprimer « ") + current + u8s (" »"));
    m.addItem (9003, "Ouvrir le dossier des presets");

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&fxPresetBtn), [this, e, list, currentUser] (int id) {
        if (id >= 1 && id <= (int) list.size()) { presets.loadEffect (e, list[(size_t) id - 1]); refreshPresetLabels(); }
        else if (id == 9001) saveEffectAs();
        else if (id == 9002 && currentUser >= 0)
        {
            const auto en = list[(size_t) currentUser];
            confirm ("Supprimer ?", u8s ("Mettre « ") + en.name + u8s (" » à la corbeille ?"), "Supprimer", [this, e, en] {
                PresetManager::deleteEntry (en);
                proc.presetNames.fx[(size_t) e].clear();
                refreshPresetLabels();
            });
        }
        else if (id == 9003)
        {
            const auto dir = PresetManager::effectDir (proc.getSlotType (e));
            dir.createDirectory();
            dir.revealToUser();
        }
    });
}

//==============================================================================
void BeatRackEditor::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);

    // Barre du haut
    g.setColour (col::header);
    g.fillRect (headerArea);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.drawHorizontalLine (headerArea.getBottom(), 0.0f, (float) getWidth());
    auto h = headerArea.reduced (14, 0);
    auto titleArea = h.removeFromLeft (150);
    g.setColour (col::text);
    g.setFont (juce::Font (juce::FontOptions (20.0f, juce::Font::bold)).withExtraKerningFactor (0.12f));
    g.drawText ("BEATRACK", titleArea.withTrimmedBottom (12), juce::Justification::centredLeft);
    g.setColour (col::textDim);
    g.setFont (juce::FontOptions (10.0f));
    g.drawText ("v" + currentVersion(), titleArea.withTrimmedTop (33), juce::Justification::topLeft);

    if (proc.isLookaheadActive())
    {
        g.setColour (col::accent2);
        g.setFont (juce::Font (juce::FontOptions (10.5f)).withExtraKerningFactor (0.05f));
        g.drawText ("LATENCE " + juce::String (kLookaheadSeconds, 1) + " S",
                    juce::Rectangle<int> (gSave.getRight() + 10, headerArea.getY(), outKnob.getX() - gSave.getRight() - 20, headerArea.getHeight()),
                    juce::Justification::centredRight);
    }

    // Panneaux
    g.setColour (col::panel);
    g.fillRoundedRectangle (toolbarArea.toFloat(), 6.0f);
    g.fillRoundedRectangle (controlsArea.toFloat(), 6.0f);

    // En-tête de la section de réglages : nom de l'effet + description
    {
        juce::Path strip;
        const auto sa = descArea.toFloat();
        strip.addRoundedRectangle (sa.getX(), sa.getY(), sa.getWidth(), sa.getHeight(), 6.0f, 6.0f, true, true, false, false);
        g.setColour (col::header);
        g.fillPath (strip);
        auto d = descArea.reduced (14, 0);
        const auto fxCol = juce::Colour (effectInfo (type()).colour);
        g.setColour (fxCol);
        g.fillEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ (float) d.getX() + 4.5f, (float) d.getCentreY() }));
        d.removeFromLeft (16);
        g.setFont (juce::Font (juce::FontOptions (12.5f, juce::Font::bold)).withExtraKerningFactor (0.1f));
        const auto name = upperText (proc.slotName (effect));
        const int nameW = juce::GlyphArrangement::getStringWidthInt (g.getCurrentFont(), name) + 16;
        g.drawText (name, d.removeFromLeft (nameW), juce::Justification::centredLeft);
        g.setColour (col::textDim);
        g.setFont (juce::Font (juce::FontOptions (10.5f)).withExtraKerningFactor (0.05f));
        g.drawText ("AUTOMATION : SLOT " + juce::String (effect + 1), d.removeFromRight (150), juce::Justification::centredRight);
        g.setFont (juce::FontOptions (12.0f));
        g.drawFittedText (u8s (description (type())), d, juce::Justification::centredLeft, 1);
    }

    // Pastilles de nom sous chaque réglage
    for (auto& c : controls)
        drawPill (g, c.label->getBounds().toFloat().reduced (2.0f, 0.0f));
}

void BeatRackEditor::resized()
{
    auto full = getLocalBounds();
    headerArea = full.removeFromTop (54);
    {
        auto h = headerArea.reduced (14, 0);
        midiBtn.setBounds (h.removeFromRight (92).withSizeKeepingCentre (92, 28));
        h.removeFromRight (6);
        updateBtn.setBounds (h.removeFromRight (124).withSizeKeepingCentre (124, 28));
        h.removeFromRight (12);
        outKnob.setBounds (h.removeFromRight (140).withSizeKeepingCentre (140, 44));
        h.removeFromLeft (150);
        gPrev.setBounds (h.removeFromLeft (28).withSizeKeepingCentre (28, 28));
        h.removeFromLeft (4);
        gName.setBounds (h.removeFromLeft (270).withSizeKeepingCentre (270, 28));
        h.removeFromLeft (4);
        gNext.setBounds (h.removeFromLeft (28).withSizeKeepingCentre (28, 28));
        h.removeFromLeft (6);
        gSave.setBounds (h.removeFromLeft (56).withSizeKeepingCentre (56, 28));
    }
    auto r = full.reduced (12, 8);
    tabs.setBounds (r.removeFromTop (40));
    r.removeFromTop (6);

    toolbarArea = r.removeFromTop (76);
    auto tb = toolbarArea.reduced (8, 8);
    auto row1 = tb.removeFromTop (27);
    tb.removeFromTop (6);
    auto row2 = tb.removeFromTop (27);

    laneMain.setBounds (row1.removeFromLeft (66));
    row1.removeFromLeft (3);
    laneMix.setBounds (row1.removeFromLeft (58));
    row1.removeFromLeft (3);
    mixLaneToggle.setBounds (row1.removeFromLeft (92));
    row1.removeFromLeft (16);
    for (auto& b : patternBtns) { b.setBounds (row1.removeFromLeft (30)); row1.removeFromLeft (3); }
    row1.removeFromLeft (10);
    copyBtn.setBounds (row1.removeFromLeft (56));
    row1.removeFromLeft (3);
    pasteBtn.setBounds (row1.removeFromLeft (56));
    row1.removeFromLeft (14);
    clearBtn.setBounds (row1.removeFromRight (60));
    row1.removeFromRight (3);
    undoBtn.setBounds (row1.removeFromRight (60));
    row1.removeFromRight (14);
    fxSaveBtn.setBounds (row1.removeFromRight (54));
    row1.removeFromRight (3);
    fxPresetBtn.setBounds (row1);

    for (auto& b : toolBtns) { b.setBounds (row2.removeFromLeft (72)); row2.removeFromLeft (3); }
    row2.removeFromLeft (12);
    gridMinus.setBounds (row2.removeFromLeft (24));
    gridLabel.setBounds (row2.removeFromLeft (44));
    gridPlus.setBounds (row2.removeFromLeft (24));
    row2.removeFromLeft (6);
    gridYMinus.setBounds (row2.removeFromLeft (24));
    gridYLabel.setBounds (row2.removeFromLeft (44));
    gridYPlus.setBounds (row2.removeFromLeft (24));
    row2.removeFromLeft (10);
    snapBtn.setBounds (row2.removeFromLeft (60));
    row2.removeFromLeft (3);
    scopeBtn.setBounds (row2.removeFromLeft (64));
    shapesBtn.setBounds (row2.removeFromRight (86));
    row2.removeFromRight (12);
    shiftR.setBounds (row2.removeFromRight (28));
    row2.removeFromRight (3);
    shiftL.setBounds (row2.removeFromRight (28));
    row2.removeFromRight (3);
    flipVBtn.setBounds (row2.removeFromRight (80));
    row2.removeFromRight (3);
    flipHBtn.setBounds (row2.removeFromRight (90));
    r.removeFromTop (8);

    controlsArea = r.removeFromBottom (158);
    descArea = controlsArea.withHeight (28);
    r.removeFromBottom (8);
    curve.setBounds (r);

    auto c = controlsArea.withTrimmedTop (28).reduced (12, 10);
    for (auto& ctl : controls)
    {
        const bool toggle = dynamic_cast<juce::ToggleButton*> (ctl.comp.get()) != nullptr;
        const int w = ctl.wide ? 100 : toggle ? 92 : 80;
        auto cell = c.removeFromLeft (w);
        c.removeFromLeft (10);
        ctl.label->setBounds (cell.removeFromBottom (18));
        cell.removeFromBottom (4);
        const int knobCentreY = cell.getY() + (cell.getHeight() - 18) / 2;
        if (ctl.wide || toggle)
            ctl.comp->setBounds (juce::Rectangle<int> (cell.getX() + 2, knobCentreY - 13, w - 4, 26));
        else
            ctl.comp->setBounds (cell);
    }

    overlay.setBounds (getLocalBounds());
}
} // namespace br
