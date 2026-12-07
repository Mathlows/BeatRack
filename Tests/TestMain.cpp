// Banc de test hors-ligne : vérifie le DSP, l'état, les courbes, et fait des captures de l'UI.
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "Presets.h"
#include "UI/PluginEditor.h"
#include "PresetManager.h"
#include "Updater.h"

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


// Slot du premier effet de ce type (ajouté en fin de chaîne s'il n'existe pas encore)
static int slotOf (BeatRackProcessor& p, int type)
{
    for (int s : p.visibleSlots())
        if (p.getSlotType (s) == type) return s;
    const int s = p.addEffect (type);
    jassert (s >= 0);
    return s;
}
static void setFx (BeatRackProcessor& p, int type, const char* name, float value) { p.setSlotValue (slotOf (p, type), name, value); }
static float getFx (BeatRackProcessor& p, int type, const char* name) { return p.slotValue (slotOf (p, type), name); }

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

static void testUpdater()
{
    std::cout << "Updater\n";
    CHECK (isNewerVersion ("v0.6.1", "0.6.0"), "patch newer");
    CHECK (isNewerVersion ("1.0.0", "0.9.9"), "major newer");
    CHECK (isNewerVersion ("0.10.0", "0.9.0"), "numeric compare");
    CHECK (! isNewerVersion ("v0.6.0", "0.6.0"), "same version");
    CHECK (! isNewerVersion ("0.5.9", "0.6.0"), "older");
    CHECK (currentVersion() == BEATRACK_VERSION && currentVersion().matchesWildcard ("*.*.*", true), "version string " << currentVersion());
    const juce::String json = R"({"tag_name":"v0.7.0","html_url":"https://github.com/Mathlows/BeatRack/releases/tag/v0.7.0","body":"Notes",
        "assets":[{"name":"BeatRack-Windows.zip","browser_download_url":"https://x/win.zip"},
                  {"name":"BeatRack-macOS.zip","browser_download_url":"https://x/mac.zip"}]})";
    auto r = parseRelease (json, "macOS", "0.6.0");
    CHECK (r.ok && r.version == "0.7.0" && r.isNewer && r.assetUrl == "https://x/mac.zip" && r.notes == "Notes", "parse release (mac)");
    r = parseRelease (json, "Windows", "0.7.0");
    CHECK (r.ok && ! r.isNewer && r.assetName == "BeatRack-Windows.zip", "parse release (win, up to date)");
    r = parseRelease (R"({"message":"Not Found"})", "Windows", "0.6.0");
    CHECK (! r.ok && r.error == "Not Found", "parse error");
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
        setFx (p, e, "on", 1.0f);
        if (e == Scratch || e == Turntable) setFx (p, e, "smooth", 15.0f);
        if (e == Pitch) { p.curves.set (slotOf (p, e), kLaneMain, 0, genericPresets()[0].main); }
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
                setFx (p, e, "on", 1.0f);
                setFx (p, e, "pattern", (float) (pat + 1));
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
        for (int e : { Volume, Filter, Pan, Stutter, Scratch, Turntable, Reverse, Pitch, Echo, Reverb, Trans, Time }) setFx (p, e, "on", 1.0f);
        CHECK (p.addEffect (Crush) < 0, "13th effect refused");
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
    // Stutter en trigger MIDI : 2e onglet (après le Volume) = C#, pattern 3 = 24 + 2*12 + 1 = 49
    setFx (p, Stutter, "on", 1.0f);
    setFx (p, Stutter, "trigger", 1.0f);
    setFx (p, Stutter, "mode", 1.0f); // Trig
    p.curves.set (slotOf (p, Stutter), kLaneMain, 2, Curve::flat (1.0f));
    const int noteOn = (int) (sr * 2.0), noteOff = (int) (sr * 3.0);
    auto out = render (p, input, sr, [&] (juce::MidiBuffer& m, int start, int len) {
        if (noteOn >= start && noteOn < start + len) m.addEvent (juce::MidiMessage::noteOn (1, 49, (juce::uint8) 100), noteOn - start);
        if (noteOff >= start && noteOff < start + len) m.addEvent (juce::MidiMessage::noteOff (1, 49), noteOff - start);
    });
    CHECK (p.getCurrentPattern (slotOf (p, Stutter)) == 2, "MIDI note selects pattern 3 (got " << p.getCurrentPattern (slotOf (p, Stutter)) + 1 << ")");
    int pos, pat;
    noteToSlot (55, pos, pat);
    CHECK (pos == 7 && pat == 2, "G2 = 8e onglet, pattern 3");
    noteToSlot (13, pos, pat);
    CHECK (pos == 1 && pat == -1, "C#-1 = 2e onglet, relance sans pattern");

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
        setFx (p, Reverse, "on", 1.0f);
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
        setFx (p, Reverse, "on", 1.0f);
        setFx (p, Reverse, "revmode", 1.0f);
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
        setFx (p, Trans, "on", 1.0f);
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
        setFx (p, Turntable, "on", 1.0f);
        setFx (p, Turntable, "level", -12.0f);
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
        setFx (p, Scratch, "on", 1.0f);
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
            setFx (p, Time, "on", 1.0f);
            setFx (p, Time, "pattern", 2.0f);   // Repeat 1er temps
            auto out = render (p, in, sr);
            const float e = bestErr (out, [&] (int t) { return t - beat; }, bar + beat + 2000, bar + 2 * beat - 2000);
            const float e3 = bestErr (out, [&] (int t) { return t - 3 * beat; }, bar + 3 * beat + 2000, bar + 4 * beat - 2000);
            CHECK (e < 1e-3f && e3 < 1e-3f, "time repeat replays beat 1 (err " << e << ", " << e3 << ")");
            writeWav (out, sr, outDir.getChildFile ("34_time_repeat.wav"));
        }
        {
            BeatRackProcessor p;
            setFx (p, Time, "on", 1.0f);   // pattern 1 = Half speed
            auto out = render (p, in, sr);
            // à t (dans la 2e mesure), on entend la position bar + (t - bar) / 2
            const float e = bestErr (out, [&] (int t) { return bar + (t - bar) / 2; }, bar + 4000, 2 * bar - 4000);
            CHECK (e < 0.02f, "time half speed (err " << e << ")");
            writeWav (out, sr, outDir.getChildFile ("35_time_halfspeed.wav"));
        }
        {
            BeatRackProcessor p;
            setFx (p, Time, "on", 1.0f);
            setFx (p, Time, "pattern", 5.0f);   // Reverse dernier temps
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
            setFx (p, Time, "on", 1.0f);
            setFx (p, Time, "pattern", (float) pat);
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
        setFx (p, Volume, "on", 1.0f);
        FakePlayHead stopped; stopped.playing = false; stopped.ppq = 3.3;
        p.setPlayHead (&stopped);
        p.prepareToPlay (sr, 512);
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        p.processBlock (buf, midi);
        const auto vs = (size_t) slotOf (p, Volume);
        const float ph1 = p.meters[vs].phase.load();
        for (int i = 0; i < 20; ++i) p.processBlock (buf, midi);
        CHECK (std::abs (p.meters[vs].phase.load() - ph1) < 1e-6f, "phase frozen when stopped");
        CHECK (! p.meters[vs].active.load(), "no playhead when stopped");
        p.setPlayHead (nullptr);
    }
}

