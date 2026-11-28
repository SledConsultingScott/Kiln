#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace kiln;

namespace
{
constexpr int kSplitBase = 1 + kMaxBands * 8 + 3;
constexpr int kTargetIn = 1 + kMaxBands * 8;
constexpr int kTargetOut = kTargetIn + 1;
constexpr int kTargetMix = kTargetIn + 2;
inline int bandTarget (int b, int k) { return 1 + b * 8 + k; }

const char* const kBandParamSuffixes[] { "style", "drive", "dyn", "fb", "fbfreq", "lotone", "hitone", "mix", "level", "solo", "mute", "bypass" };
constexpr int kNumBandParamSuffixes = 12;

const char* const kProgramNames[] { "Init", "Warm Glue", "Tube Warmth", "Low End Weight", "Parallel Crunch", "Drum Smash",
                                    "Fuzz Lead", "Bit Rust", "Foldback Fizz", "Wobble Drive", "Mastering Gloss" };
constexpr int kNumPrograms = 11;
}

//==============================================================================
KilnProcessor::KilnProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KILN", createLayout())
{
    auto raw = [this] (const juce::String& id)
    {
        auto* p = apvts.getRawParameterValue (id);
        jassert (p != nullptr);
        return p;
    };

    for (int b = 0; b < kMaxBands; ++b)
    {
        pStyle[b] = raw (bandId (b, "style"));
        pSolo[b] = raw (bandId (b, "solo"));
        pMute[b] = raw (bandId (b, "mute"));
        pBypass[b] = raw (bandId (b, "bypass"));
    }
    pNumBands = raw ("num_bands");
    pOs = raw ("oversampling");
    pAutoGain = raw ("auto_gain");
    for (int l = 0; l < kNumLfo; ++l)
    {
        const auto p = "lfo" + juce::String (l + 1) + "_";
        pLfoRate[l] = raw (p + "rate"); pLfoSync[l] = raw (p + "sync"); pLfoDiv[l] = raw (p + "div"); pLfoShape[l] = raw (p + "shape");
    }
    for (int e = 0; e < kNumEnv; ++e)
    {
        const auto p = "env" + juce::String (e + 1) + "_";
        pEnvSrc[e] = raw (p + "src"); pEnvAtk[e] = raw (p + "atk"); pEnvRel[e] = raw (p + "rel");
    }
    for (int s = 0; s < kNumSlots; ++s)
    {
        const auto p = "slot" + juce::String (s + 1) + "_";
        pSlotSrc[s] = raw (p + "src"); pSlotDst[s] = raw (p + "dst"); pSlotAmt[s] = raw (p + "amt");
    }
    for (int t = 1; t < numTargets; ++t)
    {
        targetPtr[(size_t) t] = raw (targetIds()[t]);
        targetParam[(size_t) t] = apvts.getParameter (targetIds()[t]);
    }
    for (auto& m : modDisplay) m.store (-1.0f);
    for (auto& l : lfoDisplay) l.store (0.0f);
    for (auto& e : envDisplay) e.store (0.0f);
    modAccum.fill (0.0f);
    modUsed.fill (false);
}

bool KilnProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto& o = l.getMainOutputChannelSet();
    return (o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono()) && o == l.getMainInputChannelSet();
}

void KilnProcessor::applyOversampling (int idx)
{
    osIndex = juce::jlimit (0, 3, idx);
    dryDelay.setDelay (osLatency[osIndex]);
    for (auto& band : oversamplers)
        for (auto& o : band)
            if (o != nullptr) o->reset();
    pendingLatency.store (juce::roundToInt (osLatency[osIndex]));
    triggerAsyncUpdate();
}

