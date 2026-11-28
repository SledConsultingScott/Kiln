#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <cmath>

namespace kiln
{
constexpr int kMaxBands = 6;
constexpr int kNumStyles = 15;
constexpr int kNumSlots = 8;
constexpr int kNumLfo = 2;
constexpr int kNumEnv = 2;
constexpr int kChunk = 32;

inline const juce::StringArray& styleNames()
{
    static const juce::StringArray s { "Clean", "Tube Warm", "Tube Crunch", "Tube Soft", "Tape Classic",
                                       "Tape Hot", "Transformer", "Console", "Transistor", "Diode",
                                       "Fuzz", "Hard Clip", "Foldback", "Rectify", "Bit Crush" };
    return s;
}

inline juce::String bandId (int band, const juce::String& name) { return "b" + juce::String (band + 1) + "_" + name; }
inline juce::String splitId (int i) { return "split" + juce::String (i + 1); }

// Per band continuous parameters that can be modulated
inline const juce::StringArray& bandModSuffixes()
{
    static const juce::StringArray s { "drive", "dyn", "fb", "fbfreq", "lotone", "hitone", "mix", "level" };
    return s;
}
inline const juce::StringArray& bandModLabels()
{
    static const juce::StringArray s { "Drive", "Dynamics", "Feedback", "FB Freq", "Low Tone", "High Tone", "Mix", "Level" };
    return s;
}

// Modulation targets: index 0 = none
inline const juce::StringArray& targetIds()
{
    static const juce::StringArray t = []
    {
        juce::StringArray a;
        a.add ("");
        for (int b = 0; b < kMaxBands; ++b)
            for (auto& s : bandModSuffixes()) a.add (bandId (b, s));
        a.add ("in_gain"); a.add ("out_gain"); a.add ("mix");
        for (int i = 0; i < kMaxBands - 1; ++i) a.add (splitId (i));
        return a;
    }();
    return t;
}
inline const juce::StringArray& targetNames()
{
    static const juce::StringArray t = []
    {
        juce::StringArray a;
        a.add ("None");
        for (int b = 0; b < kMaxBands; ++b)
            for (auto& s : bandModLabels()) a.add ("B" + juce::String (b + 1) + " " + s);
        a.add ("Input"); a.add ("Output"); a.add ("Global Mix");
        for (int i = 0; i < kMaxBands - 1; ++i) a.add ("Split " + juce::String (i + 1));
        return a;
    }();
    return t;
}
inline int targetIndexForParam (const juce::String& id) { return targetIds().indexOf (id); }

inline const juce::StringArray& lfoShapes() { static const juce::StringArray s { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Random" }; return s; }
inline const juce::StringArray& lfoDivisions()
{
    static const juce::StringArray s { "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16", "1/32", "1/4T", "1/8T", "1/16T", "1/4D", "1/8D", "1/16D" };
    return s;
}
inline double divisionBeats (int i) // length of one LFO cycle in quarter notes
{
    static const double v[] { 16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25, 0.125, 2.0 / 3.0, 1.0 / 3.0, 1.0 / 6.0, 1.5, 0.75, 0.375 };
    return v[juce::jlimit (0, 13, i)];
}
inline const juce::StringArray& modSources() { static const juce::StringArray s { "None", "LFO 1", "LFO 2", "Env 1", "Env 2" }; return s; }
inline const juce::StringArray& envSources() { static const juce::StringArray s { "Input", "Band 1", "Band 2", "Band 3", "Band 4", "Band 5", "Band 6" }; return s; }
inline const juce::StringArray& oversamplingNames() { static const juce::StringArray s { "Off", "2x", "4x", "8x" }; return s; }

inline juce::NormalisableRange<float> logRange (float lo, float hi)
{
    return { lo, hi,
             [] (float s, float e, float v) { return s * std::pow (e / s, v); },
             [] (float s, float e, float v) { return std::log (v / s) / std::log (e / s); },
             [] (float s, float e, float v) { return juce::jlimit (s, e, v); } };
}

inline void effectiveSplits (const float* raw, int numBands, float* out)
{
    float prev = 20.0f;
    for (int j = 0; j < numBands - 1; ++j)
    {
        float f = juce::jlimit (30.0f, 20000.0f, raw[j]);
        f = juce::jmax (f, prev * 1.12f);
        out[j] = juce::jmin (f, 20000.0f);
        prev = out[j];
    }
}

inline juce::String freqText (float v)
{
    return v >= 1000.0f ? juce::String (v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
}

// Boolean parameter that always snaps to exactly 0 or 1 (hosts and validators may send fractional values)
class SnapBool : public juce::RangedAudioParameter
{
public:
    SnapBool (const juce::ParameterID& id, const juce::String& name, bool defaultOn)
        : juce::RangedAudioParameter (id, name, juce::AudioProcessorParameterWithIDAttributes()),
          range (0.0f, 1.0f, 1.0f), defaultValue (defaultOn ? 1.0f : 0.0f), value (defaultValue) {}

    const juce::NormalisableRange<float>& getNormalisableRange() const override { return range; }
    float getValue() const override { return value.load(); }
    void setValue (float v) override { value.store (v >= 0.5f ? 1.0f : 0.0f); }
    float getDefaultValue() const override { return defaultValue; }
    int getNumSteps() const override { return 2; }
    bool isDiscrete() const override { return true; }
    bool isBoolean() const override { return true; }
    juce::String getText (float v, int) const override { return v >= 0.5f ? "On" : "Off"; }
    float getValueForText (const juce::String& t) const override
    {
        const auto s = t.trim().toLowerCase();
        return (s == "on" || s == "1" || s == "true" || s == "yes") ? 1.0f : 0.0f;
    }

private:
    juce::NormalisableRange<float> range;
    float defaultValue;
    std::atomic<float> value;
};

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto pct = [] (float v, int) { return String (roundToInt (v)) + "%"; };
    auto pctFromText = [] (const String& t) { return t.getFloatValue(); };
    auto dbText = [] (float v, int) { return String (v, 1) + " dB"; };
    auto freqTxt = [] (float v, int) { return freqText (v); };
    auto freqFrom = [] (const String& t)
    {
        auto x = t.getFloatValue();
        return t.containsIgnoreCase ("k") ? x * 1000.0f : x;
    };

    const float splitDefaults[] { 200.0f, 1000.0f, 3000.0f, 7000.0f, 12000.0f };

    for (int b = 0; b < kMaxBands; ++b)
    {
        const auto n = String ("Band ") + String (b + 1) + " ";
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { bandId (b, "style"), 1 }, n + "Style", styleNames(), 1));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "drive"), 1 }, n + "Drive", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 30.0f,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (pct).withValueFromStringFunction (pctFromText)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "dyn"), 1 }, n + "Dynamics", NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (pct).withValueFromStringFunction (pctFromText)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "fb"), 1 }, n + "Feedback", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (pct).withValueFromStringFunction (pctFromText)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "fbfreq"), 1 }, n + "Feedback Freq", logRange (20.0f, 20000.0f), 800.0f,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (freqTxt).withValueFromStringFunction (freqFrom)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "lotone"), 1 }, n + "Low Tone", NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (pct).withValueFromStringFunction (pctFromText)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "hitone"), 1 }, n + "High Tone", NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (pct).withValueFromStringFunction (pctFromText)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "mix"), 1 }, n + "Mix", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (pct).withValueFromStringFunction (pctFromText)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "level"), 1 }, n + "Level", NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (dbText)));
        layout.add (std::make_unique<SnapBool> (ParameterID { bandId (b, "solo"), 1 }, n + "Solo", false));
        layout.add (std::make_unique<SnapBool> (ParameterID { bandId (b, "mute"), 1 }, n + "Mute", false));
        layout.add (std::make_unique<SnapBool> (ParameterID { bandId (b, "bypass"), 1 }, n + "Bypass", false));
    }

    for (int i = 0; i < kMaxBands - 1; ++i)
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { splitId (i), 1 }, "Split " + String (i + 1), logRange (30.0f, 20000.0f), splitDefaults[i],
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (freqTxt).withValueFromStringFunction (freqFrom)));

    layout.add (std::make_unique<AudioParameterInt> (ParameterID { "num_bands", 1 }, "Number of Bands", 1, kMaxBands, 1));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "in_gain", 1 }, "Input", NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withStringFromValueFunction (dbText)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "out_gain", 1 }, "Output", NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f, AudioParameterFloatAttributes().withStringFromValueFunction (dbText)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (pct).withValueFromStringFunction (pctFromText)));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "oversampling", 1 }, "Oversampling", oversamplingNames(), 1));
    layout.add (std::make_unique<SnapBool> (ParameterID { "auto_gain", 1 }, "Auto Gain", false));

    for (int l = 0; l < kNumLfo; ++l)
    {
        const auto p = "lfo" + String (l + 1) + "_";
        const auto n = "LFO " + String (l + 1) + " ";
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "rate", 1 }, n + "Rate", logRange (0.02f, 20.0f), l == 0 ? 1.0f : 0.5f,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 2) + " Hz"; })));
        layout.add (std::make_unique<SnapBool> (ParameterID { p + "sync", 1 }, n + "Tempo Sync", false));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { p + "div", 1 }, n + "Division", lfoDivisions(), 4));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { p + "shape", 1 }, n + "Shape", lfoShapes(), 0));
    }
    for (int e = 0; e < kNumEnv; ++e)
    {
        const auto p = "env" + String (e + 1) + "_";
        const auto n = "Env " + String (e + 1) + " ";
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { p + "src", 1 }, n + "Source", envSources(), 0));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "atk", 1 }, n + "Attack", logRange (0.1f, 200.0f), 5.0f,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " ms"; })));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "rel", 1 }, n + "Release", logRange (5.0f, 2000.0f), 150.0f,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " ms"; })));
    }
    for (int s = 0; s < kNumSlots; ++s)
    {
        const auto p = "slot" + String (s + 1) + "_";
        const auto n = "Mod Slot " + String (s + 1) + " ";
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { p + "src", 1 }, n + "Source", modSources(), 0));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { p + "dst", 1 }, n + "Target", targetNames(), 0));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { p + "amt", 1 }, n + "Amount", NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 50.0f,
                                                           AudioParameterFloatAttributes().withStringFromValueFunction (pct).withValueFromStringFunction (pctFromText)));
    }
    return layout;
}
} // namespace kiln
