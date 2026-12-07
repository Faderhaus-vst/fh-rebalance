#pragma once

// FH Rebalance im Look der FH Profi-Linie (kit/FhPro.h). Vorlage: profi-linie-handoff, Abschnitt "FH Rebalance",
// mockups/quelle/Rebalance.dc.html (Maße in Design-Pixeln des Inhalts 960 x 520).
//
//   links   "Share of the mix": Anteile der Stems im Original als gestapelte Flächen über die letzten 12 s
//           (von unten Other, Bass, Drums, Vocals), "now" rechts
//   rechts  Mini-Mischpult: je Stem Anteil nach dem Neumischen (groß), Pegelbalken (Anteil nachher, Strich = vorher),
//           Fader (senkrecht ziehen, Doppelklick = 0 dB), dB-Wert, S und M. Other steht auf "auto".
//   unten   Konsole: Separation als Ring, Bass up to, Output

#include "FhPro.h"
#include "RebalanceDsp.h"

namespace rebalance
{
    namespace pro = pb::pro;
    using juce::Colour;
    using juce::Point;
    using juce::Rectangle;

    constexpr int numStems = RebalanceDsp::numStems;
    inline const char* const gainIds[] = { "vocals", "bass", "drums", nullptr };
    inline const char* const soloIds[] = { "soloVocals", "soloBass", "soloDrums", "soloRest" };
    inline const char* const muteIds[] = { "muteVocals", "muteBass", "muteDrums", "muteRest" };
    inline const char* const stemKeys[] = { "stem.vocals", "stem.bass", "stem.drums", "stem.rest" };

    /** Stemfarben (Mockup SC): Vocals Gold, Bass = Akzent (Violett), Drums Rot, Other Grau. */
    inline Colour stemColour (int s, const pro::Look& look)
    {
        if (s == 1)
            return look.acc();
        static const juce::uint32 dark[] = { 0xfff4b66a, 0, 0xffff8a7a, 0xff9aa3ae };
        static const juce::uint32 light[] = { 0xff955a10, 0, 0xffb23a2a, 0xff5e656e };
        auto c = Colour (look.dark ? dark[s] : light[s]);
        return look.bypassed ? c.withSaturation (c.getSaturation() * 0.2f) : c;
    }

    //==============================================================================
    /** Verlauf "Share of the mix" (0..580 x 0..360). */
    class History : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        explicit History (RebalanceDsp::Meter& m) : meter (m)   { pb::setTooltipKey (*this, "tip.history"); }

