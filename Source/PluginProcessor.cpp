#include "PluginProcessor.h"
#include "UI/PluginEditor.h"

namespace br
{
BeatRackProcessor::BeatRackProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "BEATRACK", createLayout())
{
    for (int e = 0; e < NumEffects; ++e)
    {
        auto& r = rt[(size_t) e];
        r.on = apvts.getRawParameterValue (pid (e, "on"));
        r.mix = apvts.getRawParameterValue (pid (e, "mix"));
        r.rate = apvts.getRawParameterValue (pid (e, "rate"));
        r.mode = apvts.getRawParameterValue (pid (e, "mode"));
        r.trigger = apvts.getRawParameterValue (pid (e, "trigger"));
        r.patternP = apvts.getRawParameterValue (pid (e, "pattern"));
        r.smooth = apvts.getRawParameterValue (pid (e, "smooth"));
        r.mixlane = apvts.getRawParameterValue (pid (e, "mixlane"));
        fx[(size_t) e] = createEffect (e, apvts);
    }
    outGain = apvts.getRawParameterValue ("out");

    std::array<int, NumEffects> o;
    for (int i = 0; i < NumEffects; ++i) o[(size_t) i] = i;
    setOrder (o);
    startTimerHz (10);
}

void BeatRackProcessor::updateLatencyState()
{
    const bool want = apvts.getRawParameterValue (pid (Reverse, "on"))->load() > 0.5f
                   && (int) apvts.getRawParameterValue (pid (Reverse, "revmode"))->load() == RevInPlace;
    if (want != lookaheadOn.load())
    {
        setLatencySamples (want ? laSamples : 0);
        lookaheadOn.store (want);
    }
}

//==============================================================================
juce::uint64 BeatRackProcessor::encodeOrder (const std::array<int, NumEffects>& o)
{
    juce::uint64 b = 0;
    for (int i = 0; i < NumEffects; ++i) b |= ((juce::uint64) (o[(size_t) i] & 0xf)) << (4 * i);
    return b;
}

std::array<int, NumEffects> BeatRackProcessor::getOrder() const
{
    std::array<int, NumEffects> o;
    const auto b = orderBits.load();
    for (int i = 0; i < NumEffects; ++i) o[(size_t) i] = (int) ((b >> (4 * i)) & 0xf);
    return o;
}

void BeatRackProcessor::setOrder (const std::array<int, NumEffects>& o)
{
    // valide que c'est bien une permutation
    std::array<bool, NumEffects> seen {};
    for (auto v : o)
    {
        if (v < 0 || v >= NumEffects || seen[(size_t) v]) return;
        seen[(size_t) v] = true;
    }
    orderBits.store (encodeOrder (o));
}

void BeatRackProcessor::moveEffect (int fromPos, int toPos)
{
    auto o = getOrder();
    fromPos = juce::jlimit (0, NumEffects - 1, fromPos);
    toPos = juce::jlimit (0, NumEffects - 1, toPos);
    if (fromPos == toPos) return;
    const int v = o[(size_t) fromPos];
    std::vector<int> list (o.begin(), o.end());
    list.erase (list.begin() + fromPos);
    list.insert (list.begin() + toPos, v);
    std::copy (list.begin(), list.end(), o.begin());
    setOrder (o);
}

void BeatRackProcessor::selectPattern (int e, int p)
{
    p = juce::jlimit (0, kNumPatterns - 1, p);
    rt[(size_t) e].patternRequest.store (p);
    rt[(size_t) e].patternUi.store (p);
    if (auto* param = apvts.getParameter (pid (e, "pattern")))
        param->setValueNotifyingHost (param->convertTo0to1 ((float) (p + 1)));
}

//==============================================================================
bool BeatRackProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void BeatRackProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    for (auto& f : fx) { f->prepare (sr); f->reset(); }
    presenceStep = (float) (1.0 / (sr * 0.004));
    laSamples = (int) std::round (sr * kLookaheadSeconds);
    pre.prepare (kLookaheadSeconds + 0.5, sr);
    lastLookahead = ! lookaheadOn.load();   // force la remise à zéro au prochain bloc
    if (lookaheadOn.load()) setLatencySamples (laSamples);
    updateLatencyState();
    for (auto& r : rt)
    {
        r.held = 0;
        r.presence = 0.0f;
        r.mainSm = 0.0f;
        r.mixSm = 1.0f;
    }
}

