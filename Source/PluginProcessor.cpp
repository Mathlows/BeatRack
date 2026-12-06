#include "PluginProcessor.h"
#include "UI/PluginEditor.h"

namespace br
{
BeatRackProcessor::BeatRackProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "BEATRACK", createLayout (slotTypes))
{
    for (auto& t : slotTypes) t.store (kNoEffect);
    for (int e = 0; e < kNumSlots; ++e)
    {
        auto& r = rt[(size_t) e];
        r.on = apvts.getRawParameterValue (slotPid (e, "on"));
        r.mix = apvts.getRawParameterValue (slotPid (e, "mix"));
        r.rate = apvts.getRawParameterValue (slotPid (e, "rate"));
        r.mode = apvts.getRawParameterValue (slotPid (e, "mode"));
        r.trigger = apvts.getRawParameterValue (slotPid (e, "trigger"));
        r.patternP = apvts.getRawParameterValue (slotPid (e, "pattern"));
        r.smooth = apvts.getRawParameterValue (slotPid (e, "smooth"));
        r.mixlane = apvts.getRawParameterValue (slotPid (e, "mixlane"));
        for (int k = 0; k < kNumGeneric; ++k) r.gen[(size_t) k] = apvts.getRawParameterValue (genericPid (e, k));
    }
    outGain = apvts.getRawParameterValue ("out");

    std::array<int, kNumSlots> o;
    for (int i = 0; i < kNumSlots; ++i) o[(size_t) i] = i;
    setOrder (o);
    // Au départ : seulement un Volume (éteint, le plugin est transparent)
    setSlotType (0, Volume);
    startTimerHz (10);
}

bool BeatRackProcessor::isInPlaceReverse (int s) const
{
    if (slotTypes[(size_t) s].load() != Reverse) return false;
    return juce::roundToInt (specDefs (Reverse)[0].fromNorm (rt[(size_t) s].gen[0]->load())) == RevInPlace;
}

void BeatRackProcessor::updateLatencyState()
{
    int found = -1;
    for (int s : visibleSlots())
        if (isInPlaceReverse (s) && rt[(size_t) s].on->load() > 0.5f) { found = s; break; }
    laSlot.store (found);
    const bool want = found >= 0;
    if (want != lookaheadOn.load())
    {
        setLatencySamples (want ? laSamples : 0);
        lookaheadOn.store (want);
    }
}

//==============================================================================
juce::uint64 BeatRackProcessor::encodeOrder (const std::array<int, kNumSlots>& o)
{
    juce::uint64 b = 0;
    for (int i = 0; i < kNumSlots; ++i) b |= ((juce::uint64) (o[(size_t) i] & 0xf)) << (4 * i);
    return b;
}

std::array<int, kNumSlots> BeatRackProcessor::getOrder() const
{
    std::array<int, kNumSlots> o;
    const auto b = orderBits.load();
    for (int i = 0; i < kNumSlots; ++i) o[(size_t) i] = (int) ((b >> (4 * i)) & 0xf);
    return o;
}

void BeatRackProcessor::setOrder (const std::array<int, kNumSlots>& o)
{
    std::array<bool, kNumSlots> seen {};
    for (auto v : o)
    {
        if (v < 0 || v >= kNumSlots || seen[(size_t) v]) return;
        seen[(size_t) v] = true;
    }
    orderBits.store (encodeOrder (o));
    ++presetNames.version;
}

std::vector<int> BeatRackProcessor::visibleSlots() const
{
    std::vector<int> v;
    for (int s : getOrder())
        if (slotTypes[(size_t) s].load() >= 0) v.push_back (s);
    return v;
}

juce::String BeatRackProcessor::slotName (int s) const
{
    const int t = getSlotType (s);
    if (t < 0) return {};
    int count = 0, index = 0;
    for (int o : visibleSlots())
        if (getSlotType (o) == t)
        {
            ++count;
            if (o == s) index = count;
        }
    juce::String n = effectInfo (t).name;
    return count > 1 ? n + " " + juce::String (index) : n;
}