void KilnProcessor::prepareToPlay (double sampleRate, int)
{
    fs = sampleRate;
    sampleRateAtomic.store ((float) sampleRate);
    splitter.prepare (fs);
    chunkIn.setSize (2, kChunk); chunkOut.setSize (2, kChunk); chunkDry.setSize (2, kChunk);
    for (int b = 0; b < kMaxBands; ++b)
    {
        bands[b].prepare (fs);
        bandBuf[b].setSize (2, kChunk);
        for (int k = 0; k < 3; ++k)
        {
            oversamplers[(size_t) b][(size_t) k] = std::make_unique<juce::dsp::Oversampling<float>> (
                2, (size_t) (k + 1), juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, false);
            oversamplers[(size_t) b][(size_t) k]->initProcessing ((size_t) kChunk);
        }
    }
    osLatency[0] = 0.0f;
    for (int k = 0; k < 3; ++k) osLatency[k + 1] = oversamplers[0][(size_t) k]->getLatencyInSamples();

    juce::dsp::ProcessSpec spec { fs, (juce::uint32) kChunk, 2 };
    dryDelay.prepare (spec);
    dryDelay.reset();

    for (int l = 0; l < kNumLfo; ++l) { lfoPhase[l] = 0.0; lastPhase[l] = 0.0; lfoValue[l] = 0.0f; lfoHold[l] = 0.0f; }
    for (int e = 0; e < kNumEnv; ++e) { envPeakState[e] = 0.0f; envValue[e] = 0.0f; }
    prevIn = prevOut = prevMix = agGain = 1.0f;
    agIn = agOut = 0.0f;
    lastNumBands = -1;
    splitter.reset();
    for (auto& b : bands) b.reset();

    applyOversampling ((int) pOs->load());
    setLatencySamples (juce::roundToInt (osLatency[osIndex]));
}

float KilnProcessor::eff (int t)
{
    float v = targetPtr[(size_t) t]->load();
    if (modUsed[(size_t) t])
    {
        auto* p = targetParam[(size_t) t];
        const float n = juce::jlimit (0.0f, 1.0f, p->convertTo0to1 (v) + modAccum[(size_t) t]);
        modDisplay[(size_t) t].store (n);
        return p->convertFrom0to1 (n);
    }
    modDisplay[(size_t) t].store (-1.0f);
    return v;
}

