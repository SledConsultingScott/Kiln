#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <functional>
#include "Parameters.h"
#include "Dsp.h"

class KilnProcessor : public juce::AudioProcessor,
                      private juce::AsyncUpdater
{
public:
    KilnProcessor();
    ~KilnProcessor() override = default;

    // AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Kiln"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==========================================================================
    juce::AudioProcessorValueTreeState apvts;

    // Band editing (message thread)
    int getNumBands() const;
    void getBandEdges (float* edges /* numBands + 1 */) const;
    void addBandAt (float freqHz);
    void removeDivider (int dividerIndex);
    void removeBand (int band);
    void resetBand (int band);
    void setParamReal (const juce::String& id, float realValue, bool gesture = true);
    float getParamReal (const juce::String& id) const;

    // Modulation helpers (message thread)
    int findSlot (int target, int source) const;
    void toggleModulation (int target, int source);
    void clearModulation (int target);
    float getModulatedNorm (int target) const { return modDisplay[(size_t) target].load(); }
    float getLfoDisplay (int l) const { return lfoDisplay[(size_t) l].load(); }
    float getEnvDisplay (int e) const { return envDisplay[(size_t) e].load(); }

    kiln::SpectrumTap inTap, outTap;
    std::atomic<float> outPeak[2] { 0.0f, 0.0f };
    std::atomic<float> sampleRateAtomic { 44100.0f };
    float getLatencyMs() const { return (float) (getLatencySamples() * 1000.0 / juce::jmax (1.0, getSampleRate())); }

    static constexpr int numTargets = 1 + kiln::kMaxBands * 8 + 3 + (kiln::kMaxBands - 1);

private:
    void handleAsyncUpdate() override { setLatencySamples (pendingLatency.load()); }
    float eff (int target);
    void applyOversampling (int idx);

    int currentProgram = 0;

    // cached parameter pointers
    std::atomic<float>* pStyle[kiln::kMaxBands] {};
    std::atomic<float>* pSolo[kiln::kMaxBands] {};
    std::atomic<float>* pMute[kiln::kMaxBands] {};
    std::atomic<float>* pBypass[kiln::kMaxBands] {};
    std::atomic<float>* pNumBands = nullptr;
    std::atomic<float>* pOs = nullptr;
    std::atomic<float>* pAutoGain = nullptr;
    std::atomic<float>* pLfoRate[kiln::kNumLfo] {};
    std::atomic<float>* pLfoSync[kiln::kNumLfo] {};
    std::atomic<float>* pLfoDiv[kiln::kNumLfo] {};
    std::atomic<float>* pLfoShape[kiln::kNumLfo] {};
    std::atomic<float>* pEnvSrc[kiln::kNumEnv] {};
    std::atomic<float>* pEnvAtk[kiln::kNumEnv] {};
    std::atomic<float>* pEnvRel[kiln::kNumEnv] {};
    std::atomic<float>* pSlotSrc[kiln::kNumSlots] {};
    std::atomic<float>* pSlotDst[kiln::kNumSlots] {};
    std::atomic<float>* pSlotAmt[kiln::kNumSlots] {};
    std::array<std::atomic<float>*, numTargets> targetPtr {};
    std::array<juce::RangedAudioParameter*, numTargets> targetParam {};

    // modulation state (audio thread)
    std::array<float, numTargets> modAccum {};
    std::array<bool, numTargets> modUsed {};
    std::array<std::atomic<float>, numTargets> modDisplay;
    std::atomic<float> lfoDisplay[kiln::kNumLfo], envDisplay[kiln::kNumEnv];
    double lfoPhase[kiln::kNumLfo] {};
    float lfoValue[kiln::kNumLfo] {};
    float lfoHold[kiln::kNumLfo] {};
    float envValue[kiln::kNumEnv] {};
    float bandPeak[kiln::kMaxBands + 1] {};
    juce::Random rng;

    // dsp
    double fs = 44100.0;
    kiln::Splitter splitter;
    kiln::BandProcessor bands[kiln::kMaxBands];
    std::array<std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 3>, kiln::kMaxBands> oversamplers;
    float osLatency[4] {};
    int osIndex = 1;
    std::atomic<int> pendingLatency { 0 };
    juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::Lagrange3rd> dryDelay { 4096 };
    juce::AudioBuffer<float> chunkIn, chunkOut, chunkDry;
    float envPeakState[kiln::kNumEnv] {};
    double lastPhase[kiln::kNumLfo] {};
    juce::AudioBuffer<float> bandBuf[kiln::kMaxBands];
    float prevIn = 1.0f, prevOut = 1.0f, prevMix = 1.0f, agGain = 1.0f;
    float agIn = 0.0f, agOut = 0.0f;
    int lastNumBands = -1;
    float splitCache[kiln::kMaxBands] {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KilnProcessor)
};