// visible (dans l'ordre voulu) puis les slots vides
static std::array<int, kNumSlots> orderFrom (const std::vector<int>& visible)
{
    std::array<int, kNumSlots> o {};
    std::array<bool, kNumSlots> used {};
    int i = 0;
    for (int s : visible) if (! used[(size_t) s]) { o[(size_t) i++] = s; used[(size_t) s] = true; }
    for (int s = 0; s < kNumSlots; ++s) if (! used[(size_t) s]) o[(size_t) i++] = s;
    return o;
}

void BeatRackProcessor::moveSlot (int fromPos, int toPos)
{
    auto v = visibleSlots();
    if (v.empty()) return;
    fromPos = juce::jlimit (0, (int) v.size() - 1, fromPos);
    toPos = juce::jlimit (0, (int) v.size() - 1, toPos);
    if (fromPos == toPos) return;
    const int s = v[(size_t) fromPos];
    v.erase (v.begin() + fromPos);
    v.insert (v.begin() + toPos, s);
    setOrder (orderFrom (v));
}

juce::String BeatRackProcessor::spid (int s, const juce::String& name) const
{
    if (isCommonParam (name)) return slotPid (s, name);
    const int k = specIndex (getSlotType (s), name);
    return k >= 0 ? genericPid (s, k) : juce::String();
}

float BeatRackProcessor::slotValue (int s, const juce::String& name) const
{
    if (isCommonParam (name)) return apvts.getRawParameterValue (slotPid (s, name))->load();
    const int t = getSlotType (s);
    const int k = specIndex (t, name);
    if (k < 0) return 0.0f;
    return specDefs (t)[(size_t) k].fromNorm (rt[(size_t) s].gen[(size_t) k]->load());
}

void BeatRackProcessor::setSlotValue (int s, const juce::String& name, float v)
{
    auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (spid (s, name)));
    if (p == nullptr) return;
    float norm;
    if (isCommonParam (name)) norm = p->convertTo0to1 (v);
    else
    {
        const int t = getSlotType (s);
        norm = specDefs (t)[(size_t) specIndex (t, name)].toNorm (v);
    }
    p->beginChangeGesture();
    p->setValueNotifyingHost (norm);
    p->endChangeGesture();
}

void BeatRackProcessor::resetSlotParams (int s, int type, bool on)
{
    auto set = [] (juce::RangedAudioParameter* p, float norm) {
        if (p == nullptr) return;
        p->beginChangeGesture();
        p->setValueNotifyingHost (norm);
        p->endChangeGesture();
    };
    for (auto& n : commonParamNames())
    {
        auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (slotPid (s, n)));
        set (p, n == "on" ? (on ? 1.0f : 0.0f) : p->getDefaultValue());
    }
    const auto& d = specDefs (juce::jmax (0, type));
    for (int k = 0; k < kNumGeneric; ++k)
        set (dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (genericPid (s, k))),
             type >= 0 && k < (int) d.size() ? d[(size_t) k].toNorm (d[(size_t) k].def) : 0.0f);
}

void BeatRackProcessor::rebuildEffect (int s)
{
    const int t = slotTypes[(size_t) s].load();
    std::unique_ptr<Effect> n;
    if (t >= 0)
    {
        n = createEffect (t, s, apvts);
        n->prepare (sr);
        n->reset();
    }
    {
        const juce::SpinLock::ScopedLockType lock (fxLock);
        std::swap (fx[(size_t) s], n);
        auto& r = rt[(size_t) s];
        r.held = 0;
        r.presence = 0.0f;
        r.mainSm = 0.0f;
        r.mixSm = 1.0f;
        r.phase = 0.0;
        r.lastPatternParam = -1;
    }
    // l'ancien effet est détruit ici, hors du verrou
}

