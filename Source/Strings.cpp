// FH Rebalance: Wörterbuch Englisch/Deutsch (Schlüssel, Englisch, Deutsch). Anleitung: PB Kit\I18N.md.
#include "PbI18n.h"

const pb::i18n::Table& pb::i18n::pluginStrings()
{
    static const Table table {
        // Parameter (Host und Editor)
        { "param.vocals",     "Vocals",          "Gesang" },
        { "param.bass",       "Bass",            "Bass" },
        { "param.drums",      "Drums",           "Drums" },
        { "param.soloVocals", "Solo Vocals",     "Solo Gesang" },
        { "param.soloBass",   "Solo Bass",       "Solo Bass" },
        { "param.soloDrums",  "Solo Drums",      "Solo Drums" },
        { "param.soloRest",   "Solo Other",      "Solo Rest" },
        { "param.muteVocals", "Mute Vocals",     "Gesang stumm" },
        { "param.muteBass",   "Mute Bass",       "Bass stumm" },
        { "param.muteDrums",  "Mute Drums",      "Drums stumm" },
        { "param.muteRest",   "Mute Other",      "Rest stumm" },
        { "param.sharp",      "Separation",      "Trennschärfe" },
        { "param.bassHz",     "Bass Up To",      "Bass bis" },
        { "param.output",     "Output",          "Output" },

        // Anzeige
        { "stem.vocals",        "Vocals",        "Gesang" },
        { "stem.bass",          "Bass",          "Bass" },
        { "stem.drums",         "Drums",         "Drums" },
        { "stem.rest",          "Other",         "Rest" },
        { "label.shareHistory", "Share of the mix", "Anteil am Mix" },
        { "label.now",          "now",           "jetzt" },
        { "label.auto",         "auto",          "auto" },
        { "hint.faders",        "Drag a fader to rebalance the stem · double-click resets · Other follows the remaining mix",
                                "Fader ziehen mischt den Stem neu · Doppelklick setzt zurück · Rest folgt dem übrigen Mix" },
        { "tip.fader",   "Level of this stem in the mix, ±12 dB (double-click = 0 dB)",
                         "Pegel des Stems im Mix, ±12 dB (Doppelklick = 0 dB)" },
        { "tip.other",   "Other follows the remaining mix automatically", "Rest folgt automatisch dem übrigen Mix" },
        { "tip.sharp",   "Separation: how sharply the stems are told apart", "Trennschärfe: wie scharf die Stems getrennt werden" },
        { "tip.bassHz",  "Bass up to: upper limit of the bass stem", "Bass bis: obere Grenze des Bass-Stems" },
        { "tip.solo",    "Solo: hear only this stem (Ctrl-click: several at once)",
                         "Solo: nur diesen Stem hören (Strg-Klick: mehrere zugleich)" },
        { "tip.mute",    "Mute this stem", "Diesen Stem stummschalten" },
        { "tip.share",   "Share of this stem in the mix: bar = after rebalancing, line = original",
                         "Anteil des Stems am Mix: Balken = nach dem Neumischen, Strich = Original" },
        { "tip.history", "Share of each stem in the original mix over the last 12 seconds",
                         "Anteil jedes Stems am Original über die letzten 12 Sekunden" },

        // Preset-Kategorien und -Namen
        { "Üben",                  "Practice",          "Üben" },
        { "preset.vocalLift",      "Vocal Lift",        "Gesang etwas vor" },
        { "preset.vocalForward",   "Vocal Forward",     "Gesang nach vorn" },
        { "preset.vocalBack",      "Vocal Back",        "Gesang zurück" },
        { "preset.bassWarm",       "Warmer Bass",       "Bass wärmer" },
        { "preset.bassLean",       "Leaner Bass",       "Bass schlanker" },
        { "preset.drumsPunch",     "Drum Punch",        "Drums mit Druck" },
        { "preset.drumsSoft",      "Softer Drums",      "Drums sanfter" },
        { "preset.masterBalance",  "Master Balance",    "Master ausgewogen" },
        { "preset.masterClub",     "Club Master",       "Master für den Club" },
        { "preset.instrumental",   "Instrumental",      "Instrumental" },
        { "preset.acapella",       "A Cappella",        "A cappella" },
        { "preset.noDrums",        "No Drums",          "Ohne Drums" },
    };
    return table;
}
