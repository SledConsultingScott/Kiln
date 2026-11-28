// Headless DSP / state test for Kiln. Build with -DKILN_BUILD_TESTS=ON and run ./KilnTest
#include "PluginProcessor.h"
#include <chrono>
#include <iostream>

using namespace kiln;

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { ++failures; std::cout << "  FAIL: " << msg << "\n"; } } while (0)

static void setP (KilnProcessor& p, const juce::String& id, float v) { p.setParamReal (id, v, false); }

static void prep (KilnProcessor& p, double sr, int block, int ch)
{
    p.setPlayConfigDetails (ch, ch, sr, block);
    p.prepareToPlay (sr, block);
}

static void run (KilnProcessor& p, juce::AudioBuffer<float>& b)
{
    juce::MidiBuffer m;
    p.processBlock (b, m);
}

static bool finiteAndBounded (const juce::AudioBuffer<float>& b, float limit)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float v = b.getSample (c, i);
            if (! std::isfinite (v) || std::fabs (v) > limit) return false;
        }
    return true;
}

static void fillNoiseSine (juce::AudioBuffer<float>& b, juce::Random& r, double sr, int offset)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample (c, i, 0.5f * std::sin (juce::MathConstants<double>::twoPi * 220.0 * (offset + i) / sr) + 0.3f * (r.nextFloat() * 2.0f - 1.0f));
}

static void testStyles()
{
    std::cout << "[styles x oversampling, extreme settings]\n";
    juce::Random rng (1);
    for (int os = 0; os < 4; ++os)
        for (int style = 0; style < kNumStyles; ++style)
        {
            KilnProcessor p;
            prep (p, 48000.0, 512, 2);
            setP (p, "num_bands", 3);
            setP (p, "oversampling", (float) os);
            for (int b = 0; b < 3; ++b)
            {
                setP (p, bandId (b, "style"), (float) style);
                setP (p, bandId (b, "drive"), 100.0f);
                setP (p, bandId (b, "fb"), 100.0f);
                setP (p, bandId (b, "dyn"), b == 0 ? 100.0f : -100.0f);
                setP (p, bandId (b, "lotone"), 100.0f);
                setP (p, bandId (b, "hitone"), 100.0f);
                setP (p, bandId (b, "fbfreq"), b == 0 ? 60.0f : 5000.0f);
                setP (p, bandId (b, "level"), 12.0f);
            }
            juce::AudioBuffer<float> buf (2, 512);
            bool ok = true;
            for (int blk = 0; blk < 120 && ok; ++blk)
            {
                fillNoiseSine (buf, rng, 48000.0, blk * 512);
                run (p, buf);
                ok = finiteAndBounded (buf, 200.0f);
            }
            CHECK (ok, "style " << style << " os " << os << " unstable");
        }
    std::cout << "  done\n";
}

static void testPresets()
{
    std::cout << "[presets at 44.1/48/96 kHz and mono]\n";
    juce::Random rng (2);
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (int ch : { 2, 1 })
        {
            KilnProcessor p;
            prep (p, sr, 480, ch);
            for (int prog = 0; prog < p.getNumPrograms(); ++prog)
            {
                p.setCurrentProgram (prog);
                juce::AudioBuffer<float> buf (ch, 480);
                bool ok = true;
                for (int blk = 0; blk < 40 && ok; ++blk)
                {
                    fillNoiseSine (buf, rng, sr, blk * 480);
                    run (p, buf);
                    ok = finiteAndBounded (buf, 50.0f);
                }
                CHECK (ok, "preset " << prog << " @" << sr << " ch" << ch);
            }
        }
    std::cout << "  done\n";
}

// Sine sweep through clean bands: magnitude must stay flat for 1..6 bands
static void testFlatSplit()
{
    std::cout << "[clean multiband flatness]\n";
    const double sr = 48000.0;
    for (int nb = 1; nb <= 6; ++nb)
    {
        KilnProcessor p;
        prep (p, sr, 480, 2);
        setP (p, "num_bands", (float) nb);
        setP (p, "oversampling", 0);
        const float splits[] { 80, 300, 1200, 4000, 10000 };
        for (int i = 0; i < 5; ++i) setP (p, splitId (i), splits[i]);
        for (int b = 0; b < 6; ++b) { setP (p, bandId (b, "style"), 0); setP (p, bandId (b, "drive"), 0); }
        float worst = 0.0f;
        for (double f : { 40.0, 100.0, 250.0, 500.0, 900.0, 1500.0, 3000.0, 6000.0, 12000.0 })
        {
            juce::AudioBuffer<float> buf (2, 480);
            double rmsIn = 0, rmsOut = 0;
            for (int blk = 0; blk < 60; ++blk)
            {
                for (int i = 0; i < 480; ++i)
                {
                    const float v = 0.25f * (float) std::sin (juce::MathConstants<double>::twoPi * f * (blk * 480 + i) / sr);
                    buf.setSample (0, i, v); buf.setSample (1, i, v);
                }
                run (p, buf);
                if (blk >= 40)
                    for (int i = 0; i < 480; ++i)
                    {
                        const double v = 0.25 * std::sin (juce::MathConstants<double>::twoPi * f * (blk * 480 + i) / sr);
                        rmsIn += v * v; rmsOut += (double) buf.getSample (0, i) * buf.getSample (0, i);
                    }
            }
            worst = juce::jmax (worst, std::fabs ((float) (10.0 * std::log10 (rmsOut / rmsIn))));
        }
        std::cout << "  " << nb << " band(s): worst deviation " << worst << " dB\n";
        CHECK (worst < 0.25f, nb << " bands not flat: " << worst << " dB");
    }
}