void BeatRackProcessor::setSlotType (int s, int type)
{
    if (s < 0 || s >= kNumSlots) return;
    slotTypes[(size_t) s].store (type);   // le thread audio ignore le slot tant que l'effet ne correspond pas
    resetSlotParams (s, type, false);
    curves.resetSlot (s, juce::jmax (0, type));
    presetNames.fx[(size_t) s].clear();
    rebuildEffect (s);
    rt[(size_t) s].patternUi.store (0);
    ++presetNames.version;
}

int BeatRackProcessor::addEffect (int type)
{
    if (type < 0 || type >= NumEffects) return -1;
    int s = -1;
    for (int i = 0; i < kNumSlots && s < 0; ++i)
        if (slotTypes[(size_t) i].load() < 0) s = i;
    if (s < 0) return -1;
    setSlotType (s, type);
    resetSlotParams (s, type, true);
    auto v = visibleSlots();
    v.erase (std::remove (v.begin(), v.end(), s), v.end());
    v.push_back (s);
    setOrder (orderFrom (v));
    updateLatencyState();
    return s;
}

int BeatRackProcessor::duplicateSlot (int src)
{
    const int type = getSlotType (src);
    if (type < 0) return -1;
    int d = -1;
    for (int i = 0; i < kNumSlots && d < 0; ++i)
        if (slotTypes[(size_t) i].load() < 0) d = i;
    if (d < 0) return -1;
    setSlotType (d, type);
    std::vector<juce::String> ids;
    for (auto& n : commonParamNames()) ids.push_back (n);
    for (int k = 0; k < kNumGeneric; ++k) ids.push_back ("p" + juce::String (k + 1));
    for (auto& n : ids)
    {
        auto* from = apvts.getParameter ("s" + juce::String (src + 1) + "_" + n);
        auto* to = apvts.getParameter ("s" + juce::String (d + 1) + "_" + n);
        if (from != nullptr && to != nullptr)
        {
            to->beginChangeGesture();
            to->setValueNotifyingHost (from->getValue());
            to->endChangeGesture();
        }
    }
    curves.copySlot (src, d);
    presetNames.fx[(size_t) d] = presetNames.fx[(size_t) src];
    auto v = visibleSlots();
    v.erase (std::remove (v.begin(), v.end(), d), v.end());
    const auto it = std::find (v.begin(), v.end(), src);
    v.insert (it == v.end() ? v.end() : it + 1, d);
    setOrder (orderFrom (v));
    syncPatternsFromParams();
    updateLatencyState();
    return d;
}

void BeatRackProcessor::removeSlot (int s)
{
    if (getSlotType (s) < 0 || visibleSlots().size() <= 1) return;
    slotTypes[(size_t) s].store (kNoEffect);
    resetSlotParams (s, kNoEffect, false);
    curves.resetSlot (s, 0);
    presetNames.fx[(size_t) s].clear();
    rebuildEffect (s);
    setOrder (orderFrom (visibleSlots()));
    updateLatencyState();
}