void BeatRackProcessor::allNotesOff()
{
    for (auto& r : rt) r.held = 0;
}

void BeatRackProcessor::applyNote (int e, int pattern, bool on)
{
    auto& r = rt[(size_t) e];
    if (on)
    {
        ++r.held;
        r.retrigPending = true;
        if (pattern >= 0) r.pattern = pattern;
        if ((int) r.mode->load() != ModeSync) r.phase = 0.0;
    }
    else
        r.held = juce::jmax (0, r.held - 1);
}

long long BeatRackProcessor::nextEventTime (long long ts) const
{
    // tous les événements jusqu'à ts + laSamples sont déjà connus
    for (int i = 0; i < revCount; ++i)
    {
        const auto& ev = revEvents[(size_t) ((revHead + i) % (int) revEvents.size())];
        if (ev.t > ts) return juce::jmin (ev.t, ts + laSamples);
    }
    return ts + laSamples;
}

void BeatRackProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numCh = juce::jmin (2, buffer.getNumChannels());
    for (int c = getTotalNumInputChannels(); c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
    if (numCh == 0 || n == 0) return;

    // --- Transport -----------------------------------------------------------
    // Lecture arrêtée dans l'hôte : les courbes ne défilent pas (sauf note MIDI tenue en Trig / Env).
    double bpm = 120.0, ppq = internalPpq;
    bool playing = true;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = juce::jlimit (20.0, 400.0, *b);
            playing = pos->getIsPlaying();
            if (auto p = pos->getPpqPosition()) ppq = *p;
        }
    const double spb = sr * 60.0 / bpm;
    const double ppqPerSample = 1.0 / spb;
    const double ppqStep = playing ? ppqPerSample : 0.0;
    internalPpq = ppq + n * ppqStep;

    // --- Anticipation (Reverse sur place) ----------------------------------------
    const bool la = lookaheadOn.load();
    if (la != lastLookahead)
    {
        lastLookahead = la;
        pre.clear();
        revCount = revHead = delCount = delHead = 0;
        aheadGate = inRegion = false;
        revPresence = 0.0f;
        allNotesOff();
    }
    const double laBeats = la ? laSamples / spb : 0.0;
    const bool revInPlace = (int) apvts.getRawParameterValue (pid (Reverse, "revmode"))->load() == RevInPlace;
    const float revMix = rt[(size_t) Reverse].mix->load();
    const int revFade = juce::jmax (16, (int) (sr * 0.004));

    // --- Paramètres par bloc -----------------------------------------------------
    const auto order = getOrder();
    struct BlockInfo { double inc, lenBeats; int mode; bool always, mixLane; float smoothCoef, mix; bool on; };
    std::array<BlockInfo, NumEffects> bi;
    const auto& divs = divisions();
    for (int e = 0; e < NumEffects; ++e)
    {
        auto& r = rt[(size_t) e];
        auto& b = bi[(size_t) e];
        b.lenBeats = divs[(size_t) juce::jlimit (0, (int) divs.size() - 1, (int) r.rate->load())].beats;
        b.inc = ppqPerSample / b.lenBeats;
        b.mode = (int) r.mode->load();
        b.always = (int) r.trigger->load() == TrigAlways;
        b.mixLane = r.mixlane->load() > 0.5f;
        b.mix = r.mix->load();
        b.on = r.on->load() > 0.5f;
        const float ms = r.smooth->load();
        b.smoothCoef = ms <= 0.01f ? 1.0f : (float) (1.0 - std::exp (-1.0 / (sr * ms * 0.001)));

        const int pp = (int) r.patternP->load() - 1;
        if (pp != r.lastPatternParam) { r.pattern = juce::jlimit (0, kNumPatterns - 1, pp); r.lastPatternParam = pp; }
        const int req = r.patternRequest.exchange (-1);
        if (req >= 0) r.pattern = req;

        fx[(size_t) e]->block (spb);
    }

    // Avance la phase d'un effet ; renvoie true si la courbe reboucle
    auto advancePhase = [&] (Runtime& st, const BlockInfo& b, double ppqNow) {
        if (b.mode == ModeSync)
        {
            const double ph = ppqNow / b.lenBeats;
            const double np = ph - std::floor (ph);
            const bool w = np < st.phase - 0.5;   // vrai rebouclage (pas un petit recul de l'hôte)
            st.phase = np;
            return w;
        }
        if (! playing && st.held == 0) return false;
        st.phase += b.inc;
        if (st.phase >= 1.0)
        {
            if (b.mode == ModeTrig) { st.phase -= std::floor (st.phase); return true; }
            st.phase = 1.0;
        }
        return false;
    };

    // --- Boucle échantillon ------------------------------------------------------
    float* L = buffer.getWritePointer (0);
    float* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
    auto midiIt = midi.cbegin();
    const auto midiEnd = midi.cend();
    std::array<bool, NumEffects> retrig {};

    const float outTarget = juce::Decibels::decibelsToGain (outGain->load());

    for (int i = 0; i < n; ++i)
    {
        retrig.fill (false);
        const long long rawIdx = pre.totalWritten();   // index de cet échantillon dans l'historique brut

        while (midiIt != midiEnd && (*midiIt).samplePosition <= i)
        {
            const auto msg = (*midiIt).getMessage();
            ++midiIt;
            if (msg.isAllNotesOff() || msg.isAllSoundOff()) { allNotesOff(); continue; }
            if (! (msg.isNoteOn() || msg.isNoteOff())) continue;
            int e, p;
            noteToEffect (msg.getNoteNumber(), e, p);
            // en mode anticipation, tout est retardé sauf le Reverse qui a besoin de voir l'avenir
            if (la && e != Reverse)
            {
                if (delCount < (int) delayed.size())
                    delayed[(size_t) ((delHead + delCount++) % (int) delayed.size())] = { rawIdx + laSamples, e, p, msg.isNoteOn() };
            }
            else
                applyNote (e, p, msg.isNoteOn());
        }
        while (delCount > 0 && delayed[(size_t) delHead].t <= rawIdx)
        {
            const auto& d = delayed[(size_t) delHead];
            applyNote (d.effect, d.pattern, d.on);
            delHead = (delHead + 1) % (int) delayed.size();
            --delCount;
        }
        for (int e = 0; e < NumEffects; ++e)
            if (rt[(size_t) e].retrigPending) { retrig[(size_t) e] = true; rt[(size_t) e].retrigPending = false; }

        float l = L[i];
        float r = R != nullptr ? R[i] : l;
        const double ppqRaw = ppq + i * ppqStep;
        const double ppqNow = ppqRaw - laBeats;

        if (la)
        {
            // 1) Reverse évalué "en avance" : on note les débuts / fins de passage à inverser
            auto& st = rt[(size_t) Reverse];
            const auto& b = bi[(size_t) Reverse];
            const bool wrapped = advancePhase (st, b, ppqRaw);
            const bool active = b.on && (b.always || st.held > 0);
            const bool gate = active && curves.lookup (Reverse, kLaneMain, st.pattern, st.phase) > 0.5f;
            const bool pushStart = gate && (! aheadGate || wrapped || retrig[(size_t) Reverse]);
            const bool pushEnd = ! gate && aheadGate;
            if ((pushStart || pushEnd) && revCount < (int) revEvents.size())
                revEvents[(size_t) ((revHead + revCount++) % (int) revEvents.size())] = { rawIdx, pushStart };
            aheadGate = gate;
            revPresence = b.on ? juce::jmin (1.0f, revPresence + presenceStep) : juce::jmax (0.0f, revPresence - presenceStep);

            // 2) le signal traité est l'entrée retardée de laSamples
            pre.push (l, r);
            const long long td = rawIdx - laSamples;
            float dl, dr;
            pre.read ((double) laSamples, dl, dr);

            while (revCount > 0 && revEvents[(size_t) revHead].t <= td)
            {
                const auto ev = revEvents[(size_t) revHead];
                revHead = (revHead + 1) % (int) revEvents.size();
                --revCount;
                inRegion = ev.start;
                if (ev.start) { regTs = ev.t; regTe = nextEventTime (regTs); }
            }
            if (inRegion && td >= regTe) { regTs = regTe; regTe = nextEventTime (regTs); }   // passage plus long que l'anticipation

            if (inRegion && td >= 0)
            {
                // le passage [regTs, regTe) est rejoué à l'envers, à sa place
                const long long k = td - regTs, len = juce::jmax (1LL, regTe - regTs);
                float rl, rr;
                pre.readAbs (regTe - 1 - k, rl, rr);
                const long long f = juce::jmin ((long long) revFade, len / 4);
                float w = 1.0f;
                if (f > 0) w = juce::jmin (1.0f, juce::jmin ((float) (k + 1) / (float) f, (float) (len - k) / (float) f));
                w *= revMix * revPresence;
                l = dl + (rl - dl) * w;
                r = dr + (rr - dr) * w;
            }
            else { l = dl; r = dr; }
        }

        for (int k = 0; k < NumEffects; ++k)
        {
            const int e = order[(size_t) k];
            if (e == Reverse && (la || revInPlace)) continue;   // géré ci-dessus (ou en attente de la latence)
            auto& st = rt[(size_t) e];
            const auto& b = bi[(size_t) e];

            const bool wrapped = advancePhase (st, b, ppqNow);
            const bool gateOn = b.always || st.held > 0;
            const bool active = b.on && gateOn;
            st.presence = active ? juce::jmin (1.0f, st.presence + presenceStep) : juce::jmax (0.0f, st.presence - presenceStep);

            if (! b.on && st.presence <= 0.0f)
            {
                fx[(size_t) e]->idle (l, r);
                continue;
            }

            const float mainRaw = curves.lookup (e, kLaneMain, st.pattern, st.phase);
            const float mixRaw = b.mixLane ? curves.lookup (e, kLaneMix, st.pattern, st.phase) : 1.0f;
            if (retrig[(size_t) e] && b.mode != ModeSync) { st.mainSm = mainRaw; }
            st.mainSm += (mainRaw - st.mainSm) * b.smoothCoef;
            st.mixSm += (mixRaw - st.mixSm) * b.smoothCoef;

            Mod m;
            m.main = st.mainSm;
            m.mainRaw = mainRaw;
            m.smoothCoef = b.smoothCoef;
            m.mixLane = st.mixSm;
            m.presence = st.presence;
            m.mix = b.mix;
            m.active = active;
            m.retrig = retrig[(size_t) e];
            m.wrapped = wrapped;
            m.ppq = ppqNow;
            m.cycleBeats = b.lenBeats;
            fx[(size_t) e]->process (l, r, m);
        }

        outSm += (outTarget - outSm) * 0.002f;
        l *= outSm;
        r *= outSm;
        if (! std::isfinite (l)) l = 0.0f;
        if (! std::isfinite (r)) r = 0.0f;
        L[i] = l;
        if (R != nullptr) R[i] = r;
    }

    // --- Infos UI --------------------------------------------------------------
    const double ppqEnd = internalPpq - laBeats;
    for (int e = 0; e < NumEffects; ++e)
    {
        auto& st = rt[(size_t) e];
        const auto& b = bi[(size_t) e];
        double phase = st.phase;
        if (e == Reverse && la && b.mode == ModeSync)   // affiché à la position qu'on entend
        {
            const double ph = ppqEnd / b.lenBeats;
            phase = ph - std::floor (ph);
        }
        const bool on = (e == Reverse && (la || revInPlace)) ? b.on : st.presence > 0.0f;
        meters[(size_t) e].phase.store ((float) phase);
        meters[(size_t) e].main.store (e == Reverse && la ? curves.lookup (Reverse, kLaneMain, st.pattern, phase) : st.mainSm);
        meters[(size_t) e].mix.store (st.mixSm);
        meters[(size_t) e].active.store (on && (playing || st.held > 0));
        st.patternUi.store (st.pattern);
    }
}

