// Banc de test hors-ligne : vérifie le DSP, l'état, les courbes, et fait des captures de l'UI.
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "Presets.h"
#include "UI/PluginEditor.h"
#include "PresetManager.h"

using namespace br;

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { ++failures; std::cout << "  FAIL: " << msg << "\n"; } } while (0)

struct FakePlayHead;
static FakePlayHead* currentHead = nullptr;

struct FakePlayHead : juce::AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0;
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm);
        p.setPpqPosition (ppq);
        p.setIsPlaying (playing);
        return p;
    }
};

// Signal de test : accords en dents de scie hachés + bruit, assez "vocal" pour entendre les effets.
static juce::AudioBuffer<float> makeInput (double sr, double seconds)
{
    const int n = (int) (sr * seconds);
    juce::AudioBuffer<float> b (2, n);
    juce::Random rnd (42);
    const double notes[] = { 220.0, 277.18, 329.63, 246.94, 311.13, 369.99 };
    for (int i = 0; i < n; ++i)
    {
        const double t = i / sr;
        const int beat = (int) (t * 2.0);
        const double f = notes[beat % 6];
        double s = 0.0;
        for (int h = 1; h <= 6; ++h) s += std::sin (2.0 * juce::MathConstants<double>::pi * f * h * t) / h;
        const double env = std::exp (-3.0 * std::fmod (t, 0.5));
        const float noise = (rnd.nextFloat() * 2.0f - 1.0f) * 0.05f;
        b.setSample (0, i, (float) (s * 0.25 * env) + noise);
        b.setSample (1, i, (float) (s * 0.25 * env * 0.9) - noise);
    }
    return b;
}

static void setParam (BeatRackProcessor& p, const juce::String& id, float value)
{
    auto* prm = p.apvts.getParameter (id);
    jassert (prm != nullptr);
    if (auto* c = dynamic_cast<juce::RangedAudioParameter*> (prm))
        c->setValueNotifyingHost (c->convertTo0to1 (value));
}

static juce::AudioBuffer<float> render (BeatRackProcessor& p, const juce::AudioBuffer<float>& in, double sr,
                                        std::function<void (juce::MidiBuffer&, int start, int len)> midiGen = {})
{
    FakePlayHead ph;
    if (currentHead != nullptr) ph.playing = currentHead->playing;
    p.setPlayHead (&ph);
    p.prepareToPlay (sr, 512);
    juce::AudioBuffer<float> out (in);
    juce::MidiBuffer midi;
    for (int start = 0; start < out.getNumSamples(); start += 512)
    {
        const int len = juce::jmin (512, out.getNumSamples() - start);
        juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, start, len);
        midi.clear();
        if (midiGen) midiGen (midi, start, len);
        ph.ppq = start / (sr * 60.0 / ph.bpm);
        p.processBlock (view, midi);
    }
    p.setPlayHead (nullptr);
    return out;
}

static void writeWav (const juce::AudioBuffer<float>& b, double sr, const juce::File& f)
{
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
    if (auto* w = wav.createWriterFor (os.get(), sr, 2, 24, {}, 0))
    {
        os.release();
        std::unique_ptr<juce::AudioFormatWriter> writer (w);
        writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }
}

static float rmsDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    double s = 0.0;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < a.getNumSamples(); ++i)
        {
            const double d = a.getSample (c, i) - b.getSample (c, i);
            s += d * d;
        }
    return (float) std::sqrt (s / (2.0 * a.getNumSamples()));
}

static bool allFinite (const juce::AudioBuffer<float>& b, float& peak)
{
    peak = 0.0f;
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float v = b.getSample (c, i);
            if (! std::isfinite (v)) return false;
            peak = juce::jmax (peak, std::abs (v));
        }
    return true;
}

// Plus grand saut entre deux échantillons consécutifs (détection grossière de clics)
static float maxJump (const juce::AudioBuffer<float>& b)
{
    float m = 0.0f;
    for (int c = 0; c < 2; ++c)
        for (int i = 1; i < b.getNumSamples(); ++i)
            m = juce::jmax (m, std::abs (b.getSample (c, i) - b.getSample (c, i - 1)));
    return m;
}