//==============================================================================
void KilnProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin (2, buffer.getNumChannels());
    const int total = buffer.getNumSamples();
    if (numCh == 0 || total == 0) return;

    double bpm = 120.0, ppq = 0.0;
    bool playing = false, havePpq = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = juce::jmax (20.0, *b);
            if (auto q = pos->getPpqPosition()) { ppq = *q; havePpq = true; }
            playing = pos->getIsPlaying();
        }

    const int newOs = (int) pOs->load();
    if (newOs != osIndex) applyOversampling (newOs);
    const int osFactor = osIndex == 0 ? 1 : (1 << osIndex);

    const int nb = juce::jlimit (1, kMaxBands, (int) std::lround (pNumBands->load()));
    if (nb != lastNumBands)
    {
        splitter.reset();
        for (auto& b : bands) b.reset();
        lastNumBands = nb;
    }
    const bool autoGainOn = pAutoGain->load() > 0.5f;

    float peakL = 0.0f, peakR = 0.0f;

    for (int pos = 0; pos < total; pos += kChunk)
    {
        const int n = juce::jmin (kChunk, total - pos);

        // ---- LFOs -----------------------------------------------------------
        for (int l = 0; l < kNumLfo; ++l)
        {
            double phase;
            if (pLfoSync[l]->load() > 0.5f)
            {
                const double beats = divisionBeats ((int) pLfoDiv[l]->load());
                if (havePpq && playing)
                {
                    const double q = ppq + ((double) pos + 0.5 * n) / fs * bpm / 60.0;
                    phase = std::fmod (q / beats, 1.0);
                    if (phase < 0.0) phase += 1.0;
                    lfoPhase[l] = phase;
                }
                else
                {
                    lfoPhase[l] += ((double) n / fs) * (bpm / 60.0) / beats;
                    lfoPhase[l] -= std::floor (lfoPhase[l]);
                    phase = lfoPhase[l];
                }
            }
            else
            {
                lfoPhase[l] += (double) pLfoRate[l]->load() * (double) n / fs;
                lfoPhase[l] -= std::floor (lfoPhase[l]);
                phase = lfoPhase[l];
            }
            if (phase < lastPhase[l]) lfoHold[l] = rng.nextFloat() * 2.0f - 1.0f;
            lastPhase[l] = phase;

            const float ph = (float) phase;
            float v = 0.0f;
            switch ((int) pLfoShape[l]->load())
            {
                case 0:  v = std::sin (juce::MathConstants<float>::twoPi * ph); break;
                case 1:  v = 1.0f - 4.0f * std::fabs (ph - 0.5f); break;
                case 2:  v = 2.0f * ph - 1.0f; break;
                case 3:  v = 1.0f - 2.0f * ph; break;
                case 4:  v = ph < 0.5f ? 1.0f : -1.0f; break;
                default: v = lfoHold[l]; break;
            }
            lfoValue[l] = v;
            lfoDisplay[(size_t) l].store (v);
        }

        // ---- routing ----------------------------------------------------------
        modAccum.fill (0.0f);
        modUsed.fill (false);
        for (int s = 0; s < kNumSlots; ++s)
        {
            const int src = (int) pSlotSrc[s]->load();
            const int dst = (int) pSlotDst[s]->load();
            if (src > 0 && dst > 0 && dst < numTargets)
            {
                const float v = src == 1 ? lfoValue[0] : src == 2 ? lfoValue[1] : src == 3 ? envValue[0] : envValue[1];
                modAccum[(size_t) dst] += v * pSlotAmt[s]->load() * 0.01f;
                modUsed[(size_t) dst] = true;
            }
        }

        // ---- parameters for this chunk ---------------------------------------
        float splitRaw[kMaxBands - 1], sp[kMaxBands - 1], edges[kMaxBands + 1];
        for (int i = 0; i < kMaxBands - 1; ++i) splitRaw[i] = eff (kSplitBase + i);
        effectiveSplits (splitRaw, nb, sp);
        edges[0] = 20.0f;
        for (int j = 0; j < nb - 1; ++j) edges[j + 1] = sp[j];
        edges[nb] = 20000.0f;
        splitter.setSplits (nb, sp);

        const float inT = std::pow (10.0f, eff (kTargetIn) / 20.0f);
        const float outT = std::pow (10.0f, eff (kTargetOut) / 20.0f);
        const float mixT = eff (kTargetMix) * 0.01f;

        bool anySolo = false;
        for (int b = 0; b < nb; ++b) anySolo = anySolo || pSolo[b]->load() > 0.5f;

        // ---- input gain, taps, dry path -------------------------------------
        for (int ch = 0; ch < numCh; ++ch)
        {
            const float* src = buffer.getReadPointer (ch) + pos;
            float* in = chunkIn.getWritePointer (ch);
            for (int i = 0; i < n; ++i)
            {
                const float t = (float) (i + 1) / (float) n;
                in[i] = src[i] * (prevIn + (inT - prevIn) * t);
            }
        }
        prevIn = inT;
        {
            float peak = 0.0f, e = 0.0f;
            const float* l = chunkIn.getReadPointer (0);
            const float* r = chunkIn.getReadPointer (numCh > 1 ? 1 : 0);
            for (int i = 0; i < n; ++i)
            {
                inTap.push (0.5f * (l[i] + r[i]));
                peak = juce::jmax (peak, std::fabs (l[i]), std::fabs (r[i]));
                e += 0.5f * (l[i] * l[i] + r[i] * r[i]);
            }
            bandPeak[0] = peak;
            const float k = 1.0f - std::exp (-(float) n / (0.4f * (float) fs));
            agIn += (e / (float) n - agIn) * k;
        }
        for (int ch = 0; ch < numCh; ++ch)
        {
            const float* in = chunkIn.getReadPointer (ch);
            float* d = chunkDry.getWritePointer (ch);
            for (int i = 0; i < n; ++i)
            {
                dryDelay.pushSample (ch, in[i]);
                d[i] = dryDelay.popSample (ch);
            }
        }

        // ---- split ---------------------------------------------------------------
        std::array<std::array<float*, 2>, kMaxBands> bandPtr;
        for (int b = 0; b < kMaxBands; ++b)
        {
            bandPtr[(size_t) b][0] = bandBuf[b].getWritePointer (0);
            bandPtr[(size_t) b][1] = bandBuf[b].getWritePointer (numCh > 1 ? 1 : 0);
        }
        const float* inPtr[2] { chunkIn.getReadPointer (0), chunkIn.getReadPointer (numCh > 1 ? 1 : 0) };
        splitter.process (inPtr, bandPtr, numCh, n);

        // ---- bands --------------------------------------------------------------------
        chunkOut.clear();
        for (int b = 0; b < nb; ++b)
        {
            float peak = 0.0f;
            for (int ch = 0; ch < numCh; ++ch)
            {
                const float* d = bandBuf[b].getReadPointer (ch);
                for (int i = 0; i < n; ++i) peak = juce::jmax (peak, std::fabs (d[i]));
            }
            bandPeak[b + 1] = peak;

            BandParams bp;
            bp.style = juce::jlimit (0, kNumStyles - 1, (int) pStyle[b]->load());
            bp.drive = eff (bandTarget (b, 0)) * 0.01f;
            bp.dynamics = eff (bandTarget (b, 1)) * 0.01f;
            bp.feedback = eff (bandTarget (b, 2)) * 0.01f;
            bp.fbFreq = eff (bandTarget (b, 3));
            bp.lowTone = eff (bandTarget (b, 4)) * 0.01f;
            bp.highTone = eff (bandTarget (b, 5)) * 0.01f;
            bp.mix = eff (bandTarget (b, 6)) * 0.01f;
            bp.levelDb = eff (bandTarget (b, 7));
            bp.lowEdge = edges[b];
            bp.highEdge = edges[b + 1];
            const bool muted = pMute[b]->load() > 0.5f || (anySolo && pSolo[b]->load() < 0.5f);
            bp.gain = muted ? 0.0f : 1.0f;
            bp.bypass = pBypass[b]->load() > 0.5f;

            juce::dsp::AudioBlock<float> blk (bandBuf[b].getArrayOfWritePointers(), (size_t) numCh, (size_t) n);
            if (osIndex > 0)
            {
                auto& os = *oversamplers[(size_t) b][(size_t) osIndex - 1];
                auto up = os.processSamplesUp (blk);
                float* ptrs[2] { up.getChannelPointer (0), up.getChannelPointer (numCh > 1 ? 1 : 0) };
                bands[b].process (ptrs, numCh, (int) up.getNumSamples(), osFactor, bp);
                os.processSamplesDown (blk);
            }
            else
            {
                float* ptrs[2] { blk.getChannelPointer (0), blk.getChannelPointer (numCh > 1 ? 1 : 0) };
                bands[b].process (ptrs, numCh, n, 1, bp);
            }
            for (int ch = 0; ch < numCh; ++ch)
                chunkOut.addFrom (ch, 0, bandBuf[b], ch, 0, n);
        }

        // ---- auto gain, output gain, dry/wet ---------------------------------
        float eOut = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
        {
            const float* o = chunkOut.getReadPointer (ch);
            for (int i = 0; i < n; ++i) eOut += o[i] * o[i];
        }
        eOut /= (float) (n * numCh);
        agOut += (eOut - agOut) * (1.0f - std::exp (-(float) n / (0.4f * (float) fs)));
        const float agTarget = autoGainOn ? juce::jlimit (0.125f, 8.0f, std::sqrt ((agIn + 1.0e-9f) / (agOut + 1.0e-9f))) : 1.0f;
        const float agNew = agGain + (agTarget - agGain) * 0.08f;

        for (int ch = 0; ch < numCh; ++ch)
        {
            const float* o = chunkOut.getReadPointer (ch);
            const float* d = chunkDry.getReadPointer (ch);
            float* dst = buffer.getWritePointer (ch) + pos;
            float pk = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                const float t = (float) (i + 1) / (float) n;
                const float ag = agGain + (agNew - agGain) * t;
                const float og = prevOut + (outT - prevOut) * t;
                const float mx = prevMix + (mixT - prevMix) * t;
                const float wet = o[i] * ag;
                const float y = (wet * mx + d[i] * (1.0f - mx)) * og;
                dst[i] = y;
                pk = juce::jmax (pk, std::fabs (y));
            }
            (ch == 0 ? peakL : peakR) = juce::jmax (ch == 0 ? peakL : peakR, pk);
        }
        agGain = agNew; prevOut = outT; prevMix = mixT;
        {
            const float* l = buffer.getReadPointer (0) + pos;
            const float* r = buffer.getReadPointer (numCh > 1 ? 1 : 0) + pos;
            for (int i = 0; i < n; ++i) outTap.push (0.5f * (l[i] + r[i]));
        }

        // ---- envelope followers (feed next chunk) -----------------------------
        for (int e = 0; e < kNumEnv; ++e)
        {
            const int src = (int) pEnvSrc[e]->load();
            const float peak = src <= nb ? bandPeak[src] : 0.0f;
            const float dt = (float) n / (float) fs;
            const float tc = 0.001f * (peak > envPeakState[e] ? pEnvAtk[e]->load() : pEnvRel[e]->load());
            envPeakState[e] += (peak - envPeakState[e]) * (1.0f - std::exp (-dt / juce::jmax (1.0e-4f, tc)));
            envValue[e] = juce::jlimit (0.0f, 1.0f, (20.0f * std::log10 (envPeakState[e] + 1.0e-5f) + 60.0f) / 60.0f);
            envDisplay[(size_t) e].store (envValue[e]);
        }
    }

    for (int ch = numCh; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, total);

    outPeak[0].store (juce::jmax (peakL, outPeak[0].load() * 0.92f));
    outPeak[1].store (juce::jmax (peakR, outPeak[1].load() * 0.92f));
}

