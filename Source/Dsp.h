#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include "Parameters.h"

namespace kiln
{
//==============================================================================
// Saturation curves (zero in -> zero out, bounded for any input)
inline float fastTanh (float x)
{
    x = juce::jlimit (-3.0f, 3.0f, x);
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

inline float shapeSample (int style, float x, float crushLevels = 64.0f)
{
    switch (style)
    {
        default:
        case 0:  return x;                                                              // Clean
        case 1:  return fastTanh (x + 0.25f) - 0.2449f;                                 // Tube Warm (even harmonics)
        case 2:  return x >= 0.0f ? 1.0f - std::exp (-x)                               // Tube Crunch (asymmetric)
                                  : -0.7f * (1.0f - std::exp (x / 0.7f));
        case 3:  { const float u = x / (1.0f + std::fabs (x)); return u + 0.12f * u * u; } // Tube Soft
        case 4:  return 0.6366f * std::atan (1.6f * x);                                 // Tape Classic
        case 5:  { const float t = fastTanh (1.2f * x); return t - 0.2f * t * t * t; }  // Tape Hot
        case 6:  { const float u = 1.2f * x; const float t = u / std::sqrt (1.0f + u * u); return t - 0.1f * t * t * t; } // Transformer
        case 7:  { const float c = juce::jlimit (-1.0f, 1.0f, x); return 1.5f * (c - c * c * c / 3.0f); } // Console
        case 8:  return x >= 0.0f ? fastTanh (1.2f * x) : 0.8f * fastTanh (1.5f * x);   // Transistor
        case 9:  return x >= 0.0f ? x / (1.0f + x) : -0.25f * (1.0f - std::exp (x / 0.25f)); // Diode
        case 10: return fastTanh (3.0f * x + 0.35f) - 0.3364f;                          // Fuzz
        case 11: return juce::jlimit (-1.0f, 1.0f, x);                                  // Hard Clip
        case 12: { float m = x + 1.0f; m -= 4.0f * std::floor (m * 0.25f); return 1.0f - std::fabs (m - 2.0f); } // Foldback
        case 13: return 0.5f * fastTanh (x) + 0.5f * fastTanh (std::fabs (x));          // Rectify
        case 14: { const float c = juce::jlimit (-1.0f, 1.0f, x); return std::round (c * crushLevels) / crushLevels; } // Bit Crush
    }
}

inline float driveToGain (int style, float drive01)
{
    if (style == 0 || style == 14) return 1.0f;
    return std::pow (10.0f, drive01 * 36.0f / 20.0f);
}
inline float crushLevelsFor (float drive01) { return std::pow (2.0f, 13.0f - drive01 * 11.0f); }

// Level compensation: keeps the RMS of a -6 dBFS sine roughly constant as drive rises
inline float styleCompensation (int style, float drive01)
{
    if (style == 0 || style == 14) return 1.0f;
    const float g = driveToGain (style, drive01);
    double acc = 0.0;
    const int n = 24;
    for (int i = 0; i < n; ++i)
    {
        const float s = 0.5f * std::sin (juce::MathConstants<float>::pi * (float) i / (float) n);
        const float y = shapeSample (style, g * s) - shapeSample (style, 0.0f);
        acc += (double) y * y;
    }
    const float rms = (float) std::sqrt (acc / n);
    return juce::jlimit (0.25f, 2.0f, 0.3536f / juce::jmax (rms, 1.0e-4f));
}

//==============================================================================
struct Coef
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

    static Coef make (double b0, double b1, double b2, double a0, double a1, double a2)
    {
        return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 };
    }
    static Coef lowpass (double fs, double f, double q)
    {
        const double w = juce::MathConstants<double>::twoPi * f / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        return make ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    static Coef highpass (double fs, double f, double q)
    {
        const double w = juce::MathConstants<double>::twoPi * f / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        return make ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    static Coef allpass (double fs, double f, double q)
    {
        const double w = juce::MathConstants<double>::twoPi * f / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        return make (1 - al, -2 * c, 1 + al, 1 + al, -2 * c, 1 - al);
    }
    static Coef bandpass (double fs, double f, double q)
    {
        const double w = juce::MathConstants<double>::twoPi * f / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q);
        return make (al, 0, -al, 1 + al, -2 * c, 1 - al);
    }
    static Coef lowShelf (double fs, double f, double gainDb, double S = 0.8)
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = juce::MathConstants<double>::twoPi * f / fs;
        const double c = std::cos (w), al = std::sin (w) / 2.0 * std::sqrt ((A + 1 / A) * (1 / S - 1) + 2), t = 2 * std::sqrt (A) * al;
        return make (A * ((A + 1) - (A - 1) * c + t), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - t),
                     (A + 1) + (A - 1) * c + t, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - t);
    }
    static Coef highShelf (double fs, double f, double gainDb, double S = 0.8)
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = juce::MathConstants<double>::twoPi * f / fs;
        const double c = std::cos (w), al = std::sin (w) / 2.0 * std::sqrt ((A + 1 / A) * (1 / S - 1) + 2), t = 2 * std::sqrt (A) * al;
        return make (A * ((A + 1) + (A - 1) * c + t), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - t),
                     (A + 1) - (A - 1) * c + t, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - t);
    }
};