// Wet path (mix 100) must line up with the delayed dry path (mix 0) and with the reported latency
static void testLatency()
{
    std::cout << "[latency / dry-wet alignment]\n";
    const double sr = 48000.0;
    for (int os = 0; os < 4; ++os)
    {
        std::vector<float> in, wet, dry;
        juce::Random rng (9);
        // band-limited noise (below ~6 kHz) so fractional-delay interpolation error stays negligible
        const int total = 512 * 40;
        in.resize ((size_t) total);
        float lp1 = 0, lp2 = 0, lp3 = 0, lp4 = 0;
        for (auto& v : in)
        {
            const float n = rng.nextFloat() * 2.0f - 1.0f;
            lp1 += 0.45f * (n - lp1); lp2 += 0.45f * (lp1 - lp2); lp3 += 0.45f * (lp2 - lp3); lp4 += 0.45f * (lp3 - lp4);
            v = lp4 * 1.5f;
        }
        int reported = 0;
        for (int pass = 0; pass < 2; ++pass)
        {
            KilnProcessor p;
            prep (p, sr, 512, 2);
            setP (p, "oversampling", (float) os);
            setP (p, "num_bands", 1);
            setP (p, bandId (0, "style"), 0);
            setP (p, "mix", pass == 0 ? 100.0f : 0.0f);
            auto& out = pass == 0 ? wet : dry;
            out.resize ((size_t) total);
            juce::AudioBuffer<float> buf (2, 512);
            for (int blk = 0; blk < 40; ++blk)
            {
                for (int i = 0; i < 512; ++i) { buf.setSample (0, i, in[(size_t) (blk * 512 + i)]); buf.setSample (1, i, in[(size_t) (blk * 512 + i)]); }
                run (p, buf);
                if (blk == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (30);
                for (int i = 0; i < 512; ++i) out[(size_t) (blk * 512 + i)] = buf.getSample (0, i);
            }
            reported = p.getLatencySamples();
        }
        double num = 0, den = 0;
        for (int i = 4000; i < total; ++i) { const double d = (double) wet[(size_t) i] - dry[(size_t) i]; num += d * d; den += (double) dry[(size_t) i] * dry[(size_t) i]; }
        const double resDb = 10.0 * std::log10 (num / den + 1.0e-12);

        // find the lag at which the wet path best matches the input
        int bestLag = 0; double best = -1e9;
        for (int lag = 0; lag < 120; ++lag)
        {
            double c = 0;
            for (int i = 4000; i < total; ++i) c += (double) wet[(size_t) i] * in[(size_t) (i - lag)];
            if (c > best) { best = c; bestLag = lag; }
        }
        std::cout << "  os " << os << ": reported latency " << reported << ", wet lag " << bestLag << ", wet-vs-dry residual " << resDb << " dB\n";
        CHECK (std::abs (bestLag - reported) <= 1, "reported latency differs from real delay at os " << os);
        CHECK (resDb < -35.0, "dry/wet misaligned at os " << os << ": " << resDb << " dB");
    }
}

static void testState()
{
    std::cout << "[state, band add/remove]\n";
    KilnProcessor a;
    prep (a, 48000.0, 512, 2);
    setP (a, "num_bands", 3);
    setP (a, bandId (1, "solo"), 1.0f);
    setP (a, bandId (2, "mute"), 1.0f);
    setP (a, bandId (0, "bypass"), 1.0f);
    setP (a, bandId (1, "style"), 7.0f);
    setP (a, bandId (1, "drive"), 66.0f);
    setP (a, "split1", 150.0f);
    setP (a, "split2", 2000.0f);
    juce::MemoryBlock mb;
    a.getStateInformation (mb);

    KilnProcessor b;
    prep (b, 48000.0, 512, 2);
    b.setStateInformation (mb.getData(), (int) mb.getSize());
    CHECK (b.getNumBands() == 3, "num bands restored");
    CHECK (b.getParamReal (bandId (1, "solo")) > 0.5f, "solo restored");
    CHECK (b.getParamReal (bandId (2, "mute")) > 0.5f, "mute restored");
    CHECK (b.getParamReal (bandId (0, "bypass")) > 0.5f, "bypass restored");
    CHECK (b.getParamReal (bandId (0, "solo")) < 0.5f && b.getParamReal (bandId (1, "mute")) < 0.5f && b.getParamReal (bandId (2, "bypass")) < 0.5f, "no stray flags");
    CHECK ((int) b.getParamReal (bandId (1, "style")) == 7 && std::fabs (b.getParamReal (bandId (1, "drive")) - 66.0f) < 0.2f, "band 2 settings restored");

    // add a band at 600 Hz: new band index 1 copies band 1, old band 1 -> 2
    a.addBandAt (600.0f);
    CHECK (a.getNumBands() == 4, "band added");
    CHECK ((int) a.getParamReal (bandId (2, "style")) == 7 && (int) a.getParamReal (bandId (1, "style")) == 7, "band copied on split");
    CHECK (a.getParamReal (bandId (1, "solo")) > 0.5f && a.getParamReal (bandId (2, "solo")) < 0.5f && a.getParamReal (bandId (3, "mute")) > 0.5f, "flags stay with their bands, new band has none");
    float e[7];
    a.getBandEdges (e);
    CHECK (std::fabs (e[1] - 150.0f) < 1 && std::fabs (e[2] - 600.0f) < 1 && std::fabs (e[3] - 2000.0f) < 1, "edges 150/600/2000: " << e[1] << " " << e[2] << " " << e[3]);
    a.removeDivider (1);
    CHECK (a.getNumBands() == 3, "band removed");
    a.getBandEdges (e);
    CHECK (std::fabs (e[1] - 150.0f) < 1 && std::fabs (e[2] - 2000.0f) < 1, "edges after removal");
    a.removeBand (0);
    CHECK (a.getNumBands() == 2, "removeBand(0)");
    for (int i = 0; i < 8; ++i) a.addBandAt (200.0f * (float) (i + 2));
    CHECK (a.getNumBands() == 6, "capped at 6 bands");

    // modulation slots
    a.toggleModulation (targetIndexForParam (bandId (0, "drive")), 1);
    CHECK (a.findSlot (targetIndexForParam (bandId (0, "drive")), 1) == 0, "slot assigned");
    a.toggleModulation (targetIndexForParam (bandId (0, "drive")), 1);
    CHECK (a.findSlot (targetIndexForParam (bandId (0, "drive")), 1) < 0, "slot cleared");
    std::cout << "  done\n";
}

static void testModulation()
{
    std::cout << "[modulation]\n";
    KilnProcessor p;
    prep (p, 48000.0, 512, 2);
    setP (p, "lfo1_rate", 10.0f);
    const int t = targetIndexForParam (bandId (0, "drive"));
    p.toggleModulation (t, 1);
    setP (p, "slot1_amt", 80.0f);
    juce::AudioBuffer<float> buf (2, 512);
    juce::Random rng (3);
    float lo = 1, hi = 0;
    for (int blk = 0; blk < 100; ++blk)
    {
        fillNoiseSine (buf, rng, 48000.0, blk * 512);
        run (p, buf);
        const float m = p.getModulatedNorm (t);
        lo = juce::jmin (lo, m); hi = juce::jmax (hi, m);
    }
    std::cout << "  drive modulated between " << lo << " and " << hi << "\n";
    CHECK (hi - lo > 0.4f, "LFO did not move the drive");

    p.clearModulation (t);
    p.toggleModulation (t, 3);
    setP (p, "env1_src", 0);
    setP (p, "env1_rel", 20.0f);
    float lo2 = 1, hi2 = 0;
    for (int blk = 0; blk < 100; ++blk)
    {
        buf.clear();
        if (blk % 20 < 10) fillNoiseSine (buf, rng, 48000.0, blk * 512);
        run (p, buf);
        const float m = p.getModulatedNorm (t);
        lo2 = juce::jmin (lo2, m); hi2 = juce::jmax (hi2, m);
    }
    std::cout << "  envelope drive range " << lo2 << " .. " << hi2 << "\n";
    CHECK (hi2 - lo2 > 0.1f, "envelope follower did not move the drive");
}

static void testCpu()
{
    std::cout << "[cpu]\n";
    for (int os : { 0, 1, 2, 3 })
    {
        KilnProcessor p;
        prep (p, 48000.0, 512, 2);
        p.setCurrentProgram (10);
        setP (p, "num_bands", 6);
        setP (p, "oversampling", (float) os);
        for (int b = 0; b < 6; ++b) { setP (p, bandId (b, "style"), (float) (1 + b)); setP (p, bandId (b, "drive"), 60.0f); setP (p, bandId (b, "fb"), 30.0f); }
        juce::AudioBuffer<float> buf (2, 512);
        juce::Random rng (4);
        const int blocks = 600;
        const auto t0 = std::chrono::steady_clock::now();
        for (int blk = 0; blk < blocks; ++blk) { fillNoiseSine (buf, rng, 48000.0, blk * 512); run (p, buf); }
        const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        const double audio = blocks * 512.0 / 48000.0;
        std::cout << "  6 bands, os index " << os << ": " << (100.0 * sec / audio) << " % of one core\n";
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    testStyles();
    testPresets();
    testFlatSplit();
    testLatency();
    testState();
    testModulation();
    testCpu();
    std::cout << (failures == 0 ? "\nALL TESTS PASSED\n" : "\nFAILURES: ") ;
    if (failures) std::cout << failures << "\n";
    return failures == 0 ? 0 : 1;
}