//==============================================================================
int KilnProcessor::getNumBands() const { return juce::jlimit (1, kMaxBands, (int) std::lround (pNumBands->load())); }

void KilnProcessor::getBandEdges (float* edges) const
{
    const int nb = getNumBands();
    float raw[kMaxBands - 1], sp[kMaxBands - 1];
    for (int i = 0; i < kMaxBands - 1; ++i) raw[i] = apvts.getRawParameterValue (splitId (i))->load();
    effectiveSplits (raw, nb, sp);
    edges[0] = 20.0f;
    for (int j = 0; j < nb - 1; ++j) edges[j + 1] = sp[j];
    edges[nb] = 20000.0f;
}

void KilnProcessor::setParamReal (const juce::String& id, float realValue, bool gesture)
{
    if (auto* p = apvts.getParameter (id))
    {
        if (gesture) p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (realValue));
        if (gesture) p->endChangeGesture();
    }
}

float KilnProcessor::getParamReal (const juce::String& id) const
{
    if (auto* p = apvts.getRawParameterValue (id)) return p->load();
    return 0.0f;
}

namespace
{
void copyBandParams (juce::AudioProcessorValueTreeState& apvts, int src, int dst, bool resetFlags)
{
    for (int k = 0; k < kNumBandParamSuffixes; ++k)
    {
        auto* s = apvts.getParameter (bandId (src, kBandParamSuffixes[k]));
        auto* d = apvts.getParameter (bandId (dst, kBandParamSuffixes[k]));
        const bool isFlag = k >= 9;
        d->setValueNotifyingHost (isFlag && resetFlags ? 0.0f : s->getValue());
    }
}
}