struct BiState
{
    double z1[2] { 0, 0 }, z2[2] { 0, 0 };
    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
};

inline double biquad (const Coef& c, BiState& s, int ch, double x)
{
    const double y = c.b0 * x + s.z1[ch];
    s.z1[ch] = c.b1 * x - c.a1 * y + s.z2[ch];
    s.z2[ch] = c.b2 * x - c.a2 * y;
    return y;
}

//==============================================================================
// Zero-latency Linkwitz-Riley (LR4) multiband splitter with allpass phase compensation.
// Band b = LP(split b) of what remains above split b-1, then run through the allpass of every higher split.
class Splitter
{
public:
    void prepare (double sampleRate) { fs = sampleRate; reset(); }

    void reset()
    {
        for (auto& s : lp) for (auto& x : s) x.reset();
        for (auto& s : hp) for (auto& x : s) x.reset();
        for (auto& r : ap) for (auto& x : r) x.reset();
    }

    void setSplits (int numBands, const float* freqs)
    {
        n = numBands;
        const double q = 0.70710678118;
        for (int j = 0; j < n - 1; ++j)
        {
            const double f = juce::jmin ((double) freqs[j], fs * 0.45);
            if (std::abs (f - lastF[j]) < 1.0e-6) continue;
            lastF[j] = f;
            lpC[j] = Coef::lowpass (fs, f, q);
            hpC[j] = Coef::highpass (fs, f, q);
            apC[j] = Coef::allpass (fs, f, q);
        }
    }

    // in: numCh x num samples, out: array of band pointers [band][ch]
    void process (const float* const* in, std::array<std::array<float*, 2>, kMaxBands>& bandOut, int numCh, int num)
    {
        for (int i = 0; i < num; ++i)
            for (int ch = 0; ch < numCh; ++ch)
            {
                double rem = in[ch][i];
                for (int j = 0; j < n - 1; ++j)
                {
                    double lo = biquad (lpC[j], lp[j][0], ch, rem);
                    lo = biquad (lpC[j], lp[j][1], ch, lo);
                    double hi = biquad (hpC[j], hp[j][0], ch, rem);
                    hi = biquad (hpC[j], hp[j][1], ch, hi);
                    // compensate: allpass of all higher splits
                    for (int k = j + 1; k < n - 1; ++k)
                        lo = biquad (apC[k], ap[j][k], ch, lo);
                    bandOut[j][ch][i] = (float) lo;
                    rem = hi;
                }
                bandOut[n - 1][ch][i] = (float) rem;
            }
    }

private:
    double fs = 44100.0;
    int n = 1;
    double lastF[kMaxBands] {};
    Coef lpC[kMaxBands], hpC[kMaxBands], apC[kMaxBands];
    BiState lp[kMaxBands][2], hp[kMaxBands][2], ap[kMaxBands][kMaxBands];
};