        void paint (juce::Graphics& g) override
        {
            const auto& look = pro::lookOf (*this);
            const auto& T = look.tokens();
            constexpr float x0 = 20.0f, x1 = 566.0f, y0 = 34.0f, y1 = 340.0f;

            const auto small = pro::font (10.0f, pro::Weight::semiBold, 0.0f, true);
            for (float v : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
            {
                const float y = y1 - v * (y1 - y0);
                g.setColour (T.grid);
                g.fillRect (Rectangle<float> (x0, y - 0.5f, x1 - x0, 1.0f));
            }
            pro::drawText (g, pro::upper (pb::tr ("label.shareHistory")), { x0, 10.0f, 400.0f, pro::lineHeight (9.5f) },
                           pro::font (9.5f, pro::Weight::bold, 0.14f), T.muted, juce::Justification::centredLeft);
            pro::drawText (g, pro::fmt::realMinus ("-12 s"), { x0, y1 + 4.0f, 80.0f, pro::lineHeight (10.0f) }, small, T.faint,
                           juce::Justification::centredLeft);
            pro::drawText (g, pb::tr ("label.now"), { x1 - 84.0f, y1 + 4.0f, 80.0f, pro::lineHeight (10.0f) }, small, T.faint,
                           juce::Justification::centredRight);

            // gestapelt von unten: Other, Bass, Drums, Vocals
            const unsigned pos = meter.historyPos.load (std::memory_order_acquire);
            constexpr int n = RebalanceDsp::historyLength;
            const int count = (int) juce::jmin ((unsigned) n, pos);
            if (count >= 2)
            {
                const int order[] = { 3, 1, 2, 0 };
                std::array<float, n> base {};
                const float dx = (x1 - x0) / (float) (n - 1);
                const float start = x1 - dx * (float) (count - 1);
                for (int s : order)
                {
                    std::array<float, n> next {};
                    for (int i = 0; i < count; ++i)
                    {
                        const unsigned idx = (pos - (unsigned) count + (unsigned) i) % (unsigned) n;
                        next[(size_t) i] = base[(size_t) i] + juce::jlimit (0.0f, 1.0f, meter.history[(size_t) s][idx].load (std::memory_order_relaxed));
                    }
                    juce::Path area, top;
                    for (int i = 0; i < count; ++i)
                    {
                        const Point<float> p (start + dx * (float) i, y1 - (y1 - y0) * juce::jmin (1.0f, next[(size_t) i]));
                        if (i == 0) { area.startNewSubPath (p); top.startNewSubPath (p); }
                        else        { area.lineTo (p); top.lineTo (p); }
                    }
                    for (int i = count - 1; i >= 0; --i)
                        area.lineTo (start + dx * (float) i, y1 - (y1 - y0) * juce::jmin (1.0f, base[(size_t) i]));
                    area.closeSubPath();
                    const auto c = stemColour (s, look);
                    g.setColour (c.withAlpha (look.dark ? (s == 3 ? 0.22f : 0.42f) : (s == 3 ? 0.18f : 0.32f)));
                    g.fillPath (area);
                    g.setColour (c);
                    g.strokePath (top, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                    base = next;
                }
            }

            for (float v : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
                pro::drawText (g, pro::fmt::percent (v * 100.0f), { x1 - 6.0f - 60.0f, y1 - v * (y1 - y0) - 14.0f, 60.0f, pro::lineHeight (10.0f) },
                               small, T.faint, juce::Justification::centredRight);

            g.setColour (T.text.withAlpha (0.5f));
            g.fillRect (Rectangle<float> (566.0f, 34.0f, 2.0f, 306.0f));
        }

    private:
        RebalanceDsp::Meter& meter;
    };

    //==============================================================================
    /** Fader eines Stems: Spur 4 px, Füllung von 0 dB zur Kappe in Stemfarbe, Kappe 36 x 22. Feld 64 x 196. */
    class Fader : public pro::Control
    {
    public:
        Fader (juce::AudioProcessorValueTreeState& p, const juce::String& id, int stemIndex) : pro::Control (p, id), stem (stemIndex)
        {
            setDragAxis (Axis::vertical, travel);
            setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        }

        static constexpr float height = 196.0f, travel = 174.0f;

        Point<int> preferredSize() const override   { return { 64, (int) height }; }

        void paint (juce::Graphics& g) override
        {
            const auto& look = pro::lookOf (*this);
            const auto& T = look.tokens();
            const auto col = stemColour (stem, look);
            const float t = juce::jlimit (0.0f, 1.0f, ref().value01());
            const float yCap = (1.0f - t) * (height - 22.0f);

            g.setColour (T.track);
            g.fillRoundedRectangle ({ 34.0f, 11.0f, 4.0f, height - 22.0f }, 2.0f);
            g.setColour (T.faint);
            g.fillRect (Rectangle<float> (26.0f, std::round (height * 0.5f - 0.5f), 20.0f, 1.0f));
            const float a = juce::jmin (height * 0.5f, yCap + 11.0f), b = juce::jmax (height * 0.5f, yCap + 11.0f);
            if (b - a > 0.5f)
            {
                g.setColour (col);
                g.fillRoundedRectangle ({ 34.0f, a, 4.0f, b - a }, 2.0f);
            }

            const auto cap = Rectangle<float> (18.0f, yCap, 36.0f, 22.0f);
            juce::Path capPath;
            capPath.addRoundedRectangle (cap, 7.0f);
            juce::DropShadow (juce::Colours::black.withAlpha (look.dark ? 0.5f : 0.18f), 6, { 0, 3 }).drawForPath (g, capPath);
            g.setGradientFill (juce::ColourGradient::vertical (look.dark ? Colour (0xff4a4f57) : juce::Colours::white, cap.getY(),
                                                               look.dark ? Colour (0xff24272c) : Colour (0xffdadde2), cap.getBottom()));
            g.fillPath (capPath);
            g.setColour (look.dark ? juce::Colours::white.withAlpha (isHovered() || isDragging() ? 0.24f : 0.12f)
                                   : juce::Colours::black.withAlpha (isHovered() || isDragging() ? 0.3f : 0.18f));
            g.strokePath (capPath, juce::PathStrokeType (1.0f));
            g.setColour (col);
            g.fillRoundedRectangle (Rectangle<float> (22.0f, 2.0f).withCentre (cap.getCentre()), 1.0f);
        }

    private:
        bool hitsHandle (Point<float> p) const override   { return p.x >= 14.0f && p.x <= 58.0f; }
        int stem;
    };

    //==============================================================================
    /** S- oder M-Knopf 28 x 22. Solo exklusiv, mit Strg mehrere zusammen. */
    class StemButton : public juce::Component,
                       public juce::SettableTooltipClient,
                       private juce::AudioProcessorParameter::Listener,
                       private juce::AsyncUpdater
    {
    public:
        StemButton (juce::AudioProcessorValueTreeState& p, int stemIndex, bool isSolo)
            : params (p), param (p, isSolo ? soloIds[stemIndex] : muteIds[stemIndex]), stem (stemIndex), solo (isSolo)
        {
            if (param.get() != nullptr)
                param.get()->addListener (this);
            pb::setTooltipKey (*this, solo ? "tip.solo" : "tip.mute");
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
        }

        ~StemButton() override
        {
            cancelPendingUpdate();
            if (param.get() != nullptr)
                param.get()->removeListener (this);
        }

        void paint (juce::Graphics& g) override
        {
            const auto& look = pro::lookOf (*this);
            const auto& T = look.tokens();
            const bool on = param.value01() > 0.5f;
            auto c = solo ? (look.dark ? Colour (0xfff4d35e) : Colour (0xff8a6a00)) : (look.dark ? Colour (0xffff6b6b) : Colour (0xffb42318));
            if (look.bypassed)
                c = c.withSaturation (c.getSaturation() * 0.2f);
            const auto r = getLocalBounds().toFloat().reduced (0.5f);
            if (on)
            {
                g.setColour (c);
                g.fillRoundedRectangle (r, 6.0f);
            }
            else if (isMouseOver())
            {
                g.setColour (T.ctrl);
                g.fillRoundedRectangle (r, 6.0f);
            }
            g.setColour (on ? c : T.line2);
            g.drawRoundedRectangle (r, 6.0f, 1.0f);
            pro::drawText (g, solo ? "S" : "M", getLocalBounds().toFloat(), pro::font (11.0f, pro::Weight::bold),
                           on ? (look.dark ? Colour (0xff111111) : juce::Colours::white) : T.muted);
        }

        void mouseEnter (const juce::MouseEvent&) override  { repaint(); }
        void mouseExit (const juce::MouseEvent&) override   { repaint(); }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (! e.mouseWasClicked())
                return;
            const bool on = param.value01() < 0.5f;
            if (solo && ! e.mods.isCommandDown())
                for (int o = 0; o < numStems; ++o)
                    if (o != stem)
                    {
                        pro::ParamRef other (params, soloIds[o]);
                        if (other.value01() > 0.5f)
                            other.setOnce01 (0.0f);
                    }
            param.setOnce01 (on ? 1.0f : 0.0f);
        }

    private:
        void parameterValueChanged (int, float) override  { triggerAsyncUpdate(); }
        void parameterGestureChanged (int, bool) override {}
        void handleAsyncUpdate() override                  { repaint(); }
        juce::AudioProcessorValueTreeState& params;
        pro::ParamRef param;
        int stem;
        bool solo;
    };

    //==============================================================================
    /** Kanalzug: Name, Anteil, Pegelbalken + Fader, dB-Wert, S und M (Spalte 72 breit, oben 24). */
    class Strip : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Strip (juce::AudioProcessorValueTreeState& p, int stemIndex)
            : params (p), stem (stemIndex), soloBtn (p, stemIndex, true), muteBtn (p, stemIndex, false),
              mute (p, muteIds[stemIndex])
        {
            if (gainIds[stem] != nullptr)
            {
                fader = std::make_unique<Fader> (p, gainIds[stem], stem);
                fader->setTooltipKey ("tip.fader");
                addAndMakeVisible (*fader);
                gain = std::make_unique<pro::ParamRef> (p, gainIds[stem]);
            }
            addAndMakeVisible (soloBtn);
            addAndMakeVisible (muteBtn);
            setInterceptsMouseClicks (true, true);
        }

        static constexpr int width = 84;   // Spalte 72 + je 6 Rand für lange Namen
        float shareOut = 0.0f, shareIn = 0.0f;

        bool isMuted() const     { return mute.value01() > 0.5f; }
        float faderTop() const   { return pro::lineHeight (10.5f) + 26.0f + 6.0f; }

        void resized() override
        {
            const int ft = juce::roundToInt (faderTop());
            if (fader != nullptr)
                fader->setBounds (10, ft, 64, (int) Fader::height);
            const int by = ft + (int) Fader::height + 6 + juce::roundToInt (pro::lineHeight (12.0f)) + 8;
            soloBtn.setBounds (width / 2 - 31, by, 28, 22);
            muteBtn.setBounds (width / 2 + 3, by, 28, 22);
        }

        void paint (juce::Graphics& g) override
        {
            const auto& look = pro::lookOf (*this);
            const auto& T = look.tokens();
            const auto col = stemColour (stem, look);
            const float w = (float) width;

            pro::drawText (g, pro::upper (pb::tr (stemKeys[stem])), { 0.0f, 0.0f, w, pro::lineHeight (10.5f) },
                           pro::font (10.5f, pro::Weight::bold, 0.16f), col);
            pro::drawText (g, pro::fmt::percent (std::round (shareOut * 100.0f)), { 0.0f, pro::lineHeight (10.5f), w, 26.0f },
                           pro::font (22.0f, pro::Weight::bold, 0.0f, true), T.text);

            // Pegelbalken: Anteil nachher (Füllung), vorher (Strich)
            const float ft = faderTop();
            const auto bar = Rectangle<float> (16.0f, ft, 6.0f, Fader::height);
            g.setColour (T.track);
            g.fillRoundedRectangle (bar, 3.0f);
            const float lvl = juce::jmin (1.0f, shareOut * 2.2f);
            if (lvl > 0.0f)
            {
                g.setColour (col.withAlpha (0.85f));
                g.fillRoundedRectangle (bar.withTop (bar.getBottom() - lvl * Fader::height), 3.0f);
            }
            const float before = juce::jmin (1.0f, shareIn * 2.2f);
            if (before > 0.01f)
            {
                g.setColour (T.text.withAlpha (0.8f));
                g.fillRect (Rectangle<float> (bar.getX() - 2.0f, bar.getBottom() - before * Fader::height - 0.75f, 10.0f, 1.5f));
            }

            const float vy = ft + Fader::height + 6.0f;
            if (gain != nullptr)
                pro::drawText (g, gain->text(), { 0.0f, vy, w, pro::lineHeight (12.0f) }, pro::font (12.0f, pro::Weight::bold, 0.0f, true),
                               fader != nullptr && fader->isDragging() ? look.accText() : T.text);
            else
                pro::drawText (g, pb::tr ("label.auto"), { 0.0f, vy, w, pro::lineHeight (12.0f) }, pro::font (12.0f, pro::Weight::bold),
                               T.faint);
        }

        juce::String getTooltip() override
        {
            const auto p = getMouseXYRelative().toFloat();
            if (p.x < 26.0f && p.y > faderTop())
                return pb::tr ("tip.share");
            return gain == nullptr ? pb::tr ("tip.other") : juce::String();
        }

    private:
        juce::AudioProcessorValueTreeState& params;
        int stem;
        std::unique_ptr<Fader> fader;
        std::unique_ptr<pro::ParamRef> gain;
        StemButton soloBtn, muteBtn;
        pro::ParamRef mute;
    };