//==============================================================================
juce::ValueTree BeatRackProcessor::createStateTree()
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("CURVES"), nullptr);
    state.appendChild (curves.toValueTree(), nullptr);
    juce::StringArray o;
    for (auto v : getOrder()) o.add (effectInfo (v).key);
    state.setProperty ("order", o.joinIntoString (","), nullptr);
    state.setProperty ("uiEffect", uiEffect.load(), nullptr);
    state.setProperty ("globalPreset", presetNames.global, nullptr);
    for (int e = 0; e < NumEffects; ++e)
        state.setProperty (juce::String ("fxPreset_") + effectInfo (e).key, presetNames.fx[(size_t) e], nullptr);
    return state;
}

void BeatRackProcessor::applyStateTree (const juce::ValueTree& source, bool restoreUi)
{
    if (! source.hasType (apvts.state.getType())) return;
    auto state = source.createCopy();

    curves.fromValueTree (state.getChildWithName ("CURVES"));

    // Ordre : effets connus dans l'ordre sauvé, puis ceux qui manquent (anciennes versions)
    auto keys = juce::StringArray::fromTokens (state.getProperty ("order").toString(), ",", "");
    std::vector<int> list;
    for (auto& k : keys)
        for (int e = 0; e < NumEffects; ++e)
            if (k == effectInfo (e).key && std::find (list.begin(), list.end(), e) == list.end()) list.push_back (e);
    for (int e = 0; e < NumEffects; ++e)
        if (std::find (list.begin(), list.end(), e) == list.end()) list.push_back (e);
    std::array<int, NumEffects> o {};
    std::copy (list.begin(), list.end(), o.begin());
    setOrder (o);

    if (restoreUi) uiEffect = juce::jlimit (0, NumEffects - 1, (int) state.getProperty ("uiEffect", 0));
    presetNames.global = state.getProperty ("globalPreset", "").toString();
    for (int e = 0; e < NumEffects; ++e)
        presetNames.fx[(size_t) e] = state.getProperty (juce::String ("fxPreset_") + effectInfo (e).key, "").toString();

    state.removeChild (state.getChildWithName ("CURVES"), nullptr);
    // Les paramètres absents du preset reprennent leur valeur par défaut
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            bool found = false;
            for (auto c : state)
                if (c.hasType ("PARAM") && c.getProperty ("id").toString() == rp->paramID) { found = true; break; }
            if (! found)
                state.appendChild (juce::ValueTree ("PARAM", { { "id", rp->paramID },
                                                               { "value", rp->convertFrom0to1 (rp->getDefaultValue()) } }), nullptr);
        }
    apvts.replaceState (state);
    syncPatternsFromParams();
}

