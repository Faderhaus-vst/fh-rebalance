#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "Stems/ClassicSeparator.h"
#include <array>
#include <atomic>

/** DSP von FH Rebalance - ohne JUCE-Processor, damit der Test ihn direkt messen kann.

    Trennt den fertigen Mix in Gesang, Bass, Drums und Rest (stems::Separator, klassisch ohne KI-Modell) und
    mischt neu: Gain für Gesang, Bass und Drums, Solo und Mute für alle vier Stems.

    Ausgang = verzögerter Eingang + Σ (g_s − 1) · Stem_s. In Neutralstellung (alle Gains 0 dB, nichts solo oder
    stumm) ist er bitgenau der verzögerte Eingang; jede Änderung wirkt nur mit dem Unterschied zur Neutralstellung.
    Gains, Solo und Mute gleiten (40 ms). Latenz = Latenz der Trennung (4095 Samples bei 44,1/48 kHz). */
class RebalanceDsp
{
public:
    static constexpr int numStems = stems::numStems;
    static constexpr int historyLength = 240;          // Verlauf der Anteile, je Punkt 50 ms -> 12 s

    struct Settings
    {
        std::array<float, 3> gainDb { 0.0f, 0.0f, 0.0f };     // Gesang, Bass, Drums
        std::array<bool, numStems> solo {}, mute {};
        float sharpness = 0.5f;                              // 0..1
        float bassHz = 150.0f;
        float outputDb = 0.0f;
    };

    /** Für die Anzeige (Audio-Thread schreibt, Editor liest): Anteil jedes Stems an der Energie vor und nach dem
        Neumischen (0..1, Summe 1), geglättet über ca. 300 ms; Pegel je Stem (dB, vorher); Verlauf der Anteile vorher. */
    struct Meter
    {
        std::array<std::atomic<float>, numStems> shareIn {}, shareOut {}, levelDb {};
        std::array<std::array<std::atomic<float>, historyLength>, numStems> history {};
        std::atomic<unsigned> historyPos { 0 };
        std::atomic<float> pitchHz { 0.0f };
    };

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();

    /** Verarbeitet den Block an Ort und Stelle (1 oder 2 Kanäle, beliebig lang). */
    void process (juce::AudioBuffer<float>&, const Settings&);

    int getLatency() const noexcept { return separator.getLatency(); }

    /** Effektive Verstärkung je Stem (Gain, Solo, Mute). */
    static std::array<float, numStems> targetGains (const Settings&);

    Meter meter;

private:
    void processChunk (juce::AudioBuffer<float>&, int start, int n);

    stems::ClassicSeparator separator;
    stems::Options options;
    double sampleRate = 48000.0;
    int channels = 2, maxBlock = 512;
    std::array<juce::AudioBuffer<float>, numStems> stemBuf;
    juce::AudioBuffer<float> delayed;
    std::array<juce::SmoothedValue<float>, numStems> gain;
    juce::SmoothedValue<float> outGain { 1.0f };
    /** K-Gewichtung (ITU-R BS.1770: Hochton-Shelf +4 dB, Hochpass 38 Hz) für die Anteile in der Anzeige. */
    struct KWeight
    {
        struct Biquad { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
                        double process (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; } };
        Biquad shelf, highpass;

        void prepare (double sr)
        {
            constexpr double pi = juce::MathConstants<double>::pi;
            {
                const double K = std::tan (pi * 1681.974450955533 / sr), Q = 0.7071752369554196;
                const double Vh = std::pow (10.0, 3.999843853973347 / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
                const double a0 = 1.0 + K / Q + K * K;
                shelf.b0 = (Vh + Vb * K / Q + K * K) / a0; shelf.b1 = 2.0 * (K * K - Vh) / a0; shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
                shelf.a1 = 2.0 * (K * K - 1.0) / a0;       shelf.a2 = (1.0 - K / Q + K * K) / a0;
            }
            {
                const double K = std::tan (pi * 38.13547087602444 / sr), Q = 0.5003270373238773;
                const double a0 = 1.0 + K / Q + K * K;
                highpass.b0 = 1.0; highpass.b1 = -2.0; highpass.b2 = 1.0;
                highpass.a1 = 2.0 * (K * K - 1.0) / a0; highpass.a2 = (1.0 - K / Q + K * K) / a0;
            }
            reset();
        }
        void reset() { shelf.z1 = shelf.z2 = highpass.z1 = highpass.z2 = 0.0; }
        double process (double x) { return highpass.process (shelf.process (x)); }
    };

    std::array<KWeight, numStems> kWeight;
    std::array<double, numStems> energyIn {}, energyOut {};
    int historyCount = 0, historySamples = 2400;
    double meterCoeff = 0.99;
};