static void testSlotsFiltersScope (const juce::File& outDir)
{
    std::cout << "Slots / filtres / scope\n";
    const double sr = 48000.0;
    auto input = makeInput (sr, 4.0);

    // Deux fois le même effet avec des réglages différents = deux traitements distincts
    {
        BeatRackProcessor a, b, c;
        const int s1 = a.addEffect (Echo);
        a.setSlotValue (s1, "time", (float) divisionIndex ("1/4"));
        const int t1 = b.addEffect (Echo);
        b.setSlotValue (t1, "time", (float) divisionIndex ("1/4"));
        const int t2 = b.addEffect (Echo);
        b.setSlotValue (t2, "time", (float) divisionIndex ("1/16"));
        b.setSlotValue (t2, "feedback", 0.2f);
        CHECK (t1 != t2 && b.getSlotType (t2) == Echo, "two echoes");
        for (auto* p : { &a, &b }) for (int s : p->visibleSlots()) p->curves.set (s, kLaneMain, 0, Curve::flat (1.0f));
        auto oa = render (a, input, sr), ob = render (b, input, sr);
        float peak;
        CHECK (allFinite (ob, peak) && peak < 4.0f, "double echo finite");
        CHECK (rmsDiff (oa, ob) > 1e-3f, "second echo is processed on top of the first");
        writeWav (ob, sr, outDir.getChildFile ("40_double_echo.wav"));
        juce::ignoreUnused (c);
    }

    // Filtres : chaque type est stable, audible et différent des autres
    {
        std::vector<juce::AudioBuffer<float>> outs;
        const char* names[] = { "lp", "hp", "bp", "notch", "lp24", "hp24", "combplus", "combminus", "flanger", "phaser" };
        for (int t = 0; t < NumFilterTypes; ++t)
        {
            BeatRackProcessor p;
            const int f = p.addEffect (Filter);
            p.setSlotValue (f, "type", (float) t);
            p.setSlotValue (f, "reso", 0.6f);
            p.curves.set (f, kLaneMain, 0, genericPresets()[0].main);   // balayage sinus
            auto out = render (p, input, sr);
            float peak;
            const bool fin = allFinite (out, peak);
            const float d = rmsDiff (out, input);
            std::cout << "  filter " << juce::String (names[t]).paddedRight (' ', 10) << " peak " << juce::String (peak, 3) << "  diff " << juce::String (d, 4) << "\n";
            CHECK (fin && peak < 3.0f, "filter " << names[t] << " stable");
            CHECK (d > 1e-3f, "filter " << names[t] << " audible");
            writeWav (out, sr, outDir.getChildFile ("41_filter_" + juce::String (names[t]) + ".wav"));
            outs.push_back (out);
        }
        for (size_t i = 0; i < outs.size(); ++i)
            for (size_t j = i + 1; j < outs.size(); ++j)
                CHECK (rmsDiff (outs[i], outs[j]) > 1e-3f, "filter types " << i << " and " << j << " differ");
    }

    // Oscilloscope : le Volume (gate) donne une sortie plus faible que l'entrée sur une partie du cycle
    {
        BeatRackProcessor p;
        const int v = p.visibleSlots()[0];
        p.setSlotValue (v, "on", 1.0f);
        p.curves.set (v, kLaneMain, 0, Curve::fromList ({ { 0, 1, 0 }, { 0.5f, 1, 0 }, { 0.5f, 0, 0 }, { 1, 0, 0 } }));
        p.uiSlot = v;
        render (p, input, sr);
        float inFirst = 0, outFirst = 0, inSecond = 0, outSecond = 0;
        for (int i = 4; i < BeatRackProcessor::kScopeBins / 2 - 4; ++i)
        {
            inFirst += p.scope.in[(size_t) i].load(); outFirst += p.scope.out[(size_t) i].load();
            inSecond += p.scope.in[(size_t) (i + BeatRackProcessor::kScopeBins / 2)].load();
            outSecond += p.scope.out[(size_t) (i + BeatRackProcessor::kScopeBins / 2)].load();
        }
        CHECK (p.scope.slot.load() == v && inFirst > 1.0f, "scope captures the input (" << inFirst << ")");
        CHECK (std::abs (outFirst - inFirst) < inFirst * 0.05f, "scope: open half unchanged");
        CHECK (outSecond < inSecond * 0.05f, "scope: gated half is silent (" << outSecond << " / " << inSecond << ")");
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
    auto fb = [&] { return getFx (p, Echo, "feedback"); };

    // --- Global ---
    setFx (p, Echo, "feedback", 0.8f);
    const int panSlot = slotOf (p, Pan);
    auto custom = gateCurve (5, 0.3f);
    p.curves.set (panSlot, kLaneMain, 2, custom);
    p.moveSlot (2, 0);
    const auto order = p.visibleSlots();
    CHECK (order.size() == 3 && p.getSlotType (order[0]) == Pan, "move slot");
    CHECK (pm.saveGlobal ("Mon edit"), "save global");
    CHECK (PresetManager::globalDir().getChildFile ("Mon edit.brpreset").existsAsFile(), "global file written");

    auto list = pm.globalList();
    CHECK (pm.loadGlobal (list[0]), "load Init");
    CHECK (p.visibleSlots().size() == 1 && p.getSlotType (p.visibleSlots()[0]) == Volume, "Init = Volume seul");
    CHECK (p.curves.get (panSlot, kLaneMain, 2).toString() != custom.toString(), "Init resets curves");

    list = pm.globalList();
    bool found = false;
    for (auto& e : list)
        if (! e.factory && e.name == "Mon edit") { found = true; pm.loadGlobal (e); }
    CHECK (found, "user global preset listed");
    CHECK (std::abs (fb() - 0.8f) < 1e-3f, "global preset restores params");
    CHECK (p.curves.get (panSlot, kLaneMain, 2).toString() == custom.toString(), "global preset restores curves");
    CHECK (p.visibleSlots() == order, "global preset restores chain");
    CHECK (pm.currentGlobal() == "Mon edit", "current global name");

    // tous les presets d'usine se chargent et sonnent
    for (auto& e : pm.globalList())
        if (e.factory)
        {
            pm.loadGlobal (e);
            auto in = makeInput (48000.0, 8.0);
            auto out = render (p, in, 48000.0);
            float peak;
            CHECK (allFinite (out, peak) && peak < 4.0f, "factory preset " << e.name << " renders");
            CHECK (e.factoryIndex == 0 || rmsDiff (out, in) > 1e-4f || e.factoryIndex == 5, "factory preset " << e.name << " is audible");
        }

    // --- Effet ---
    pm.loadGlobal (pm.globalList()[0]);
    const int ss = slotOf (p, Stutter);
    setFx (p, Stutter, "on", 0.0f);
    setFx (p, Stutter, "gate", 0.4f);
    setFx (p, Stutter, "rate", (float) divisionIndex ("2 bars"));
    auto st = gateCurve (3, 0.7f);
    p.curves.set (ss, kLaneMain, 6, st);
    CHECK (pm.saveEffect (ss, "Mon stutter"), "save effect");
    auto fl = pm.effectList (ss);
    pm.loadEffect (ss, fl[0]);   // Défaut
    CHECK (std::abs (getFx (p, Stutter, "gate") - 1.0f) < 1e-3f, "effect default resets params");
    setFx (p, Stutter, "on", 1.0f);
    fl = pm.effectList (ss);
    CHECK (fl.size() == 2 && fl[1].name == "Mon stutter", "user effect preset listed");
    pm.loadEffect (ss, fl[1]);
    CHECK (std::abs (getFx (p, Stutter, "gate") - 0.4f) < 1e-3f, "effect preset restores params");
    CHECK ((int) getFx (p, Stutter, "rate") == divisionIndex ("2 bars"), "effect preset restores rate");
    CHECK (p.curves.get (ss, kLaneMain, 6).toString() == st.toString(), "effect preset restores curves");
    CHECK (getFx (p, Stutter, "on") > 0.5f, "effect preset keeps on/off");
    CHECK (pm.currentEffect (ss) == "Mon stutter", "current effect preset name");
    CHECK (! pm.loadEffect (slotOf (p, Echo), fl[1]), "a stutter preset cannot load on echo");

    // un 2e Stutter peut charger le même preset
    const int ss2 = p.addEffect (Stutter);
    CHECK (ss2 >= 0 && pm.loadEffect (ss2, fl[1]), "preset loads on a second stutter");
    CHECK (std::abs (p.slotValue (ss2, "gate") - 0.4f) < 1e-3f, "second stutter gets the preset");
    const int Stutter = ss;   // pour la suite (noms sauvés)
    // les noms sont sauvés avec le projet
    juce::MemoryBlock mb;
    p.getStateInformation (mb);
    BeatRackProcessor q;
    q.setStateInformation (mb.getData(), (int) mb.getSize());
    CHECK (q.presetNames.fx[(size_t) Stutter] == "Mon stutter", "preset names saved in project");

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
    setFx (a, Echo, "feedback", 0.8f);
    const int f = slotOf (a, Filter);
    const int st2 = a.addEffect (Stutter);
    const int st3 = a.duplicateSlot (st2);
    a.setSlotValue (st3, "gate", 0.3f);
    auto c = gateCurve (3, 0.3f);
    a.curves.set (f, kLaneMix, 5, c);
    a.moveSlot (3, 0);
    juce::MemoryBlock mb;
    a.getStateInformation (mb);

    BeatRackProcessor b;
    b.setStateInformation (mb.getData(), (int) mb.getSize());
    CHECK (std::abs (getFx (b, Echo, "feedback") - 0.8f) < 1e-3f, "param restored");
    CHECK (b.curves.get (f, kLaneMix, 5).toString() == c.toString(), "curve restored");
    CHECK (b.visibleSlots() == a.visibleSlots(), "chain restored");
    CHECK (b.getSlotType (st3) == Stutter && std::abs (b.slotValue (st3, "gate") - 0.3f) < 1e-3f, "duplicate restored with its own params");
    CHECK (std::abs (b.slotValue (st2, "gate") - 1.0f) < 1e-3f, "original keeps its params");

    // retirer / limites
    const auto before = b.visibleSlots().size();
    b.removeSlot (st2);
    CHECK (b.visibleSlots().size() == before - 1 && b.getSlotType (st2) == kNoEffect, "remove slot");
    BeatRackProcessor one;
    one.removeSlot (one.visibleSlots()[0]);
    CHECK (one.visibleSlots().size() == 1, "the last effect cannot be removed");

    // Projet de l'ancienne version (onglets fixes) : les effets allumés deviennent des slots
    {
        auto xml = juce::parseXML (R"(<BEATRACK order="volume,filter,pan,width,echo,stutter" uiEffect="4">
            <PARAM id="out" value="-3"/>
            <PARAM id="stutter_on" value="1"/><PARAM id="stutter_gate" value="0.4"/><PARAM id="stutter_pattern" value="3"/>
            <PARAM id="echo_on" value="1"/><PARAM id="echo_feedback" value="0.7"/>
            <PARAM id="volume_on" value="0"/>
            <CURVES><C fx="stutter" lane="0" pattern="2" pts="0,0.25,0;1,0.25,0;"/><C fx="volume" lane="0" pattern="0" pts="0,0,0;1,0,0;"/></CURVES>
            </BEATRACK>)");
        BeatRackProcessor m;
        m.applyStateTree (juce::ValueTree::fromXml (*xml), true);
        const auto v = m.visibleSlots();
        CHECK (v.size() == 2 && m.getSlotType (v[0]) == Echo && m.getSlotType (v[1]) == Stutter, "legacy: echo then stutter");
        if (v.size() == 2)
        {
            CHECK (std::abs (m.slotValue (v[1], "gate") - 0.4f) < 1e-3f && (int) m.slotValue (v[1], "pattern") == 3, "legacy params");
            CHECK (std::abs (m.slotValue (v[0], "feedback") - 0.7f) < 1e-3f && m.slotValue (v[0], "on") > 0.5f, "legacy echo");
            CHECK (std::abs (m.curves.get (v[1], kLaneMain, 2).eval (0.5f) - 0.25f) < 1e-3f, "legacy curve");
            CHECK (m.uiSlot.load() == v[1], "legacy selected tab (stutter)");
        }
        CHECK (std::abs (m.apvts.getRawParameterValue ("out")->load() + 3.0f) < 1e-3f, "legacy out gain");
    }
}

static void screenshots (const juce::File& dir)
{
    std::cout << "Screenshots -> " << dir.getFullPathName() << "\n";
    BeatRackProcessor p;
    p.prepareToPlay (48000.0, 512);
    setFx (p, Volume, "on", 1.0f);
    for (int e : { Filter, Stutter, Turntable, Echo, Scratch, Reverse, Trans, Time }) slotOf (p, e);
    const int st2 = p.duplicateSlot (slotOf (p, Stutter));
    setFx (p, Reverse, "on", 0.0f);
    setFx (p, Filter, "type", (float) FltFlanger);
    p.setSlotValue (st2, "slice", (float) divisionIndex ("1/8"));
    // fait tourner un peu l'audio (signal réel) pour avoir la tête de lecture et l'oscilloscope
    auto in = makeInput (48000.0, 4.0);
    FakePlayHead ph;
    p.setPlayHead (&ph);
    juce::MidiBuffer midi;
    auto run = [&] {
        for (int start = 0; start + 512 <= in.getNumSamples(); start += 512)
        {
            juce::AudioBuffer<float> buf (2, 512);
            for (int c = 0; c < 2; ++c) buf.copyFrom (c, 0, in, c, start, 512);
            ph.ppq = start / 24000.0 + 1e-3;
            p.processBlock (buf, midi);
        }
    };

    p.presetNames.global = "Echo out (fin de 4 mesures)";
    p.presetNames.fx[(size_t) slotOf (p, Echo)] = "Mon echo dub";
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    // capture du MIDI map
    for (auto* c : ed->getChildren())
        if (auto* o = dynamic_cast<MidiMapOverlay*> (c))
        {
            o->setVisible (true);
            o->toFront (false);
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::FileOutputStream os (dir.getChildFile ("ui_midimap.png"));
            os.setPosition (0); os.truncate();
            juce::PNGImageFormat().writeImageToStream (img, os);
            o->setVisible (false);
        }
    auto* editor = dynamic_cast<BeatRackEditor*> (ed.get());
    const int shots[][2] = { { slotOf (p, Volume), 0 }, { slotOf (p, Stutter), 0 }, { slotOf (p, Turntable), 0 }, { slotOf (p, Echo), 0 },
                             { slotOf (p, Filter), 0 }, { slotOf (p, Turntable), 1 }, { slotOf (p, Scratch), 0 }, { slotOf (p, Reverse), 0 },
                             { slotOf (p, Trans), 0 }, { slotOf (p, Time), 0 }, { st2, 0 } };
    int n = 0;
    for (auto& s : shots)
    {
        editor->showEffect (s[0], s[1]);
        run();   // l'oscilloscope suit l'onglet affiché
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat png;
        auto f = dir.getChildFile ("ui_" + juce::String (n++) + "_" + effectInfo (p.getSlotType (s[0])).key + (s[1] ? "_mix" : "") + ".png");
        f.deleteFile();
        juce::FileOutputStream os (f);
        png.writeImageToStream (img, os);
    }
    p.setPlayHead (nullptr);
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
        if (name == "1 On") prm->setValueNotifyingHost (1.0f);   // le Volume de départ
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

// Ouvre l'éditeur dans une vraie fenêtre (pour piloter la souris depuis l'extérieur, ex. xdotool)
static void interactive (int seconds)
{
    BeatRackProcessor p;
    p.prepareToPlay (48000.0, 512);
    juce::DocumentWindow w ("BeatRack", juce::Colours::black, 0, true);
    w.setUsingNativeTitleBar (false);
    w.setTitleBarHeight (0);
    w.setContentNonOwned (p.createEditor(), true);
    w.setTopLeftPosition (0, 0);
    w.setVisible (true);
    juce::Timer::callAfterDelay (seconds * 1000, [] { juce::MessageManager::getInstance()->stopDispatchLoop(); });
    juce::MessageManager::getInstance()->runDispatchLoop();
    std::cout << "visible slots:";
    for (int s : p.visibleSlots()) std::cout << " " << p.slotName (s);
    std::cout << "\n";
    delete w.getContentComponent();
}

int main (int argc, char** argv)
{
    if (argc > 2 && juce::String (argv[1]) == "--interactive")
    {
        juce::ScopedJuceInitialiser_GUI gui;
        interactive (juce::String (argv[2]).getIntValue());
        return 0;
    }
    juce::ScopedJuceInitialiser_GUI gui;
    juce::File outDir = juce::File::getCurrentWorkingDirectory().getChildFile ("test-output");
    if (argc > 1) outDir = juce::File (juce::String (argv[1]));
    outDir.createDirectory();

    testUpdater();
    testCurves();
    testState();
    testEffects (outDir);
    testMidi (outDir);
    testNewFeatures (outDir);
    testSlotsFiltersScope (outDir);
    testPresets (outDir);
    if (argc > 2 && juce::String (argv[2]) == "--screens") screenshots (outDir);
    if (argc > 3 && juce::String (argv[2]) == "--host") hostTest (juce::String (argv[3]), outDir);

    std::cout << (failures == 0 ? "ALL TESTS PASSED" : juce::String (failures) + " FAILURE(S)") << "\n";
    return failures == 0 ? 0 : 1;
}