void BeatRackProcessor::syncPatternsFromParams()
{
    for (int e = 0; e < NumEffects; ++e)
    {
        const int p = juce::jlimit (0, kNumPatterns - 1, (int) rt[(size_t) e].patternP->load() - 1);
        rt[(size_t) e].patternRequest.store (p);
        rt[(size_t) e].patternUi.store (p);
    }
    ++presetNames.version;
}

//==============================================================================
juce::ValueTree BeatRackProcessor::createEffectTree (int e)
{
    juce::ValueTree t ("BRFX");
    t.setProperty ("version", 1, nullptr);
    t.setProperty ("fx", effectInfo (e).key, nullptr);
    const juce::String prefix = juce::String (effectInfo (e).key) + "_";
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (rp->paramID.startsWith (prefix) && rp->paramID != prefix + "on")
                t.appendChild (juce::ValueTree ("PARAM", { { "id", rp->paramID.substring (prefix.length()) },
                                                           { "value", rp->convertFrom0to1 (rp->getValue()) } }), nullptr);
    for (int l = 0; l < kNumLanes; ++l)
        for (int p = 0; p < kNumPatterns; ++p)
            t.appendChild (juce::ValueTree ("C", { { "lane", l }, { "pattern", p }, { "pts", curves.get (e, l, p).toString() } }), nullptr);
    return t;
}