void BeatRackProcessor::selectPattern (int e, int p)
{
    p = juce::jlimit (0, kNumPatterns - 1, p);
    rt[(size_t) e].patternRequest.store (p);
    rt[(size_t) e].patternUi.store (p);
    if (auto* param = apvts.getParameter (slotPid (e, "pattern")))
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
    {
    const juce::SpinLock::ScopedLockType lock (fxLock);
    sr = sampleRate;
    for (auto& f : fx) if (f != nullptr) { f->prepare (sr); f->reset(); }
    presenceStep = (float) (1.0 / (sr * 0.004));
    laSamples = (int) std::round (sr * kLookaheadSeconds);
    pre.prepare (kLookaheadSeconds + 0.5, sr);
    lastLookahead = ! lookaheadOn.load();   // force la remise à zéro au prochain bloc
    for (auto& r : rt)
    {
        r.held = 0;
        r.presence = 0.0f;
        r.mainSm = 0.0f;
        r.mixSm = 1.0f;
    }
    scopeBin = -1;
    }
    if (lookaheadOn.load()) setLatencySamples (laSamples);
    updateLatencyState();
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
    const juce::SpinLock::ScopedLockType lock (fxLock);   // le thread UI ne remplace un effet qu'entre deux blocs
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

    // --- Chaîne : slots visibles, dans l'ordre ------------------------------------
    std::array<int, kNumSlots> vis {};
    int nVis = 0;
    std::array<bool, kNumSlots> ready {}, inPlace {};
    for (int s : getOrder())
    {
        const int t = slotTypes[(size_t) s].load();
        if (t < 0) continue;
        ready[(size_t) s] = fx[(size_t) s] != nullptr && fx[(size_t) s]->type == t;
        inPlace[(size_t) s] = isInPlaceReverse (s);
        vis[(size_t) nVis++] = s;
    }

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
    int laS = la ? laSlot.load() : -1;
    if (laS >= 0 && ! (ready[(size_t) laS] && inPlace[(size_t) laS])) laS = -1;
    const double laBeats = la ? laSamples / spb : 0.0;
    const float revMix = laS >= 0 ? rt[(size_t) laS].mix->load() : 0.0f;
    const int revFade = juce::jmax (16, (int) (sr * 0.004));

    // --- Paramètres par bloc -----------------------------------------------------
    struct BlockInfo { double inc, lenBeats; int mode; bool always, mixLane; float smoothCoef, mix; bool on; };
    std::array<BlockInfo, kNumSlots> bi;
    const auto& divs = divisions();
    for (int e = 0; e < kNumSlots; ++e)
    {
        auto& r = rt[(size_t) e];
        auto& b = bi[(size_t) e];
        b.lenBeats = divs[(size_t) juce::jlimit (0, (int) divs.size() - 1, (int) r.rate->load())].beats;
        b.inc = ppqPerSample / b.lenBeats;
        b.mode = (int) r.mode->load();
        b.always = (int) r.trigger->load() == TrigAlways;
        b.mixLane = r.mixlane->load() > 0.5f;
        b.mix = r.mix->load();
        b.on = r.on->load() > 0.5f && ready[(size_t) e];
        const float ms = r.smooth->load();
        b.smoothCoef = ms <= 0.01f ? 1.0f : (float) (1.0 - std::exp (-1.0 / (sr * ms * 0.001)));

        const int pp = (int) r.patternP->load() - 1;
        if (pp != r.lastPatternParam) { r.pattern = juce::jlimit (0, kNumPatterns - 1, pp); r.lastPatternParam = pp; }
        const int req = r.patternRequest.exchange (-1);
        if (req >= 0) r.pattern = req;

        if (ready[(size_t) e]) fx[(size_t) e]->block (spb);
    }

    // Avance la phase d'un slot ; renvoie true si la courbe reboucle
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

    // --- Oscilloscope du slot affiché ---------------------------------------------
    const int uiS = uiSlot.load();
    if (uiS != scopeSlotSeen)
    {
        scopeSlotSeen = uiS;
        for (int i = 0; i < kScopeBins; ++i) { scope.in[(size_t) i].store (0.0f); scope.out[(size_t) i].store (0.0f); }
        scopeBin = -1;
        scope.slot.store (uiS);
    }
    bool scopeFed = false;
    auto scopeFeed = [&] (double phase, float inPk, float outPk) {
        const int bin = juce::jlimit (0, kScopeBins - 1, (int) (phase * kScopeBins));
        if (bin != scopeBin)
        {
            if (scopeBin >= 0)
            {
                scope.in[(size_t) scopeBin].store (scopeIn);
                scope.out[(size_t) scopeBin].store (scopeOut);
                for (int k = scopeBin + 1; k < bin && bin - scopeBin < 16; ++k)   // cycle très court : on comble
                {
                    scope.in[(size_t) k].store (scopeIn);
                    scope.out[(size_t) k].store (scopeOut);
                }
            }
            scopeBin = bin;
            scopeIn = scopeOut = 0.0f;
        }
        scopeIn = juce::jmax (scopeIn, inPk);
        scopeOut = juce::jmax (scopeOut, outPk);
        scopeFed = true;
    };

    // --- Boucle échantillon ------------------------------------------------------
    float* L = buffer.getWritePointer (0);
    float* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
    auto midiIt = midi.cbegin();
    const auto midiEnd = midi.cend();
    std::array<bool, kNumSlots> retrig {};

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
            int pos, p;
            noteToSlot (msg.getNoteNumber(), pos, p);
            if (pos >= nVis) continue;
            const int e = vis[(size_t) pos];
            // en mode anticipation, tout est retardé sauf le Reverse sur place qui a besoin de voir l'avenir
            if (la && e != laS)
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
            applyNote (d.slot, d.pattern, d.on);
            delHead = (delHead + 1) % (int) delayed.size();
            --delCount;
        }
        for (int e = 0; e < kNumSlots; ++e)
            if (rt[(size_t) e].retrigPending) { retrig[(size_t) e] = true; rt[(size_t) e].retrigPending = false; }

        float l = L[i];
        float r = R != nullptr ? R[i] : l;
        const double ppqRaw = ppq + i * ppqStep;
        const double ppqNow = ppqRaw - laBeats;

        if (la)
        {
            // 1) Reverse évalué "en avance" : on note les débuts / fins de passage à inverser
            bool gate = false, wrapped = false;
            if (laS >= 0)
            {
                auto& st = rt[(size_t) laS];
                const auto& b = bi[(size_t) laS];
                wrapped = advancePhase (st, b, ppqRaw);
                const bool active = b.on && (b.always || st.held > 0);
                gate = active && curves.lookup (laS, kLaneMain, st.pattern, st.phase) > 0.5f;
                revPresence = b.on ? juce::jmin (1.0f, revPresence + presenceStep) : juce::jmax (0.0f, revPresence - presenceStep);
            }
            const bool pushStart = gate && (! aheadGate || wrapped || (laS >= 0 && retrig[(size_t) laS]));
            const bool pushEnd = ! gate && aheadGate;
            if ((pushStart || pushEnd) && revCount < (int) revEvents.size())
                revEvents[(size_t) ((revHead + revCount++) % (int) revEvents.size())] = { rawIdx, pushStart };
            aheadGate = gate;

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

            if (laS >= 0 && laS == uiS && (playing || rt[(size_t) laS].held > 0))
            {
                const auto& b = bi[(size_t) laS];
                double ph = rt[(size_t) laS].phase;
                if (b.mode == ModeSync) { ph = ppqNow / b.lenBeats; ph -= std::floor (ph); }
                laPhase = ph;
                scopeFeed (ph, juce::jmax (std::abs (dl), std::abs (dr)), juce::jmax (std::abs (l), std::abs (r)));
            }
        }

        for (int k = 0; k < nVis; ++k)
        {
            const int e = vis[(size_t) k];
            if (! ready[(size_t) e]) continue;
            if (inPlace[(size_t) e] && (e == laS || ! la)) continue;   // géré ci-dessus (ou en attente de la latence)
            auto& st = rt[(size_t) e];
            const auto& b = bi[(size_t) e];
            auto* f = fx[(size_t) e].get();

            const bool wrapped = advancePhase (st, b, ppqNow);
            const bool gateOn = b.always || st.held > 0;
            const bool active = b.on && gateOn;
            st.presence = active ? juce::jmin (1.0f, st.presence + presenceStep) : juce::jmax (0.0f, st.presence - presenceStep);
            const bool feed = e == uiS && (playing || st.held > 0);
            const float inPk = feed ? juce::jmax (std::abs (l), std::abs (r)) : 0.0f;

            if (! b.on && st.presence <= 0.0f)
            {
                f->idle (l, r);
                if (feed) scopeFeed (st.phase, inPk, inPk);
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
            f->process (l, r, m);
            if (feed) scopeFeed (st.phase, inPk, juce::jmax (std::abs (l), std::abs (r)));
        }

        outSm += (outTarget - outSm) * 0.002f;
        l *= outSm;
        r *= outSm;
        if (! std::isfinite (l)) l = 0.0f;
        if (! std::isfinite (r)) r = 0.0f;
        L[i] = l;
        if (R != nullptr) R[i] = r;
    }
    if (scopeFed) ++scope.version;

    // --- Infos UI --------------------------------------------------------------
    for (int e = 0; e < kNumSlots; ++e)
    {
        auto& st = rt[(size_t) e];
        const auto& b = bi[(size_t) e];
        double phase = st.phase;
        const bool isLa = e == laS;
        if (isLa && b.mode == ModeSync)   // affiché à la position qu'on entend
        {
            const double ph = (internalPpq - laBeats) / b.lenBeats;
            phase = ph - std::floor (ph);
        }
        const bool on = (inPlace[(size_t) e] && (isLa || ! la)) ? b.on : st.presence > 0.0f;
        meters[(size_t) e].phase.store ((float) phase);
        meters[(size_t) e].main.store (isLa ? curves.lookup (e, kLaneMain, st.pattern, phase) : st.mainSm);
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
    state.setProperty ("format", 2, nullptr);
    juce::StringArray types, o;
    for (int s = 0; s < kNumSlots; ++s)
    {
        const int t = getSlotType (s);
        types.add (t >= 0 ? juce::String (effectInfo (t).key) : juce::String());
    }
    for (auto v : getOrder()) o.add (juce::String (v));
    state.setProperty ("slots", types.joinIntoString (","), nullptr);
    state.setProperty ("order", o.joinIntoString (","), nullptr);
    state.setProperty ("uiSlot", uiSlot.load(), nullptr);
    state.setProperty ("globalPreset", presetNames.global, nullptr);
    for (int e = 0; e < kNumSlots; ++e)
        state.setProperty ("fxPreset_" + juce::String (e + 1), presetNames.fx[(size_t) e], nullptr);
    return state;
}

