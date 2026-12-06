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
    for (auto& r : rt)
    {
        r.held = 0;
        r.presence = 0.0f;
        r.mainSm = 0.0f;
        r.mixSm = 1.0f;
    }
}

void BeatRackProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        for (auto& r : rt) r.held = 0;
        return;
    }
    if (! (m.isNoteOn() || m.isNoteOff())) return;

    const int note = m.getNoteNumber();
    const int e = note % 12;
    auto& r = rt[(size_t) e];
    if (m.isNoteOn())
    {
        ++r.held;
        r.retrigPending = true;
        if (note >= kFirstPatternNote)
        {
            const int p = (note - kFirstPatternNote) / 12;
            if (p < kNumPatterns) r.pattern = p;
        }
        if ((int) r.mode->load() != ModeSync) r.phase = 0.0;
    }
    else
    {
        r.held = juce::jmax (0, r.held - 1);
    }
}

void BeatRackProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numCh = juce::jmin (2, buffer.getNumChannels());
    for (int c = getTotalNumInputChannels(); c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
    if (numCh == 0 || n == 0) return;

    // --- Transport -----------------------------------------------------------
    double bpm = 120.0, ppq = internalPpq;
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = juce::jlimit (20.0, 400.0, *b);
            playing = pos->getIsPlaying();
            if (playing)
                if (auto p = pos->getPpqPosition()) ppq = *p;
        }
    const double spb = sr * 60.0 / bpm;
    const double ppqPerSample = 1.0 / spb;
    internalPpq = ppq + n * ppqPerSample;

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
        while (midiIt != midiEnd && (*midiIt).samplePosition <= i)
        {
            handleMidi ((*midiIt).getMessage());
            ++midiIt;
        }
        for (int e = 0; e < NumEffects; ++e)
            if (rt[(size_t) e].retrigPending) { retrig[(size_t) e] = true; rt[(size_t) e].retrigPending = false; }

        float l = L[i];
        float r = R != nullptr ? R[i] : l;
        const double ppqNow = ppq + i * ppqPerSample;

        for (int k = 0; k < NumEffects; ++k)
        {
            const int e = order[(size_t) k];
            auto& st = rt[(size_t) e];
            const auto& b = bi[(size_t) e];

            // Phase de la courbe
            bool wrapped = false;
            if (b.mode == ModeSync)
            {
                const double ph = ppqNow / b.lenBeats;
                const double np = ph - std::floor (ph);
                wrapped = np < st.phase;
                st.phase = np;
            }
            else
            {
                st.phase += b.inc;
                if (st.phase >= 1.0)
                {
                    if (b.mode == ModeTrig) { st.phase -= std::floor (st.phase); wrapped = true; }
                    else st.phase = 1.0;
                }
            }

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
    for (int e = 0; e < NumEffects; ++e)
    {
        auto& st = rt[(size_t) e];
        meters[(size_t) e].phase.store ((float) st.phase);
        meters[(size_t) e].main.store (st.mainSm);
        meters[(size_t) e].mix.store (st.mixSm);
        meters[(size_t) e].active.store (st.presence > 0.0f);
        st.patternUi.store (st.pattern);
    }
}

//==============================================================================
void BeatRackProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("CURVES"), nullptr);
    state.appendChild (curves.toValueTree(), nullptr);
    juce::StringArray o;
    for (auto v : getOrder()) o.add (effectInfo (v).key);
    state.setProperty ("order", o.joinIntoString (","), nullptr);
    state.setProperty ("uiEffect", uiEffect.load(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void BeatRackProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto state = juce::ValueTree::fromXml (*xml);
    if (! state.hasType (apvts.state.getType())) return;

    curves.fromValueTree (state.getChildWithName ("CURVES"));
    auto keys = juce::StringArray::fromTokens (state.getProperty ("order").toString(), ",", "");
    if (keys.size() == NumEffects)
    {
        std::array<int, NumEffects> o {};
        for (int i = 0; i < NumEffects; ++i)
        {
            o[(size_t) i] = -1;
            for (int e = 0; e < NumEffects; ++e)
                if (keys[i] == effectInfo (e).key) o[(size_t) i] = e;
        }
        setOrder (o);
    }
    uiEffect = juce::jlimit (0, NumEffects - 1, (int) state.getProperty ("uiEffect", 0));
    state.removeChild (state.getChildWithName ("CURVES"), nullptr);
    apvts.replaceState (state);
}

juce::AudioProcessorEditor* BeatRackProcessor::createEditor() { return new BeatRackEditor (*this); }
} // namespace br

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new br::BeatRackProcessor(); }