bool BeatRackProcessor::applyEffectTree (int e, const juce::ValueTree& t)
{
    if (! t.hasType ("BRFX") || t.getProperty ("fx").toString() != effectInfo (e).key) return false;
    const juce::String prefix = juce::String (effectInfo (e).key) + "_";
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (rp->paramID.startsWith (prefix) && rp->paramID != prefix + "on")
            {
                float v = rp->convertFrom0to1 (rp->getDefaultValue());
                for (auto c : t)
                    if (c.hasType ("PARAM") && prefix + c.getProperty ("id").toString() == rp->paramID)
                        v = (float) c.getProperty ("value");
                rp->beginChangeGesture();
                rp->setValueNotifyingHost (rp->convertTo0to1 (v));
                rp->endChangeGesture();
            }
    for (auto c : t)
        if (c.hasType ("C"))
        {
            const int l = c.getProperty ("lane"), p = c.getProperty ("pattern");
            if (l >= 0 && l < kNumLanes && p >= 0 && p < kNumPatterns)
                curves.set (e, l, p, Curve::fromString (c.getProperty ("pts").toString()));
        }
    syncPatternsFromParams();
    return true;
}

void BeatRackProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = createStateTree().createXml()) copyXmlToBinary (*xml, dest);
}

void BeatRackProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    applyStateTree (juce::ValueTree::fromXml (*xml), true);
}

juce::AudioProcessorEditor* BeatRackProcessor::createEditor() { return new BeatRackEditor (*this); }
} // namespace br

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new br::BeatRackProcessor(); }