// Ancien format (un onglet fixe par effet) -> slots : les effets allumés deviennent des slots, dans l'ordre de la chaîne.
void BeatRackProcessor::migrateLegacyState (juce::ValueTree& state)
{
    auto oldValue = [&state] (const juce::String& id, bool& found) -> float {
        for (auto c : state)
            if (c.hasType ("PARAM") && c.getProperty ("id").toString() == id) { found = true; return (float) c.getProperty ("value"); }
        found = false;
        return 0.0f;
    };

    std::vector<int> order;
    for (auto& k : juce::StringArray::fromTokens (state.getProperty ("order").toString(), ",", ""))
    {
        const int e = effectFromKey (k);
        if (e >= 0 && std::find (order.begin(), order.end(), e) == order.end()) order.push_back (e);
    }
    for (int e = 0; e < NumEffects; ++e)
        if (std::find (order.begin(), order.end(), e) == order.end()) order.push_back (e);

    std::vector<int> types;
    for (int e : order)
    {
        bool found;
        if (oldValue (legacyPid (e, "on"), found) > 0.5f && (int) types.size() < kNumSlots) types.push_back (e);
    }
    const bool none = types.empty();
    if (none) types.push_back (Volume);

    juce::ValueTree ns (state.getType());
    for (auto c : state)
        if (c.hasType ("PARAM") && c.getProperty ("id").toString() == "out") ns.appendChild (c.createCopy(), nullptr);

    juce::StringArray slotKeys;
    for (int s = 0; s < kNumSlots; ++s)
    {
        if (s >= (int) types.size()) { slotKeys.add ({}); continue; }
        const int t = types[(size_t) s];
        slotKeys.add (effectInfo (t).key);
        for (auto& name : commonParamNames())
        {
            bool found;
            const float v = oldValue (legacyPid (t, name.toRawUTF8()), found);
            if (found) ns.appendChild (juce::ValueTree ("PARAM", { { "id", slotPid (s, name) }, { "value", v } }), nullptr);
        }
        const auto& d = specDefs (t);
        for (int k = 0; k < (int) d.size(); ++k)
        {
            bool found;
            const float v = oldValue (legacyPid (t, d[(size_t) k].id), found);
            ns.appendChild (juce::ValueTree ("PARAM", { { "id", genericPid (s, k) },
                                                        { "value", d[(size_t) k].toNorm (found ? v : d[(size_t) k].def) } }), nullptr);
        }
        ns.setProperty ("fxPreset_" + juce::String (s + 1), state.getProperty (juce::String ("fxPreset_") + effectInfo (t).key, ""), nullptr);
    }

    // Courbes : "fx" -> "slot"
    juce::ValueTree nc ("CURVES");
    for (auto c : state.getChildWithName ("CURVES"))
    {
        const int t = effectFromKey (c.getProperty ("fx").toString());
        const auto it = std::find (types.begin(), types.end(), t);
        if (it == types.end()) continue;
        auto cc = c.createCopy();
        cc.removeProperty ("fx", nullptr);
        cc.setProperty ("slot", (int) (it - types.begin()), nullptr);
        nc.appendChild (cc, nullptr);
    }
    ns.appendChild (nc, nullptr);

    const int oldUi = state.getProperty ("uiEffect", 0);
    const auto uiIt = std::find (types.begin(), types.end(), oldUi);
    ns.setProperty ("uiSlot", uiIt == types.end() ? 0 : (int) (uiIt - types.begin()), nullptr);
    ns.setProperty ("globalPreset", state.getProperty ("globalPreset", ""), nullptr);
    ns.setProperty ("slots", slotKeys.joinIntoString (","), nullptr);
    ns.setProperty ("format", 2, nullptr);
    state = ns;
}

