#include "RebalanceDsp.h"

using namespace juce;

void RebalanceDsp::prepare (double sr, int maxBlockSize, int numChannels)
{
    sampleRate = sr;
    channels = jlimit (1, 2, numChannels);
    maxBlock = jlimit (1, 1024, maxBlockSize);   // längere Blöcke werden in Stücken verarbeitet
    separator.prepare (sr, maxBlock, channels);
    for (auto& b : stemBuf)
        b.setSize (channels, maxBlock);
    delayed.setSize (channels, maxBlock);
    for (auto& g : gain)
        g.reset (sr, 0.04);
    outGain.reset (sr, 0.04);
    historySamples = jmax (1, (int) (sr * 0.05));
    meterCoeff = std::exp (-1.0 / (0.3 * sr));
    for (auto& k : kWeight)
        k.prepare (sr);
    reset();
}

void RebalanceDsp::reset()
{
    separator.reset();
    for (auto& g : gain)
        g.setCurrentAndTargetValue (1.0f);
    outGain.setCurrentAndTargetValue (1.0f);
    energyIn.fill (0.0);
    energyOut.fill (0.0);
    for (auto& k : kWeight)
        k.reset();
    historyCount = 0;
    for (int s = 0; s < numStems; ++s)
    {
        meter.shareIn[(size_t) s] = 0.0f;
        meter.shareOut[(size_t) s] = 0.0f;
        meter.levelDb[(size_t) s] = -100.0f;
    }
}

std::array<float, RebalanceDsp::numStems> RebalanceDsp::targetGains (const Settings& s)
{
    std::array<float, numStems> g {};
    bool anySolo = false;
    for (bool b : s.solo)
        anySolo = anySolo || b;
    for (int i = 0; i < numStems; ++i)
    {
        float v = i < 3 ? Decibels::decibelsToGain (s.gainDb[(size_t) i], -100.0f) : 1.0f;
        if (s.mute[(size_t) i] || (anySolo && ! s.solo[(size_t) i]))
            v = 0.0f;
        g[(size_t) i] = v;
    }
    return g;
}

void RebalanceDsp::process (AudioBuffer<float>& buffer, const Settings& s)
{
    ScopedNoDenormals noDenormals;
    const auto targets = targetGains (s);
    for (int i = 0; i < numStems; ++i)
        gain[(size_t) i].setTargetValue (targets[(size_t) i]);
    outGain.setTargetValue (Decibels::decibelsToGain (s.outputDb, -100.0f));
    options = { s.sharpness, s.bassHz };

    for (int start = 0; start < buffer.getNumSamples(); start += maxBlock)
        processChunk (buffer, start, jmin (maxBlock, buffer.getNumSamples() - start));
}

void RebalanceDsp::processChunk (AudioBuffer<float>& buffer, int start, int n)
{
    const int numCh = jlimit (1, channels, buffer.getNumChannels());
    const float* in[2] = { buffer.getReadPointer (0, start), buffer.getReadPointer (numCh - 1, start) };
    float* stemPtr[numStems][2];
    float* const* stemOut[numStems];
    for (int st = 0; st < numStems; ++st)
    {
        for (int ch = 0; ch < 2; ++ch)
            stemPtr[st][ch] = stemBuf[(size_t) st].getWritePointer (jmin (ch, channels - 1));
        stemOut[st] = stemPtr[st];
    }
    float* delPtr[2] = { delayed.getWritePointer (0), delayed.getWritePointer (channels - 1) };
    separator.process (in, numCh, n, stemOut, delPtr, options);

    // Anzeige: gehörgerechte Energie (K-Gewichtung wie in der Lautheitsmessung) je Stem vor und nach dem Neumischen
    const double a = std::pow (meterCoeff, (double) n);
    for (int st = 0; st < numStems; ++st)
    {
        auto& kw = kWeight[(size_t) st];
        double e = 0.0;
        const float scale = 1.0f / (float) numCh;
        for (int i = 0; i < n; ++i)
        {
            float x = stemPtr[st][0][i];
            if (numCh > 1)
                x += stemPtr[st][1][i];
            const double y = kw.process ((double) (x * scale));
            e += y * y;
        }
        const double g = gain[(size_t) st].getTargetValue();
        energyIn[(size_t) st] = a * energyIn[(size_t) st] + (1.0 - a) * e / n;
        energyOut[(size_t) st] = a * energyOut[(size_t) st] + (1.0 - a) * e * g * g / n;
    }
    double totalIn = 0.0, totalOut = 0.0;
    for (int st = 0; st < numStems; ++st)
    {
        totalIn += energyIn[(size_t) st];
        totalOut += energyOut[(size_t) st];
    }
    for (int st = 0; st < numStems; ++st)
    {
        meter.shareIn[(size_t) st].store (totalIn > 1.0e-14 ? (float) (energyIn[(size_t) st] / totalIn) : 0.0f, std::memory_order_relaxed);
        meter.shareOut[(size_t) st].store (totalOut > 1.0e-14 ? (float) (energyOut[(size_t) st] / totalOut) : 0.0f, std::memory_order_relaxed);
        meter.levelDb[(size_t) st].store ((float) (10.0 * std::log10 (energyIn[(size_t) st] + 1.0e-12)), std::memory_order_relaxed);
    }
    historyCount += n;
    if (historyCount >= historySamples)
    {
        const unsigned pos = meter.historyPos.load (std::memory_order_relaxed);
        for (int st = 0; st < numStems; ++st)
            meter.history[(size_t) st][pos % historyLength].store (meter.shareIn[(size_t) st].load (std::memory_order_relaxed),
                                                                    std::memory_order_relaxed);
        meter.historyPos.store (pos + 1, std::memory_order_release);
        historyCount = 0;
    }
    meter.pitchHz.store (separator.pitchHz.load (std::memory_order_relaxed), std::memory_order_relaxed);

    // Neumischen: Ausgang = verzögert + Σ (g − 1) · Stem. Neutral: nur der verzögerte Eingang, bitgenau.
    bool neutral = ! outGain.isSmoothing() && outGain.getTargetValue() == 1.0f;
    for (auto& g : gain)
        neutral = neutral && ! g.isSmoothing() && g.getTargetValue() == 1.0f;

    for (int ch = 0; ch < numCh; ++ch)
        FloatVectorOperations::copy (buffer.getWritePointer (ch, start), delPtr[ch], n);

    if (neutral)
        return;

    std::array<float, numStems> gainNow {};
    for (int i = 0; i < n; ++i)
    {
        for (int st = 0; st < numStems; ++st)
            gainNow[(size_t) st] = gain[(size_t) st].getNextValue() - 1.0f;
        const float og = outGain.getNextValue();
        for (int ch = 0; ch < numCh; ++ch)
        {
            float y = delPtr[ch][i];
            for (int st = 0; st < numStems; ++st)
                y += gainNow[(size_t) st] * stemPtr[st][ch][i];
            buffer.getWritePointer (ch, start)[i] = y * og;
        }
    }
}