static void testCurves()
{
    std::cout << "Curves\n";
    Curve c = Curve::fromList ({ { 0, 0, 0 }, { 1, 1, 0 } });
    CHECK (std::abs (c.eval (0.5f) - 0.5f) < 1e-5f, "linear eval");
    c.pts[0].bend = 0.5f;
    CHECK (c.eval (0.5f) > 0.6f, "positive bend bulges up (rising)");
    Curve d = Curve::fromList ({ { 0, 1, 0.5f }, { 1, 0, 0 } });
    CHECK (d.eval (0.5f) > 0.6f, "positive bend bulges up (falling)");

    auto g = gateCurve (4, 0.5f);
    CHECK (g.eval (0.1f) == 1.0f && g.eval (0.2f) == 0.0f && g.eval (0.3f) == 1.0f, "gate steps");

    auto h = c; h.flipHorizontal();
    CHECK (std::abs (h.eval (0.3f) - c.eval (0.7f)) < 1e-4f, "flipH mirrors");
    auto v = c; v.flipVertical();
    CHECK (std::abs (v.eval (0.3f) - (1.0f - c.eval (0.3f))) < 1e-4f, "flipV inverts");

    Curve p = Curve::flat (0.0f);
    p.paint (0.25f, 0.5f, 1.0f, Curve::PaintShape::Step);
    CHECK (p.eval (0.3f) == 1.0f && p.eval (0.1f) == 0.0f && p.eval (0.6f) == 0.0f, "paint step");
    p.paint (0.5f, 0.75f, 0.5f, Curve::PaintShape::Step);
    CHECK (p.eval (0.3f) == 1.0f && p.eval (0.6f) == 0.5f, "paint adjacent");

    auto s = Curve::fromString (g.toString());
    CHECK (s == g, "string round trip");

    auto sh = g; sh.shift (0.125f);
    CHECK (sh.eval (0.2f) == 1.0f && sh.eval (0.1f) == 0.0f, "shift");

    // sinus : écart max avec un vrai sinus
    auto sine = genericPresets()[0].main;
    float err = 0.0f;
    for (int i = 0; i <= 100; ++i)
    {
        const float x = i / 100.0f;
        err = juce::jmax (err, std::abs (sine.eval (x) - (0.5f + 0.5f * std::sin (x * 6.2831853f))));
    }
    CHECK (err < 0.03f, "sine approximation error " << err);
}

static void testEffects (const juce::File& outDir)
{
    std::cout << "Effects\n";
    const double sr = 48000.0;
    auto input = makeInput (sr, 8.0);   // 4 mesures à 120 bpm
    writeWav (input, sr, outDir.getChildFile ("00_input.wav"));

    {
        BeatRackProcessor p;
        auto out = render (p, input, sr);
        CHECK (rmsDiff (out, input) < 1e-6f, "all off = transparent");
    }

    for (int e = 0; e < NumEffects; ++e)
    {
        BeatRackProcessor p;
        setParam (p, pid (e, "on"), 1.0f);
        if (e == Scratch || e == Turntable) setParam (p, pid (e, "smooth"), 15.0f);
        if (e == Pitch) { p.curves.set (e, kLaneMain, 0, genericPresets()[0].main); }
        auto out = render (p, input, sr);
        float peak;
        const bool finite = allFinite (out, peak);
        const float diff = rmsDiff (out, input);
        const float jump = maxJump (out);
        std::cout << "  " << juce::String (effectInfo (e).name).paddedRight (' ', 10) << " peak " << juce::String (peak, 3)
                  << "  diff " << juce::String (diff, 4) << "  maxJump " << juce::String (jump, 3) << "\n";
        CHECK (finite, effectInfo (e).name << " produces non-finite samples");
        CHECK (peak < 4.0f, effectInfo (e).name << " peak too high");
        CHECK (diff > 1e-3f, effectInfo (e).name << " has no audible effect");
        writeWav (out, sr, outDir.getChildFile (juce::String (e + 1).paddedLeft ('0', 2) + "_" + effectInfo (e).key + ".wav"));
    }

    // Détection de clics : sinus pur 220 Hz, on mesure la dérivée seconde max (un sinus propre ~ 0.0008)
    {
        juce::AudioBuffer<float> sine (2, (int) (sr * 8.0));
        for (int i = 0; i < sine.getNumSamples(); ++i)
            for (int c = 0; c < 2; ++c) sine.setSample (c, i, 0.4f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * i / sr));
        for (int e : { (int) Volume, (int) Stutter, (int) Reverse, (int) Turntable, (int) Scratch, (int) Pitch, (int) Pan })
            for (int pat : { 0, 1, 2, 3, 4, 5 })
            {
                BeatRackProcessor p;
                setParam (p, pid (e, "on"), 1.0f);
                setParam (p, pid (e, "pattern"), (float) (pat + 1));
                auto out = render (p, sine, sr);
                float m = 0.0f; int at = 0;
                for (int c = 0; c < 2; ++c)
                    for (int i = 2; i < out.getNumSamples(); ++i)
                    {
                        const float d = std::abs (out.getSample (c, i) - 2.0f * out.getSample (c, i - 1) + out.getSample (c, i - 2));
                        if (d > m) { m = d; at = i; }
                    }
                std::cout << "  click " << juce::String (effectInfo (e).name).paddedRight (' ', 10) << " p" << pat + 1
                          << "  " << juce::String (m, 4) << " @ " << juce::String (at / sr, 3) << "s\n";
            }
    }

    // Tous les effets ensemble, avec le temps CPU
    {
        BeatRackProcessor p;
        for (int e = 0; e < NumEffects; ++e) setParam (p, pid (e, "on"), 1.0f);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto out = render (p, input, sr);
        const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
        float peak;
        CHECK (allFinite (out, peak), "all effects: non finite");
        std::cout << "  ALL ON: peak " << peak << ", " << juce::String (ms, 1) << " ms pour 8 s d'audio ("
                  << juce::String (ms / 80.0, 2) << " % CPU d'un coeur)\n";
    }
}