//==============================================================================
struct BandParams
{
    int style = 1;
    float drive = 0.3f;     // 0..1
    float dynamics = 0.0f;  // -1..1
    float feedback = 0.0f;  // 0..1
    float fbFreq = 800.0f;
    float lowTone = 0.0f;   // -1..1
    float highTone = 0.0f;  // -1..1
    float mix = 1.0f;       // 0..1
    float levelDb = 0.0f;
    float lowEdge = 20.0f, highEdge = 20000.0f;
    float gain = 1.0f;      // solo/mute gain 0..1
    bool bypass = false;
};

class BandProcessor
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        reset();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c)
        {
            env[c] = 0.0f; fbState[c] = 0.0f; dcX[c] = dcY[c] = 0.0f;
        }
        fbBs.reset(); loBs.reset(); hiBs.reset();
        dynDb = 0.0f;
        first = true;
    }

    // data: channels x n samples at the (possibly oversampled) rate, processed in place
    void process (float* const* data, int numCh, int n, int osFactor, const BandParams& p)
    {
        const double fsOs = fs * (double) osFactor;

        // targets for this chunk
        const int style = p.style;
        const float driveGainT = driveToGain (style, p.drive);
        if (style != cachedStyle || std::abs (p.drive - cachedDrive) > 1.0e-4f)
        {
            cachedStyle = style; cachedDrive = p.drive;
            compT = styleCompensation (style, p.drive);
        }
        const float mixT = p.bypass ? 0.0f : p.mix;
        const float levelT = std::pow (10.0f, p.levelDb / 20.0f) * p.gain;
        const float fbAmt = std::pow (p.feedback, 1.5f) * 2.5f;
        const float crush = crushLevelsFor (p.drive);

        if (first) { driveG0 = driveGainT; mix0 = mixT; level0 = levelT; comp0 = compT; first = false; }

        // filter coefficients (tone shelves relative to band edges, feedback band-pass)
        const float lowF = juce::jlimit (40.0f, 8000.0f, p.lowEdge * 2.0f);
        const float highF = juce::jlimit (lowF * 1.5f, 14000.0f, juce::jmax (p.highEdge * 0.5f, lowF * 1.5f));
        if (std::abs (p.lowTone - lastLo) > 1.0e-5f || std::abs (lowF - lastLoF) > 0.01f || osFactor != lastOs)
        {
            lastLo = p.lowTone; lastLoF = lowF; loC = Coef::lowShelf (fsOs, lowF, p.lowTone * 12.0);
        }
        if (std::abs (p.highTone - lastHi) > 1.0e-5f || std::abs (highF - lastHiF) > 0.01f || osFactor != lastOs)
        {
            lastHi = p.highTone; lastHiF = highF; hiC = Coef::highShelf (fsOs, highF, p.highTone * 12.0);
        }
        if (std::abs (p.fbFreq - lastFbF) > 0.01f || osFactor != lastOs)
        {
            lastFbF = p.fbFreq; fbC = Coef::bandpass (fsOs, juce::jmin ((double) p.fbFreq, fsOs * 0.45), 1.2);
        }
        lastOs = osFactor;
        const bool toneOn = std::abs (p.lowTone) > 1.0e-4f || std::abs (p.highTone) > 1.0e-4f;

        const float envAtk = 1.0f - std::exp (-1.0f / (0.001f * (float) fsOs));
        const float envRel = 1.0f - std::exp (-1.0f / (0.08f * (float) fsOs));
        const float dcR = 1.0f - 2.0f * juce::MathConstants<float>::pi * 8.0f / (float) fsOs;
        const float dynAmt = p.dynamics;
        const int dynStep = juce::jmax (4, osFactor * 2);

        auto run = [&] (auto&& shaper)
        {
            for (int i = 0; i < n; ++i)
            {
                const float t = (float) (i + 1) / (float) n;
                const float gD = driveG0 + (driveGainT - driveG0) * t;
                const float mx = mix0 + (mixT - mix0) * t;
                const float lv = level0 + (levelT - level0) * t;
                const float cp = comp0 + (compT - comp0) * t;

                if (dynAmt != 0.0f && (i % dynStep) == 0)
                {
                    float e = 0.0f;
                    for (int c = 0; c < numCh; ++c) e = juce::jmax (e, env[c]);
                    const float db = 20.0f * std::log10 (e + 1.0e-5f);
                    dynDb = juce::jlimit (-18.0f, 6.0f, dynAmt * (db + 18.0f) * 0.5f);
                    dynGain = std::pow (10.0f, dynDb / 20.0f);
                    dynRestore = std::pow (10.0f, -dynDb / 40.0f);
                }
                else if (dynAmt == 0.0f) { dynGain = 1.0f; dynRestore = 1.0f; }

                for (int c = 0; c < numCh; ++c)
                {
                    const float dry = data[c][i];
                    const float a = std::fabs (dry);
                    env[c] += (a > env[c] ? envAtk : envRel) * (a - env[c]);

                    const float s = dry * gD * dynGain;
                    const float loop = s + fbAmt * fbState[c];
                    float y = shaper (loop);
                    const float bp = (float) biquad (fbC, fbBs, c, (double) y);
                    fbState[c] = fastTanh (bp * 0.5f) * 2.0f;
                    y *= cp * dynRestore;

                    // DC blocker (not needed for the linear Clean style, which must stay bit-transparent)
                    if (style != 0)
                    {
                        const float yd = y - dcX[c] + dcR * dcY[c];
                        dcX[c] = y; dcY[c] = yd; y = yd;
                    }

                    if (toneOn)
                    {
                        y = (float) biquad (loC, loBs, c, (double) y);
                        y = (float) biquad (hiC, hiBs, c, (double) y);
                    }
                    y = juce::jlimit (-8.0f, 8.0f, y);
                    data[c][i] = (dry * (1.0f - mx) + y * mx) * lv;
                }
            }
        };

        switch (style)
        {
            case 0:  run ([] (float x) { return x; }); break;
            case 14: run ([crush] (float x) { return shapeSample (14, x, crush); }); break;
            case 1:  run ([] (float x) { return shapeSample (1, x); }); break;
            case 2:  run ([] (float x) { return shapeSample (2, x); }); break;
            case 3:  run ([] (float x) { return shapeSample (3, x); }); break;
            case 4:  run ([] (float x) { return shapeSample (4, x); }); break;
            case 5:  run ([] (float x) { return shapeSample (5, x); }); break;
            case 6:  run ([] (float x) { return shapeSample (6, x); }); break;
            case 7:  run ([] (float x) { return shapeSample (7, x); }); break;
            case 8:  run ([] (float x) { return shapeSample (8, x); }); break;
            case 9:  run ([] (float x) { return shapeSample (9, x); }); break;
            case 10: run ([] (float x) { return shapeSample (10, x); }); break;
            case 11: run ([] (float x) { return shapeSample (11, x); }); break;
            case 12: run ([] (float x) { return shapeSample (12, x); }); break;
            default: run ([] (float x) { return shapeSample (13, x); }); break;
        }

        driveG0 = driveGainT; mix0 = mixT; level0 = levelT; comp0 = compT;
    }

