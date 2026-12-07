// Messprogramm für FH Rebalance - läuft im Release-CI, Release nur wenn alles grün ist.
#include "RebalanceDsp.h"
#include "PbTest.h"
#include "TestMix.h"
#include <chrono>

namespace
{
    constexpr double sr = 48000.0;
    const char* stemNames[] = { "Gesang", "Bass", "Drums", "Rest" };

    /** Ganzen Puffer in Blöcken der Länge 'block' durch den DSP schicken. */
    void run (RebalanceDsp& dsp, pbtest::Buffer& x, const RebalanceDsp::Settings& s, int block = 512)
    {
        for (int start = 0; start < x.getNumSamples(); start += block)
        {
            const int n = juce::jmin (block, x.getNumSamples() - start);
            juce::AudioBuffer<float> view (x.getArrayOfWritePointers(), x.getNumChannels(), start, n);
            dsp.process (view, s);
        }
    }

    juce::String fmtArr (const std::array<double, 4>& a)
    {
        juce::String t;
        for (int j = 0; j < 4; ++j)
            t << stemNames[j] << " " << juce::String (a[(size_t) j], 2) << (j < 3 ? ", " : "");
        return t;
    }
}

int main()
{
    pbtest::Report r ("FH Rebalance");
    const auto mix = testmix::make (sr, 6.0);
    const int from = (int) (1.5 * sr);   // Einschwingen der Trennung und Latenz überspringen

    //--- Trennung: Stems summieren sich zum verzögerten Eingang -------------------------------------
    {
        stems::ClassicSeparator sep;
        sep.prepare (sr, 512, 2);
        const int n = mix.mix.getNumSamples();
        std::array<pbtest::Buffer, 4> st;
        for (auto& b : st) b.setSize (2, n);
        pbtest::Buffer del (2, n);
        for (int start = 0; start < n; start += 512)
        {
            const int len = juce::jmin (512, n - start);
            const float* in[2] = { mix.mix.getReadPointer (0, start), mix.mix.getReadPointer (1, start) };
            float* sp[4][2];
            float* const* so[4];
            for (int s = 0; s < 4; ++s) { sp[s][0] = st[(size_t) s].getWritePointer (0, start); sp[s][1] = st[(size_t) s].getWritePointer (1, start); so[s] = sp[s]; }
            float* dp[2] = { del.getWritePointer (0, start), del.getWritePointer (1, start) };
            sep.process (in, 2, len, so, dp, {});
        }
        const int lat = sep.getLatency();
        r.check (lat == 4095, "Latenz der Trennung 4095 Samples bei 48 kHz (" + juce::String (lat) + ")");

        double errDel = 0.0, errSum = 0.0, ref = 0.0;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = lat; i < n; ++i)
            {
                const double x = mix.mix.getSample (ch, i - lat);
                double sum = 0.0;
                for (auto& b : st) sum += b.getSample (ch, i);
                errDel += juce::square (del.getSample (ch, i) - x);
                errSum += juce::square (sum - x);
                ref += x * x;
            }
        const double sumDb = 10.0 * std::log10 (errSum / ref + 1.0e-30);
        r.check (errDel == 0.0, "verzögerter Eingang bitgenau");
        r.check (sumDb < -120.0, "Summe der vier Stems = Original (Fehler " + pbtest::fmt ((float) sumDb, 1) + " dB)");
        r.check (pbtest::allFinite (st[0]) && pbtest::allFinite (st[1]) && pbtest::allFinite (st[2]) && pbtest::allFinite (st[3]),
                 "Stems ohne NaN/Inf");

        // Übersprechmatrix: wie viel jeder Quelle in jedem Stem steckt (Spalten summieren sich zu 1)
        std::printf ("\n  Trennung (Anteil der Quelle im Stem, 1 = ganz):\n");
        std::array<std::array<double, 4>, 4> c {};
        for (int s = 0; s < 4; ++s)
        {
            c[(size_t) s] = testmix::project (mix, st[(size_t) s], lat, from);
            std::printf ("    Stem %-7s <- %s\n", stemNames[s], fmtArr (c[(size_t) s]).toRawUTF8());
        }
        // Energieanteil "richtige Quelle" je Stem: wie viel der Stem-Energie von seiner eigenen Quelle kommt
        std::printf ("\n");
        for (int s = 0; s < 4; ++s)
        {
            pbtest::Buffer own (2, n);
            own.clear();
            for (int ch = 0; ch < 2; ++ch)
                for (int i = lat; i < n; ++i)
                    own.setSample (ch, i, (float) (c[(size_t) s][(size_t) s] * mix.sources[(size_t) s].getSample (ch, i - lat)));
            const double eOwn = testmix::energyOf (own, from, n), eStem = testmix::energyOf (st[(size_t) s], from, n);
            std::printf ("    Stem %-7s: %4.0f %% der Energie aus der eigenen Quelle\n", stemNames[s], 100.0 * eOwn / juce::jmax (1.0e-20, eStem));
        }
        std::printf ("\n");

        r.check (c[0][0] > 0.6, "Gesang landet überwiegend im Gesangs-Stem (" + juce::String (c[0][0], 2) + ")");
        r.check (c[1][1] > 0.7, "Bass landet überwiegend im Bass-Stem (" + juce::String (c[1][1], 2) + ")");
        r.check (c[2][2] > 0.5, "Drums landen überwiegend im Drum-Stem (" + juce::String (c[2][2], 2) + ")");
        r.check (c[3][3] > 0.5, "Pad landet überwiegend im Rest-Stem (" + juce::String (c[3][3], 2) + ")");
    }

    //--- Rebalance ---------------------------------------------------------------------------------------
    RebalanceDsp dsp;
    dsp.prepare (sr, 512, 2);
    const int lat = dsp.getLatency();

    // Neutralstellung: bitgenau der verzögerte Eingang
    {
        auto x = mix.mix;
        run (dsp, x, {}, 333);
        bool exact = true;
        for (int ch = 0; ch < 2 && exact; ++ch)
            for (int i = lat; i < x.getNumSamples(); ++i)
                if (x.getSample (ch, i) != mix.mix.getSample (ch, i - lat)) { exact = false; break; }
        r.check (exact, "Neutralstellung: Ausgang bitgenau = Eingang, verzögert um die Latenz");
    }

    // Latenz mit Impuls, auch bei verstellten Gains (Impuls breitbandig, alle Stems tragen dazu bei)
    {
        dsp.reset();
        auto x = pbtest::impulse (lat + 4096, 100);
        run (dsp, x, {});
        r.check (pbtest::indexOfPeak (x) == 100 + lat, "Impuls kommt nach genau " + juce::String (lat) + " Samples");
    }

    // Wirkung pro Stem: Mute und +6 dB, gemessen als Projektion auf die bekannten Quellen
    const auto effect = [&] (const RebalanceDsp::Settings& s)
    {
        dsp.reset();
        auto x = mix.mix;
        run (dsp, x, s);
        r.check (pbtest::allFinite (x), "keine NaN/Inf");
        return testmix::project (mix, x, lat, from);
    };
    {
        const auto a = effect ({});
        std::printf ("    neutral:          %s\n", fmtArr (a).toRawUTF8());
        bool ok = true;
        for (double v : a) ok = ok && std::abs (v - 1.0) < 1.0e-4;
        r.check (ok, "neutral: alle Quellen unverändert (1,00)");
    }
    for (int stem = 0; stem < 3; ++stem)
    {
        RebalanceDsp::Settings s;
        s.mute[(size_t) stem] = true;
        const auto muted = effect (s);
        s = {};
        s.gainDb[(size_t) stem] = 6.0f;
        const auto louder = effect (s);
        std::printf ("    %-7s stumm:    %s\n", stemNames[stem], fmtArr (muted).toRawUTF8());
        std::printf ("    %-7s +6 dB:    %s\n", stemNames[stem], fmtArr (louder).toRawUTF8());

        double others = 0.0;
        for (int j = 0; j < 4; ++j) if (j != stem) others = juce::jmax (others, std::abs (muted[(size_t) j] - 1.0));
        r.check (muted[(size_t) stem] < 0.45, juce::String (stemNames[stem]) + " stumm: eigene Quelle deutlich leiser ("
                 + juce::String (muted[(size_t) stem], 2) + ")");
        r.check (others < 0.5, juce::String (stemNames[stem]) + " stumm: andere Quellen bleiben weitgehend (größte Abweichung "
                 + juce::String (others, 2) + ")");
        r.check (louder[(size_t) stem] > 1.5, juce::String (stemNames[stem]) + " +6 dB: eigene Quelle lauter ("
                 + juce::String (louder[(size_t) stem], 2) + ")");
    }

    // Solo Gesang: fast nur Gesang
    {
        RebalanceDsp::Settings s;
        s.solo[0] = true;
        const auto a = effect (s);
        std::printf ("    Solo Gesang:      %s\n", fmtArr (a).toRawUTF8());
        r.check (a[0] > 0.6 && a[1] < 0.2 && a[3] < 0.45, "Solo Gesang: Gesang bleibt, Bass und Pad weitgehend weg");
    }

    // Anzeige: Anteile summieren sich zu 1, Gesang hat im Testmix einen spürbaren Anteil
    {
        float sum = 0.0f;
        for (auto& v : dsp.meter.shareIn) sum += v.load();
        r.check (pbtest::near (sum, 1.0f, 1.0e-3f), "Anzeige: Anteile summieren sich zu 100 %");
        r.check (dsp.meter.shareIn[1].load() > 0.1f, "Anzeige: Bass-Anteil sichtbar (" + juce::String (dsp.meter.shareIn[1].load() * 100.0f, 0) + " %)");
    }

    // Stille bleibt Stille, auch verstellt
    {
        dsp.reset();
        RebalanceDsp::Settings s;
        s.gainDb = { 12.0f, -12.0f, 6.0f };
        auto x = pbtest::silence (1.0, sr);
        run (dsp, x, s);
        r.check (pbtest::peak (x) < 1.0e-7f, "Stille bleibt still");
    }

    // keine NaN/Inf: lautes Rauschen, Gleichspannung, Vollaussteuerung, extreme Einstellungen
    {
        dsp.reset();
        RebalanceDsp::Settings s;
        s.gainDb = { 12.0f, 12.0f, -30.0f };
        s.sharpness = 1.0f;
        s.bassHz = 400.0f;
        auto n = pbtest::noise (2.0, sr, 1.0f);
        run (dsp, n, s, 1);
        auto dc = pbtest::silence (1.0, sr);
        for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < dc.getNumSamples(); ++i) dc.setSample (ch, i, 1.0f);
        run (dsp, dc, s, 4096);
        s.sharpness = 0.0f;
        auto loud = pbtest::sine (60.0, 1.0, sr, 30.0f);
        run (dsp, loud, s, 77);
        r.check (pbtest::allFinite (n) && pbtest::allFinite (dc) && pbtest::allFinite (loud), "Rauschen, DC, +30 dB, Blockgrößen 1/77/4096: keine NaN/Inf");
    }

    // Mono
    {
        RebalanceDsp mono;
        mono.prepare (sr, 512, 1);
        auto x = pbtest::sine (440.0, 1.0, sr, 0.5f, 1);
        const auto orig = x;
        run (mono, x, {});
        bool exact = true;
        for (int i = mono.getLatency(); i < x.getNumSamples(); ++i)
            exact = exact && x.getSample (0, i) == orig.getSample (0, i - mono.getLatency());
        r.check (exact, "Mono: Neutralstellung bitgenau");
    }

    // keine Knackser beim Umschalten (Mute an mitten im Signal)
    {
        dsp.reset();
        auto x = pbtest::sine (110.0, 2.0, sr, 0.5f);
        RebalanceDsp::Settings s;
        const int half = x.getNumSamples() / 2;
        juce::AudioBuffer<float> a (x.getArrayOfWritePointers(), 2, 0, half), b (x.getArrayOfWritePointers(), 2, half, x.getNumSamples() - half);
        run (dsp, a, s);
        s.mute[1] = true;
        run (dsp, b, s);
        const float step = pbtest::maxStep (x);
        r.check (step < 0.02f, "Mute blendet weich (größter Sprung " + pbtest::fmt (step, 4) + ")");
    }

    // 96 kHz: doppelte FFT, Latenz passt
    {
        RebalanceDsp hi;
        hi.prepare (96000.0, 512, 2);
        r.check (hi.getLatency() == 8191, "96 kHz: Latenz 8191 Samples (85 ms)");
    }

    // CPU: 10 s Stereo bei 48 kHz, Blockgröße 256, Gains verstellt
    {
        dsp.reset();
        auto x = pbtest::noise (10.0, sr, 0.3f);
        RebalanceDsp::Settings s;
        s.gainDb = { 3.0f, -3.0f, 2.0f };
        const auto t0 = std::chrono::steady_clock::now();
        run (dsp, x, s, 256);
        const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        const double load = 100.0 * secs / 10.0;
        std::printf ("    CPU: %.2f %% eines Kerns (10 s Audio in %.3f s)\n", load, secs);
        r.check (load < 25.0, "CPU-Last vernünftig (" + juce::String (load, 2) + " % eines Kerns)");
    }

    return r.finish();
}