    //==============================================================================
    /** Kasten des Mischpults (590, 10, 356 x 340). */
    class MixerBox : public juce::Component
    {
    public:
        MixerBox()   { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics& g) override
        {
            const auto& look = pro::lookOf (*this);
            const auto b = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (look.dark ? Colour (12, 14, 16).withAlpha (0.55f) : juce::Colours::white.withAlpha (0.7f));
            g.fillRoundedRectangle (b, 12.0f);
            g.setColour (look.tokens().line2);
            g.drawRoundedRectangle (b, 12.0f, 1.0f);
        }
    };

    //==============================================================================
    class Editor : public pro::Editor
    {
    public:
        Editor (pb::Processor& p, RebalanceDsp::Meter& m)
            : pro::Editor (p, pro::accentFor ("Rebalance")), meter (m), history (m),
              separation (p.params, "sharp"), bassHz (p.params, "bassHz", 64), output (p.params, "output", 64)
        {
            auto& c = content();
            c.addAndMakeVisible (history);
            c.addAndMakeVisible (box);
            for (int i = 0; i < numStems; ++i)
            {
                strips[(size_t) i] = std::make_unique<Strip> (p.params, i);
                c.addAndMakeVisible (*strips[(size_t) i]);
            }
            c.addAndMakeVisible (shade);
            c.addAndMakeVisible (separation);
            c.addAndMakeVisible (bassHz);
            c.addAndMakeVisible (output);
            separation.setTooltipKey ("tip.sharp");
            bassHz.setTooltipKey ("tip.bassHz");
            setHintKey ("hint.faders");
            layoutContent();
            tick();
        }