static void testMidi (const juce::File& outDir)
{
    std::cout << "MIDI\n";
    const double sr = 48000.0;
    auto input = makeInput (sr, 8.0);
    BeatRackProcessor p;
    // Stutter en trigger MIDI : note E (Stutter) octave pattern 3 = 24 + 2*12 + 4 = 52
    setParam (p, pid (Stutter, "on"), 1.0f);
    setParam (p, pid (Stutter, "trigger"), 1.0f);
    setParam (p, pid (Stutter, "mode"), 1.0f); // Trig
    p.curves.set (Stutter, kLaneMain, 2, Curve::flat (1.0f));
    const int noteOn = (int) (sr * 2.0), noteOff = (int) (sr * 3.0);
    auto out = render (p, input, sr, [&] (juce::MidiBuffer& m, int start, int len) {
        if (noteOn >= start && noteOn < start + len) m.addEvent (juce::MidiMessage::noteOn (1, 52, (juce::uint8) 100), noteOn - start);
        if (noteOff >= start && noteOff < start + len) m.addEvent (juce::MidiMessage::noteOff (1, 52), noteOff - start);
    });
    CHECK (p.getCurrentPattern (Stutter) == 2, "MIDI note selects pattern 3 (got " << p.getCurrentPattern (Stutter) + 1 << ")");
    int fxId, pat;
    noteToEffect (121, fxId, pat);
    CHECK (fxId == Trans && pat == 1, "C#8 = Trans pattern 2");
    noteToEffect (14, fxId, pat);
    CHECK (fxId == Time && pat == 2, "D-1 = Time pattern 3");
    noteToEffect (55, fxId, pat);
    CHECK (fxId == Reverse && pat == 2, "G2 = Reverse pattern 3");

    // Avant la note : transparent. Pendant : différent.
    juce::AudioBuffer<float> a (2, noteOn - 1000), b (2, noteOn - 1000);
    for (int c = 0; c < 2; ++c) { a.copyFrom (c, 0, out, c, 0, a.getNumSamples()); b.copyFrom (c, 0, input, c, 0, b.getNumSamples()); }
    CHECK (rmsDiff (a, b) < 1e-6f, "MIDI gated effect is silent before the note");
    juce::AudioBuffer<float> c1 (2, 20000), c2 (2, 20000);
    for (int c = 0; c < 2; ++c) { c1.copyFrom (c, 0, out, c, noteOn + 20000, 20000); c2.copyFrom (c, 0, input, c, noteOn + 20000, 20000); }
    CHECK (rmsDiff (c1, c2) > 1e-3f, "MIDI gated effect active during the note");
    writeWav (out, sr, outDir.getChildFile ("20_midi_stutter.wav"));
}

static float sampleAt (const juce::AudioBuffer<float>& b, int i) { return b.getSample (0, i); }