void KilnProcessor::addBandAt (float freqHz)
{
    const int n = getNumBands();
    if (n >= kMaxBands) return;
    float edges[kMaxBands + 1];
    getBandEdges (edges);
    freqHz = juce::jlimit (40.0f, 18000.0f, freqHz);

    int p = 0; // index of the divider being inserted
    while (p < n - 1 && edges[p + 1] < freqHz) ++p;

    // make sure it is not too close to its neighbours
    if (p > 0 && freqHz < edges[p] * 1.2f) freqHz = edges[p] * 1.2f;
    if (p < n - 1 && freqHz > edges[p + 1] / 1.2f) freqHz = edges[p + 1] / 1.2f;

    for (int b = n - 1; b > p; --b) copyBandParams (apvts, b, b + 1, false);
    copyBandParams (apvts, p, p + 1, true);

    float cur[kMaxBands - 1];
    for (int j = 0; j < kMaxBands - 1; ++j) cur[j] = apvts.getRawParameterValue (splitId (j))->load();
    for (int j = n - 2; j >= p; --j) setParamReal (splitId (j + 1), cur[j], false);
    setParamReal (splitId (p), freqHz, false);
    setParamReal ("num_bands", (float) (n + 1));
}

void KilnProcessor::removeDivider (int d)
{
    const int n = getNumBands();
    if (n <= 1 || d < 0 || d >= n - 1) return;
    // keep band d, drop band d+1
    for (int b = d + 1; b < n - 1; ++b) copyBandParams (apvts, b + 1, b, false);
    float cur[kMaxBands - 1];
    for (int j = 0; j < kMaxBands - 1; ++j) cur[j] = apvts.getRawParameterValue (splitId (j))->load();
    for (int j = d; j < n - 2; ++j) setParamReal (splitId (j), cur[j + 1], false);
    setParamReal ("num_bands", (float) (n - 1));
}