    protected:
        void layoutContent() override
        {
            // Konsole: 152 hoch am unteren Rand (Oberkante 368), Maße aus Rebalance.dc.html
            constexpr int top = contentH - 152;
            history.setBounds (0, 0, 580, 360);
            box.setBounds (590, 10, 356, 340);
            for (int i = 0; i < numStems; ++i)
                strips[(size_t) i]->setBounds (606 + i * 84, 24, Strip::width, 320);
            shade.setBounds (0, top, designW, 152);
            separation.setTopCentre (480, top + 2);
            bassHz.setTopCentre (330, top + 60 - 38);
            output.setTopCentre (630, top + 60 - 38);
        }

        void tick() override
        {
            for (int i = 0; i < numStems; ++i)
            {
                auto& s = *strips[(size_t) i];
                s.setAlpha (s.isMuted() ? 0.45f : 1.0f);
                s.shareOut = meter.shareOut[(size_t) i].load (std::memory_order_relaxed);
                s.shareIn = meter.shareIn[(size_t) i].load (std::memory_order_relaxed);
                s.repaint();
            }
            history.repaint();
        }

    private:
        RebalanceDsp::Meter& meter;
        History history;
        MixerBox box;
        std::array<std::unique_ptr<Strip>, numStems> strips;
        pro::ConsoleShade shade;
        pro::RingKnob separation;
        pro::Knob bassHz, output;
    };
}