private:
    double fs = 44100.0;
    float env[2] {}, fbState[2] {}, dcX[2] {}, dcY[2] {};
    BiState fbBs, loBs, hiBs;
    Coef fbC, loC, hiC;
    float lastLo = 1e9f, lastHi = 1e9f, lastLoF = 0, lastHiF = 0, lastFbF = 0;
    int lastOs = -1;
    int cachedStyle = -1;
    float cachedDrive = -1.0f, compT = 1.0f;
    float driveG0 = 1.0f, mix0 = 1.0f, level0 = 1.0f, comp0 = 1.0f;
    float dynDb = 0.0f, dynGain = 1.0f, dynRestore = 1.0f;
    bool first = true;
};

//==============================================================================
struct SpectrumTap
{
    static constexpr int size = 16384;
    std::array<float, size> buf {};
    std::atomic<int> pos { 0 };

    void push (float x)
    {
        const int p = pos.load (std::memory_order_relaxed);
        buf[(size_t) (p & (size - 1))] = x;
        pos.store (p + 1, std::memory_order_release);
    }
    void copyLatest (float* dst, int n) const
    {
        const int p = pos.load (std::memory_order_acquire);
        for (int i = 0; i < n; ++i)
            dst[i] = buf[(size_t) ((p - n + i) & (size - 1))];
    }
};
} // namespace kiln