static void testNewFeatures (const juce::File& outDir)
{
    std::cout << "Reverse / Trans / Turntable level / playhead\n";
    const double sr = 48000.0;
    // signal "unique" : chirp lent, pour retrouver d'où vient chaque échantillon
    juce::AudioBuffer<float> in (2, (int) (sr * 8.0));
    for (int i = 0; i < in.getNumSamples(); ++i)
    {
        const double t = i / sr;
        const float v = 0.4f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * (100.0 * t + 20.0 * t * t));
        in.setSample (0, i, v); in.setSample (1, i, v);
    }
    const int LA = (int) std::round (sr * kLookaheadSeconds);

    // Reverse sur place : preset "Last beat" -> le temps 4 de chaque mesure est joué à l'envers à sa place
    {
        BeatRackProcessor p;
        setParam (p, pid (Reverse, "on"), 1.0f);
        auto out = render (p, in, sr);
        CHECK (p.getLatencySamples() == LA, "in-place reverse reports latency (" << p.getLatencySamples() << ")");
        const int ts = (int) (sr * 1.5), te = (int) (sr * 2.0);   // 2e mesure... (mesure 1 = 0..2 s, temps 4 = 1.5..2 s)
        // la frontière peut tomber quelques échantillons plus tard (interpolation de la table de courbe)
        float err = 1.0f, errDry = 0.0f;
        for (int off = 0; off <= 40; ++off)
        {
            float e = 0.0f;
            for (int k = 1000; k < (te - ts) - 1000; k += 97)
                e = juce::jmax (e, std::abs (sampleAt (out, ts + off + k + LA) - sampleAt (in, te - 1 - k)));
            err = juce::jmin (err, e);
        }
        for (int k = 1000; k < (int) (sr * 1.4); k += 97)
            errDry = juce::jmax (errDry, std::abs (sampleAt (out, k + LA) - sampleAt (in, k)));
        CHECK (err < 1e-3f, "in-place reverse plays beat 4 backwards in place (err " << err << ")");
        CHECK (errDry < 1e-4f, "outside the region the signal is just delayed (err " << errDry << ")");
        writeWav (out, sr, outDir.getChildFile ("30_reverse_inplace.wav"));
    }
    // Reverse CDJ : pas de latence
    {
        BeatRackProcessor p;
        setParam (p, pid (Reverse, "on"), 1.0f);
        setParam (p, pid (Reverse, "revmode"), 1.0f);
        auto out = render (p, in, sr);
        CHECK (p.getLatencySamples() == 0, "CDJ reverse has no latency");
        // point d'enclenchement retardé par le lissage de la courbe (Smooth 2 ms) : on cherche l'alignement
        float err = 1.0f;
        for (int t0 = (int) (sr * 1.5); t0 < (int) (sr * 1.5) + 200; ++t0)
        {
            float e = 0.0f;
            for (int k = 1000; k < 20000; k += 97) e = juce::jmax (e, std::abs (sampleAt (out, t0 + k) - sampleAt (in, t0 - k)));
            err = juce::jmin (err, e);
        }
        CHECK (err < 2e-3f, "CDJ reverse mirrors around the engage point (err " << err << ")");
        writeWav (out, sr, outDir.getChildFile ("31_reverse_cdj.wav"));
    }
    // Trans : 1/8 (niveau 0.45), depth 100 % -> la 2e moitié de chaque croche est coupée
    {
        BeatRackProcessor p;
        setParam (p, pid (Trans, "on"), 1.0f);
        auto out = render (p, in, sr);
        const int eighth = (int) (sr * 0.25);
        double openE = 0, closedE = 0;
        for (int c = 4; c < 20; ++c)
            for (int k = 400; k < eighth / 2 - 400; ++k)
            {
                openE += std::pow (sampleAt (out, c * eighth + k), 2.0);
                closedE += std::pow (sampleAt (out, c * eighth + eighth / 2 + k), 2.0);
            }
        CHECK (openE > 1.0 && closedE < 1e-6, "trans chops 1/8 (open " << openE << ", closed " << closedE << ")");
        writeWav (out, sr, outDir.getChildFile ("32_trans.wav"));
    }
    // Turntable Level : -12 dB, tape stop -> 1re moitié intacte, 2e moitié atténuée
    {
        BeatRackProcessor p;
        setParam (p, pid (Turntable, "on"), 1.0f);
        setParam (p, pid (Turntable, "level"), -12.0f);
        auto out = render (p, in, sr);
        float err = 0.0f;
        for (int k = (int) (sr * 2.05); k < (int) (sr * 2.95); ++k) err = juce::jmax (err, std::abs (sampleAt (out, k) - sampleAt (in, k)));
        CHECK (err < 1e-3f, "turntable level leaves normal-speed parts untouched (err " << err << ")");
        double eIn = 0, eOut = 0;
        for (int k = (int) (sr * 3.1); k < (int) (sr * 3.5); ++k) { eIn += std::pow (sampleAt (in, k), 2.0); eOut += std::pow (sampleAt (out, k), 2.0); }
        CHECK (eOut < eIn * 0.1, "turntable level attenuates the slowed-down part");
    }
    // Scratch : énergie au-dessus de 8 kHz quasi nulle (anti-repliement + tone + max speed)
    {
        BeatRackProcessor p;
        setParam (p, pid (Scratch, "on"), 1.0f);
        juce::AudioBuffer<float> sine (2, (int) (sr * 4.0));
        for (int i = 0; i < sine.getNumSamples(); ++i)
            for (int c = 0; c < 2; ++c) sine.setSample (c, i, 0.4f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / sr));
        auto out = render (p, sine, sr);
        // énergie de la dérivée seconde, proxy des aigus
        double hf = 0, tot = 0;
        for (int i = 2; i < out.getNumSamples(); ++i)
        {
            const float d = out.getSample (0, i) - 2.0f * out.getSample (0, i - 1) + out.getSample (0, i - 2);
            hf += d * d; tot += out.getSample (0, i) * out.getSample (0, i);
        }
        std::cout << "  scratch HF ratio " << juce::String (hf / tot, 5) << "\n";
        CHECK (hf / tot < 0.05, "scratch is not harsh");
        writeWav (out, sr, outDir.getChildFile ("33_scratch_sine.wav"));
    }
    // Time : Repeat 1er temps -> les temps 2, 3, 4 rejouent le temps 1 ; Half speed ; Reverse
    {
        auto bestErr = [&] (const juce::AudioBuffer<float>& out, std::function<int (int)> srcOf, int from, int to) {
            float e = 0.0f;
            for (int t = from; t < to; t += 53) e = juce::jmax (e, std::abs (sampleAt (out, t) - sampleAt (in, srcOf (t))));
            return e;
        };
        const int beat = (int) (sr * 0.5), bar = 4 * beat;
        {
            BeatRackProcessor p;
            setParam (p, pid (Time, "on"), 1.0f);
            setParam (p, pid (Time, "pattern"), 2.0f);   // Repeat 1er temps
            auto out = render (p, in, sr);
            const float e = bestErr (out, [&] (int t) { return t - beat; }, bar + beat + 2000, bar + 2 * beat - 2000);
            const float e3 = bestErr (out, [&] (int t) { return t - 3 * beat; }, bar + 3 * beat + 2000, bar + 4 * beat - 2000);
            CHECK (e < 1e-3f && e3 < 1e-3f, "time repeat replays beat 1 (err " << e << ", " << e3 << ")");
            writeWav (out, sr, outDir.getChildFile ("34_time_repeat.wav"));
        }
        {
            BeatRackProcessor p;
            setParam (p, pid (Time, "on"), 1.0f);   // pattern 1 = Half speed
            auto out = render (p, in, sr);
            // à t (dans la 2e mesure), on entend la position bar + (t - bar) / 2
            const float e = bestErr (out, [&] (int t) { return bar + (t - bar) / 2; }, bar + 4000, 2 * bar - 4000);
            CHECK (e < 0.02f, "time half speed (err " << e << ")");
            writeWav (out, sr, outDir.getChildFile ("35_time_halfspeed.wav"));
        }
        {
            BeatRackProcessor p;
            setParam (p, pid (Time, "on"), 1.0f);
            setParam (p, pid (Time, "pattern"), 5.0f);   // Reverse dernier temps
            auto out = render (p, in, sr);
            const int t0 = bar + 3 * beat;
            float e = 1.0f, eLate = 1.0f;
            for (int d = -20; d < 300; ++d)   // miroir au sample près (le lissage décale le départ)
            {
                e = juce::jmin (e, bestErr (out, [&] (int t) { return 2 * t0 + d - t; }, t0 + 3000, t0 + beat - 3000));
                eLate = juce::jmin (eLate, bestErr (out, [&] (int t) { return 2 * t0 + d - t; }, t0 + 8000, t0 + beat - 3000));
            }
            writeWav (out, sr, outDir.getChildFile ("36_time_reverse.wav"));
            std::cout << "  time reverse err " << e << " (after 170 ms: " << eLate << ")\n";
            CHECK (e < 1e-3f, "time reverse plays backwards (err " << e << ")");
        }
        // pas de clic sur les presets
        juce::AudioBuffer<float> sine (2, (int) (sr * 6.0));
        for (int i = 0; i < sine.getNumSamples(); ++i)
            for (int c = 0; c < 2; ++c) sine.setSample (c, i, 0.4f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * i / sr));
        for (int pat = 1; pat <= 8; ++pat)
        {
            BeatRackProcessor p;
            setParam (p, pid (Time, "on"), 1.0f);
            setParam (p, pid (Time, "pattern"), (float) pat);
            auto out = render (p, sine, sr);
            float m = 0.0f;
            for (int i = 2; i < out.getNumSamples(); ++i)
                m = juce::jmax (m, std::abs (out.getSample (0, i) - 2.0f * out.getSample (0, i - 1) + out.getSample (0, i - 2)));
            std::cout << "  click Time p" << pat << "  " << juce::String (m, 4) << "\n";
            CHECK (m < 0.03f, "time pattern " << pat << " clicks");
        }
    }

    // Lecture arrêtée : la courbe ne défile pas, pas de tête de lecture
    {
        BeatRackProcessor p;
        setParam (p, pid (Volume, "on"), 1.0f);
        FakePlayHead stopped; stopped.playing = false; stopped.ppq = 3.3;
        p.setPlayHead (&stopped);
        p.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        p.processBlock (buf, midi);
        const float ph1 = p.meters[Volume].phase.load();
        for (int i = 0; i < 20; ++i) p.processBlock (buf, midi);
        CHECK (std::abs (p.meters[Volume].phase.load() - ph1) < 1e-6f, "phase frozen when stopped");
        CHECK (! p.meters[Volume].active.load(), "no playhead when stopped");
        p.setPlayHead (nullptr);
    }
}