void KilnProcessor::removeBand (int b)
{
    const int n = getNumBands();
    if (n <= 1 || b < 0 || b >= n) return;
    if (b == 0)
    {
        copyBandParams (apvts, 1, 0, false);
        removeDivider (0);
    }
    else
        removeDivider (b - 1);
}

void KilnProcessor::resetBand (int b)
{
    for (int k = 0; k < kNumBandParamSuffixes; ++k)
        if (auto* p = apvts.getParameter (bandId (b, kBandParamSuffixes[k])))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->getDefaultValue());
            p->endChangeGesture();
        }
}

int KilnProcessor::findSlot (int target, int source) const
{
    for (int s = 0; s < kNumSlots; ++s)
        if ((int) pSlotDst[s]->load() == target && (int) pSlotSrc[s]->load() == source) return s;
    return -1;
}

void KilnProcessor::toggleModulation (int target, int source)
{
    const int existing = findSlot (target, source);
    if (existing >= 0)
    {
        setParamReal ("slot" + juce::String (existing + 1) + "_src", 0.0f);
        setParamReal ("slot" + juce::String (existing + 1) + "_dst", 0.0f);
        return;
    }
    for (int s = 0; s < kNumSlots; ++s)
        if ((int) pSlotDst[s]->load() == 0 || (int) pSlotSrc[s]->load() == 0)
        {
            const auto p = "slot" + juce::String (s + 1) + "_";
            setParamReal (p + "src", (float) source);
            setParamReal (p + "dst", (float) target);
            setParamReal (p + "amt", 50.0f);
            return;
        }
}

void KilnProcessor::clearModulation (int target)
{
    for (int s = 0; s < kNumSlots; ++s)
        if ((int) pSlotDst[s]->load() == target)
        {
            setParamReal ("slot" + juce::String (s + 1) + "_src", 0.0f);
            setParamReal ("slot" + juce::String (s + 1) + "_dst", 0.0f);
        }
}

//==============================================================================
int KilnProcessor::getNumPrograms() { return kNumPrograms; }
const juce::String KilnProcessor::getProgramName (int i) { return juce::isPositiveAndBelow (i, kNumPrograms) ? kProgramNames[i] : juce::String(); }

void KilnProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, kNumPrograms)) return;
    currentProgram = index;

    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            rp->setValueNotifyingHost (rp->getDefaultValue());

    auto R = [this] (const juce::String& id, float v) { setParamReal (id, v, false); };
    auto band = [&] (int b, int style, float drive, float mix = 100.0f, float lo = 0.0f, float hi = 0.0f, float dyn = 0.0f, float fb = 0.0f, float fbf = 800.0f, float level = 0.0f)
    {
        R (bandId (b, "style"), (float) style); R (bandId (b, "drive"), drive); R (bandId (b, "mix"), mix);
        R (bandId (b, "lotone"), lo); R (bandId (b, "hitone"), hi); R (bandId (b, "dyn"), dyn);
        R (bandId (b, "fb"), fb); R (bandId (b, "fbfreq"), fbf); R (bandId (b, "level"), level);
    };

    switch (index)
    {
        case 1: R ("num_bands", 1); band (0, 4, 28.0f, 100.0f, 0.0f, -15.0f); R ("auto_gain", 1); break;
        case 2: R ("num_bands", 1); band (0, 1, 38.0f, 100.0f, 20.0f, 10.0f); R ("auto_gain", 1); break;
        case 3:
            R ("num_bands", 3); R ("split1", 120.0f); R ("split2", 2500.0f);
            band (0, 6, 45.0f, 100.0f, 25.0f); band (1, 0, 0.0f); band (2, 3, 15.0f, 60.0f);
            R ("auto_gain", 1); break;
        case 4: R ("num_bands", 1); band (0, 2, 65.0f, 40.0f, 0.0f, -20.0f); R ("auto_gain", 1); break;
        case 5:
            R ("num_bands", 3); R ("split1", 180.0f); R ("split2", 4500.0f);
            band (0, 7, 40.0f, 100.0f, 0.0f, 0.0f, 30.0f); band (1, 8, 55.0f, 100.0f, 0.0f, 0.0f, -35.0f); band (2, 5, 30.0f, 70.0f);
            R ("auto_gain", 1); break;
        case 6:
            R ("num_bands", 2); R ("split1", 400.0f);
            band (0, 0, 0.0f); band (1, 10, 55.0f, 100.0f, 0.0f, -30.0f, 0.0f, 25.0f, 1200.0f, -3.0f);
            break;
        case 7:
            R ("num_bands", 2); R ("split1", 3000.0f);
            band (0, 1, 20.0f); band (1, 14, 55.0f, 50.0f);
            break;
        case 8:
            R ("num_bands", 2); R ("split1", 800.0f);
            band (0, 4, 20.0f); band (1, 12, 35.0f, 45.0f, 0.0f, -25.0f);
            break;
        case 9:
            R ("num_bands", 2); R ("split1", 500.0f);
            band (0, 0, 0.0f); band (1, 2, 40.0f);
            R ("lfo1_sync", 1); R ("lfo1_div", 3);
            R ("slot1_src", 1); R ("slot1_dst", (float) targetIndexForParam (bandId (1, "drive"))); R ("slot1_amt", 60.0f);
            break;
        case 10:
            R ("num_bands", 4); R ("split1", 100.0f); R ("split2", 800.0f); R ("split3", 6000.0f);
            band (0, 6, 12.0f); band (1, 4, 10.0f); band (2, 3, 12.0f, 100.0f, 0.0f, 0.0f, 10.0f); band (3, 5, 10.0f, 100.0f, 0.0f, 10.0f);
            R ("auto_gain", 1); break;
        default: break;
    }
}

//==============================================================================
void KilnProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void KilnProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto vt = juce::ValueTree::fromXml (*xml);
            currentProgram = juce::jlimit (0, kNumPrograms - 1, (int) vt.getProperty ("program", 0));
            apvts.replaceState (vt);
        }
}

juce::AudioProcessorEditor* KilnProcessor::createEditor() { return new KilnEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KilnProcessor(); }