void BeatRackProcessor::applyStateTree (const juce::ValueTree& source, bool restoreUi)
{
    if (! source.hasType (apvts.state.getType())) return;
    auto state = source.createCopy();
    if ((int) state.getProperty ("format", 1) < 2) migrateLegacyState (state);

    // Types des slots
    auto keys = juce::StringArray::fromTokens (state.getProperty ("slots").toString(), ",", "");
    std::array<int, kNumSlots> types;
    types.fill (kNoEffect);
    for (int s = 0; s < kNumSlots && s < keys.size(); ++s) types[(size_t) s] = effectFromKey (keys[s]);
    if (std::all_of (types.begin(), types.end(), [] (int t) { return t < 0; })) types[0] = Volume;
    for (int s = 0; s < kNumSlots; ++s) slotTypes[(size_t) s].store (types[(size_t) s]);

    // Courbes : défauts du type, puis celles du preset
    for (int s = 0; s < kNumSlots; ++s) curves.resetSlot (s, juce::jmax (0, types[(size_t) s]));
    curves.fromValueTree (state.getChildWithName ("CURVES"));

    // Ordre : slots visibles dans l'ordre sauvé, puis les autres
    std::vector<int> list;
    for (auto& k : juce::StringArray::fromTokens (state.getProperty ("order").toString(), ",", ""))
    {
        const int v = k.getIntValue();
        if (k.containsOnly ("0123456789") && v >= 0 && v < kNumSlots && types[(size_t) v] >= 0
            && std::find (list.begin(), list.end(), v) == list.end()) list.push_back (v);
    }
    for (int s = 0; s < kNumSlots; ++s)
        if (types[(size_t) s] >= 0 && std::find (list.begin(), list.end(), s) == list.end()) list.push_back (s);
    setOrder (orderFrom (list));

    if (restoreUi) uiSlot = juce::jlimit (0, kNumSlots - 1, (int) state.getProperty ("uiSlot", 0));
    presetNames.global = state.getProperty ("globalPreset", "").toString();
    for (int e = 0; e < kNumSlots; ++e)
        presetNames.fx[(size_t) e] = state.getProperty ("fxPreset_" + juce::String (e + 1), "").toString();

    state.removeChild (state.getChildWithName ("CURVES"), nullptr);
    // Les paramètres absents reprennent leur valeur par défaut (celle du type pour les paramètres génériques)
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            bool found = false;
            for (auto c : state)
                if (c.hasType ("PARAM") && c.getProperty ("id").toString() == rp->paramID) { found = true; break; }
            if (found) continue;
            float v = rp->convertFrom0to1 (rp->getDefaultValue());
            for (int s = 0; s < kNumSlots; ++s)
                for (int k = 0; k < kNumGeneric; ++k)
                    if (rp->paramID == genericPid (s, k))
                    {
                        const int t = types[(size_t) s];
                        v = t >= 0 && k < (int) specDefs (t).size() ? specDefs (t)[(size_t) k].toNorm (specDefs (t)[(size_t) k].def) : 0.0f;
                    }
            state.appendChild (juce::ValueTree ("PARAM", { { "id", rp->paramID }, { "value", v } }), nullptr);
        }
    apvts.replaceState (state);
    for (int s = 0; s < kNumSlots; ++s) rebuildEffect (s);
    syncPatternsFromParams();
    updateLatencyState();
}