static void testPresets (const juce::File& outDir)
{
    std::cout << "Presets\n";
    auto dir = outDir.getChildFile ("presets");
    dir.deleteRecursively();
    PresetManager::setRootDirOverride (dir);

    BeatRackProcessor p;
    PresetManager pm (p);
    auto fb = [&] { return p.apvts.getRawParameterValue (pid (Echo, "feedback"))->load(); };

    // --- Global ---
    setParam (p, pid (Echo, "on"), 1.0f);
    setParam (p, pid (Echo, "feedback"), 0.8f);
    auto custom = gateCurve (5, 0.3f);
    p.curves.set (Pan, kLaneMain, 2, custom);
    p.moveEffect (0, 5);
    const auto order = p.getOrder();
    CHECK (pm.saveGlobal ("Mon edit"), "save global");
    CHECK (PresetManager::globalDir().getChildFile ("Mon edit.brpreset").existsAsFile(), "global file written");

    auto list = pm.globalList();
    CHECK (pm.loadGlobal (list[0]), "load Init");
    CHECK (std::abs (fb() - 0.55f) < 1e-3f, "Init resets params");
    CHECK (p.curves.get (Pan, kLaneMain, 2).toString() != custom.toString(), "Init resets curves");

    list = pm.globalList();
    bool found = false;
    for (auto& e : list)
        if (! e.factory && e.name == "Mon edit") { found = true; pm.loadGlobal (e); }
    CHECK (found, "user global preset listed");
    CHECK (std::abs (fb() - 0.8f) < 1e-3f, "global preset restores params");
    CHECK (p.curves.get (Pan, kLaneMain, 2).toString() == custom.toString(), "global preset restores curves");
    CHECK (p.getOrder() == order, "global preset restores order");
    CHECK (pm.currentGlobal() == "Mon edit", "current global name");

    // tous les presets d'usine se chargent et sonnent
    for (auto& e : pm.globalList())
        if (e.factory)
        {
            pm.loadGlobal (e);
            auto in = makeInput (48000.0, 2.0);
            auto out = render (p, in, 48000.0);
            float peak;
            CHECK (allFinite (out, peak) && peak < 4.0f, "factory preset " << e.name << " renders");
        }

    // --- Effet ---
    setParam (p, pid (Stutter, "on"), 0.0f);
    setParam (p, pid (Stutter, "gate"), 0.4f);
    setParam (p, pid (Stutter, "rate"), (float) divisionIndex ("2 bars"));
    auto st = gateCurve (3, 0.7f);
    p.curves.set (Stutter, kLaneMain, 6, st);
    CHECK (pm.saveEffect (Stutter, "Mon stutter"), "save effect");
    auto fl = pm.effectList (Stutter);
    pm.loadEffect (Stutter, fl[0]);   // Défaut
    CHECK (std::abs (p.apvts.getRawParameterValue (pid (Stutter, "gate"))->load() - 1.0f) < 1e-3f, "effect default resets params");
    setParam (p, pid (Stutter, "on"), 1.0f);
    fl = pm.effectList (Stutter);
    CHECK (fl.size() == 2 && fl[1].name == "Mon stutter", "user effect preset listed");
    pm.loadEffect (Stutter, fl[1]);
    CHECK (std::abs (p.apvts.getRawParameterValue (pid (Stutter, "gate"))->load() - 0.4f) < 1e-3f, "effect preset restores params");
    CHECK ((int) p.apvts.getRawParameterValue (pid (Stutter, "rate"))->load() == divisionIndex ("2 bars"), "effect preset restores rate");
    CHECK (p.curves.get (Stutter, kLaneMain, 6).toString() == st.toString(), "effect preset restores curves");
    CHECK (p.apvts.getRawParameterValue (pid (Stutter, "on"))->load() > 0.5f, "effect preset keeps on/off");
    CHECK (pm.currentEffect (Stutter) == "Mon stutter", "current effect preset name");
    CHECK (! pm.loadEffect (Echo, fl[1]), "a stutter preset cannot load on echo");

    // les noms sont sauvés avec le projet
    juce::MemoryBlock mb;
    p.getStateInformation (mb);
    BeatRackProcessor q;
    q.setStateInformation (mb.getData(), (int) mb.getSize());
    CHECK (q.presetNames.fx[Stutter] == "Mon stutter", "preset names saved in project");

    // navigation
    PresetManager pm2 (q);
    q.presetNames.global = "Init";
    pm2.step (1);
    CHECK (q.presetNames.global == PresetManager::factoryGlobalNames()[1], "next preset");
    pm2.step (-1);
    CHECK (q.presetNames.global == "Init", "previous preset");

    PresetManager::setRootDirOverride ({});
}

