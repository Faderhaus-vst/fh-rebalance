#include "PbPlugin.h"
#include "RebalanceDsp.h"
#include "ProEditor.h"
#include "../Tests/TestMix.h"

using namespace juce;

/** FH Rebalance: Gesang, Bass und Drums im fertigen Mix lauter oder leiser, Solo und Mute für alle vier Stems
    (Gesang, Bass, Drums, Rest). Trennung klassisch ohne KI-Modell (Source/Stems), Summe in Neutralstellung bitgenau
    das Original. Latenz 4095 Samples bei 44,1/48 kHz (8191 bei 88,2/96 kHz), wird dem Host gemeldet. */
class RebalanceProcessor : public pb::Processor
{
public:
    RebalanceProcessor() : pb::Processor (createLayout())
    {
        const auto raw = [this] (const String& id) { return params.getRawParameterValue (id); };
        for (int s = 0; s < 3; ++s)
            gain[(size_t) s] = raw (gainIds[s]);
        for (int s = 0; s < 4; ++s)
        {
            solo[(size_t) s] = raw (soloIds[s]);
            mute[(size_t) s] = raw (muteIds[s]);
        }
        sharp = raw ("sharp");
        bassHz = raw ("bassHz");
        output = raw ("output");
    }

    static constexpr const char* gainIds[] = { "vocals", "bass", "drums" };
    static constexpr const char* soloIds[] = { "soloVocals", "soloBass", "soloDrums", "soloRest" };
    static constexpr const char* muteIds[] = { "muteVocals", "muteBass", "muteDrums", "muteRest" };

    // Reihenfolge und IDs nie ändern (gespeicherte Projekte); neue Parameter nur hinten anhängen.
    static pb::Layout createLayout()
    {
        pb::Layout layout;
        layout.add (pb::dbParam ("vocals", "param.vocals", -12.0f, 12.0f, 0.0f));
        layout.add (pb::dbParam ("bass", "param.bass", -12.0f, 12.0f, 0.0f));
        layout.add (pb::dbParam ("drums", "param.drums", -12.0f, 12.0f, 0.0f));
        layout.add (pb::boolParam ("soloVocals", "param.soloVocals", false));
        layout.add (pb::boolParam ("soloBass", "param.soloBass", false));
        layout.add (pb::boolParam ("soloDrums", "param.soloDrums", false));
        layout.add (pb::boolParam ("soloRest", "param.soloRest", false));
        layout.add (pb::boolParam ("muteVocals", "param.muteVocals", false));
        layout.add (pb::boolParam ("muteBass", "param.muteBass", false));
        layout.add (pb::boolParam ("muteDrums", "param.muteDrums", false));
        layout.add (pb::boolParam ("muteRest", "param.muteRest", false));
        layout.add (pb::percentParam ("sharp", "param.sharp", 0.5f));
        layout.add (pb::hzParam ("bassHz", "param.bassHz", 60.0f, 400.0f, 150.0f));
        layout.add (pb::dbParam ("output", "param.output", -12.0f, 12.0f, 0.0f));
        return layout;
    }

    StringArray getEditorParameters() const override { return {}; }   // eigener Editor (createEditor)

    // Akzent der Profi-Linie (palette.json): FH Rebalance
    Colour getPluginColour() const override { return pb::pro::accentFor ("Rebalance").dark; }

    // Werks-Presets: je Kategorie von zurückhaltend bis deutlich. Nur Abweichungen vom Standard
    // (alles 0 dB, nichts solo/stumm, Trennschärfe 50 %, Bass bis 150 Hz).
    std::vector<pb::Preset> getFactoryPresets() const override
    {
        return {
            { "Gesang",    "preset.vocalLift",    { { "vocals", 1.5f } } },
            { "Gesang",    "preset.vocalForward", { { "vocals", 3.5f }, { "drums", -1.0f }, { "sharp", 60 } } },
            { "Gesang",    "preset.vocalBack",    { { "vocals", -3.0f } } },
            { "Bass",      "preset.bassWarm",     { { "bass", 2.5f }, { "bassHz", 180 } } },
            { "Bass",      "preset.bassLean",     { { "bass", -3.0f }, { "bassHz", 130 } } },
            { "Drums",     "preset.drumsPunch",   { { "drums", 3.0f }, { "sharp", 65 } } },
            { "Drums",     "preset.drumsSoft",    { { "drums", -3.5f } } },
            { "Mastering", "preset.masterBalance", { { "vocals", 1.0f }, { "bass", -1.0f }, { "drums", 1.0f }, { "sharp", 40 } } },
            { "Mastering", "preset.masterClub",   { { "bass", 2.0f }, { "drums", 2.0f }, { "vocals", -1.0f }, { "bassHz", 120 } } },
            { "Üben",      "preset.instrumental", { { "muteVocals", 1 }, { "sharp", 80 } } },
            { "Üben",      "preset.acapella",     { { "soloVocals", 1 }, { "sharp", 80 } } },
            { "Üben",      "preset.noDrums",      { { "muteDrums", 1 }, { "sharp", 75 } } },
        };
    }

    // Editor der FH Profi-Linie (Source/ProEditor.h). Editor-Bild ohne Host (PB_DEMO=1): Testmix durch den DSP.
    AudioProcessorEditor* createEditor() override
    {
        if (SystemStats::getEnvironmentVariable ("PB_DEMO", {}) == "1")
            loadDemo();
        return new rebalance::Editor (*this, dsp.meter);
    }

    void prepareDsp (double newSampleRate, int maxBlockSize, int numChannels) override
    {
        dsp.prepare (newSampleRate, maxBlockSize, numChannels);
        setDspLatency (dsp.getLatency());
    }

    void resetDsp() override { dsp.reset(); }

    void processDsp (AudioBuffer<float>& buffer) override { dsp.process (buffer, settings()); }

private:
    RebalanceDsp::Settings settings() const
    {
        RebalanceDsp::Settings s;
        for (int i = 0; i < 3; ++i)
            s.gainDb[(size_t) i] = gain[(size_t) i]->load();
        for (int i = 0; i < 4; ++i)
        {
            s.solo[(size_t) i] = solo[(size_t) i]->load() > 0.5f;
            s.mute[(size_t) i] = mute[(size_t) i]->load() > 0.5f;
        }
        s.sharpness = sharp->load();
        s.bassHz = bassHz->load();
        s.outputDb = output->load();
        return s;
    }

    void loadDemo()
    {
        const auto set = [this] (const String& id, float v)
        {
            if (auto* p = params.getParameter (id))
                p->setValueNotifyingHost (p->convertTo0to1 (v));
        };
        set ("vocals", 3.0f);
        set ("drums", -2.0f);
        dsp.prepare (48000.0, 512, 2);
        auto mix = testmix::make (48000.0, 14.0);
        const auto s = settings();
        for (int start = 0; start + 512 <= mix.mix.getNumSamples(); start += 512)
        {
            AudioBuffer<float> view (mix.mix.getArrayOfWritePointers(), 2, start, 512);
            dsp.process (view, s);
        }
    }

    std::array<std::atomic<float>*, 3> gain {};
    std::array<std::atomic<float>*, 4> solo {}, mute {};
    std::atomic<float>* sharp = nullptr, *bassHz = nullptr, *output = nullptr;
    RebalanceDsp dsp;
};

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RebalanceProcessor(); }