void BeatRackProcessor::syncPatternsFromParams()
{
    for (int e = 0; e < kNumSlots; ++e)
    {
        const int p = juce::jlimit (0, kNumPatterns - 1, (int) rt[(size_t) e].patternP->load() - 1);
        rt[(size_t) e].patternRequest.store (p);
        rt[(size_t) e].patternUi.store (p);
    }
    ++presetNames.version;
}

//==============================================================================
juce::ValueTree BeatRackProcessor::createEffectTree (int s)
{
    const int t = getSlotType (s);
    juce::ValueTree tree ("BRFX");
    tree.setProperty ("version", 2, nullptr);
    tree.setProperty ("fx", effectInfo (juce::jmax (0, t)).key, nullptr);
    for (auto& name : commonParamNames())
        if (name != "on")
            tree.appendChild (juce::ValueTree ("PARAM", { { "id", name }, { "value", slotValue (s, name) } }), nullptr);
    for (auto& d : specDefs (juce::jmax (0, t)))
        tree.appendChild (juce::ValueTree ("PARAM", { { "id", juce::String (d.id) }, { "value", slotValue (s, d.id) } }), nullptr);
    for (int l = 0; l < kNumLanes; ++l)
        for (int p = 0; p < kNumPatterns; ++p)
            tree.appendChild (juce::ValueTree ("C", { { "lane", l }, { "pattern", p }, { "pts", curves.get (s, l, p).toString() } }), nullptr);
    return tree;
}

bool BeatRackProcessor::applyEffectTree (int s, const juce::ValueTree& tree)
{
    const int t = getSlotType (s);
    if (t < 0 || ! tree.hasType ("BRFX") || tree.getProperty ("fx").toString() != effectInfo (t).key) return false;
    auto valueOf = [&tree] (const juce::String& id, float def) {
        for (auto c : tree)
            if (c.hasType ("PARAM") && c.getProperty ("id").toString() == id) return (float) c.getProperty ("value");
        return def;
    };
    for (auto& name : commonParamNames())
        if (name != "on")
            if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (slotPid (s, name))))
                setSlotValue (s, name, valueOf (name, p->convertFrom0to1 (p->getDefaultValue())));
    for (auto& d : specDefs (t))
        setSlotValue (s, d.id, valueOf (d.id, d.def));
    for (auto c : tree)
        if (c.hasType ("C"))
        {
            const int l = c.getProperty ("lane"), p = c.getProperty ("pattern");
            if (l >= 0 && l < kNumLanes && p >= 0 && p < kNumPatterns)
                curves.set (s, l, p, Curve::fromString (c.getProperty ("pts").toString()));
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