static void testState()
{
    std::cout << "State\n";
    BeatRackProcessor a;
    setParam (a, pid (Echo, "feedback"), 0.8f);
    auto c = gateCurve (3, 0.3f);
    a.curves.set (Filter, kLaneMix, 5, c);
    a.moveEffect (0, 7);
    juce::MemoryBlock mb;
    a.getStateInformation (mb);

    BeatRackProcessor b;
    b.setStateInformation (mb.getData(), (int) mb.getSize());
    CHECK (std::abs (b.apvts.getRawParameterValue (pid (Echo, "feedback"))->load() - 0.8f) < 1e-3f, "param restored");
    CHECK (b.curves.get (Filter, kLaneMix, 5).toString() == c.toString(), "curve restored");
    CHECK (b.getOrder() == a.getOrder(), "order restored");
}

static void screenshots (const juce::File& dir)
{
    std::cout << "Screenshots -> " << dir.getFullPathName() << "\n";
    BeatRackProcessor p;
    p.prepareToPlay (48000.0, 512);
    for (int e = 0; e < NumEffects; ++e) if (e % 3 != 2) setParam (p, pid (e, "on"), 1.0f);
    // fait tourner un peu l'audio pour avoir une tête de lecture
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    for (int i = 0; i < 40; ++i) { buf.clear(); p.processBlock (buf, midi); }

    p.presetNames.global = "Echo out (fin de 4 mesures)";
    p.presetNames.fx[Echo] = "Mon echo dub";
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    // capture du MIDI map
    for (auto* c : ed->getChildren())
        if (auto* o = dynamic_cast<MidiMapOverlay*> (c))
        {
            o->setVisible (true);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::FileOutputStream os (dir.getChildFile ("ui_midimap.png"));
            os.setPosition (0); os.truncate();
            juce::PNGImageFormat().writeImageToStream (img, os);
            o->setVisible (false);
        }
    auto* editor = dynamic_cast<BeatRackEditor*> (ed.get());
    const int shots[][2] = { { Volume, 0 }, { Stutter, 0 }, { Turntable, 0 }, { Echo, 0 }, { Filter, 0 }, { Turntable, 1 },
                             { Scratch, 0 }, { Reverse, 0 }, { Trans, 0 }, { Time, 0 } };
    int n = 0;
    for (auto& s : shots)
    {
        editor->showEffect (s[0], s[1]);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        auto f = dir.getChildFile ("ui_" + juce::String (n++) + "_" + effectInfo (s[0]).key + (s[1] ? "_mix" : "") + ".png");
        f.deleteFile();
        juce::FileOutputStream os (f);
        png.writeImageToStream (img, os);
    }
}

// Charge le .vst3 compilé comme le ferait un hôte (Ableton) et le fait tourner.
static void hostTest (const juce::String& path, const juce::File& outDir)
{
    std::cout << "Host test: " << path << "\n";
    juce::VST3PluginFormat fmt;
    juce::OwnedArray<juce::PluginDescription> descs;
    fmt.findAllTypesForFile (descs, path);
    CHECK (descs.size() == 1, "VST3 found (" << descs.size() << ")");
    if (descs.isEmpty()) return;
    std::cout << "  " << descs[0]->name << " by " << descs[0]->manufacturerName << ", category " << descs[0]->category
              << ", ins " << descs[0]->numInputChannels << ", outs " << descs[0]->numOutputChannels << "\n";
    juce::String err;
    auto inst = fmt.createInstanceFromDescription (*descs[0], 48000.0, 512, err);
    CHECK (inst != nullptr, "instance: " << err);
    if (inst == nullptr) return;
    std::cout << "  params: " << inst->getParameters().size() << ", accepts MIDI: " << (int) inst->acceptsMidi() << "\n";
    CHECK (inst->acceptsMidi(), "accepts MIDI");

    // transport en lecture (sinon les courbes restent figées, comme dans Ableton à l'arrêt)
    FakePlayHead ph;
    inst->setPlayHead (&ph);
    inst->setPlayConfigDetails (2, 2, 48000.0, 512);
    inst->prepareToPlay (48000.0, 512);
    // allume le stutter + volume via les paramètres hôte
    for (auto* prm : inst->getParameters())
    {
        const auto name = prm->getName (64);
        if (name == "Stutter On" || name == "Volume On") prm->setValueNotifyingHost (1.0f);
    }
    auto input = makeInput (48000.0, 4.0);
    juce::AudioBuffer<float> out (input);
    juce::MidiBuffer midi;
    for (int start = 0; start + 512 <= out.getNumSamples(); start += 512)
    {
        juce::AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, start, 512);
        midi.clear();
        if (start == 48000 * 2) midi.addEvent (juce::MidiMessage::noteOn (1, 40, (juce::uint8) 100), 10);
        ph.ppq = start / 24000.0;
        inst->processBlock (view, midi);
    }
    float peak;
    CHECK (allFinite (out, peak), "host render finite");
    CHECK (rmsDiff (out, input) > 1e-3f, "host render processed");

    juce::MemoryBlock mb;
    inst->getStateInformation (mb);
    inst->setStateInformation (mb.getData(), (int) mb.getSize());
    std::cout << "  state size: " << (int) mb.getSize() << " bytes\n";

    if (auto* ed = inst->createEditorIfNeeded())
    {
        std::cout << "  editor: " << ed->getWidth() << "x" << ed->getHeight() << "\n";
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        auto f = outDir.getChildFile ("host_editor.png");
        f.deleteFile();
        juce::FileOutputStream os (f);
        png.writeImageToStream (img, os);
        delete ed;
    }
    else CHECK (false, "no editor");
    inst->releaseResources();
    inst->setPlayHead (nullptr);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::File outDir = juce::File::getCurrentWorkingDirectory().getChildFile ("test-output");
    if (argc > 1) outDir = juce::File (juce::String (argv[1]));
    outDir.createDirectory();

    testCurves();
    testState();
    testEffects (outDir);
    testMidi (outDir);
    testNewFeatures (outDir);
    testPresets (outDir);
    if (argc > 2 && juce::String (argv[2]) == "--screens") screenshots (outDir);
    if (argc > 3 && juce::String (argv[2]) == "--host") hostTest (juce::String (argv[3]), outDir);

    std::cout << (failures == 0 ? "ALL TESTS PASSED" : juce::String (failures) + " FAILURE(S)") << "\n";
    return failures == 0 ? 0 : 1;
}
