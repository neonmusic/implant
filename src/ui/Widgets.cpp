#include "Widgets.h"

using namespace ImplantColours;

namespace ImplantWidgets
{
    namespace
    {
        // Riporta una manopola della DAW al valore di serie (come un gesto dell'utente: la DAW lo registra)
        void resetToDefault (juce::AudioProcessorValueTreeState& state, const juce::String& id)
        {
            if (auto* p = state.getParameter (id))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->getDefaultValue());
                p->endChangeGesture();
            }
        }

        juce::String defaultText (juce::AudioProcessorValueTreeState& state, const juce::String& id)
        {
            if (auto* p = state.getParameter (id))
                return p->getText (p->getDefaultValue(), 32) + juce::String (p->getLabel().isNotEmpty() ? " " + p->getLabel() : "");

            return {};
        }
    }

    // ---------------- Knob ----------------

    Knob::Knob (juce::AudioProcessorValueTreeState& stateToUse, const juce::String& paramId, const juce::String& labelToUse, float radiusToUse, bool showValueToUse)
        : state (stateToUse), id (paramId), label (labelToUse), radius (radiusToUse), showValue (showValueToUse)
    {
        dial.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        dial.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        dial.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        dial.setMouseDragSensitivity (220);
        dial.setVelocityBasedMode (false);
        dial.onValueChange = [this] { repaint(); };
        addAndMakeVisible (dial);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, id, dial);

        if (auto* p = state.getParameter (id))
        {
            dial.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
            dial.setTooltip (p->getName (64) + " · double-click or right-click to reset");
        }
    }

    void Knob::placeAt (juce::Point<float> centre)
    {
        const auto size = (radius + 14.0f) * 2.0f;
        setBounds (juce::Rectangle<float> (size + 16.0f, size + (showValue ? 38.0f : 22.0f)).withPosition (centre.x - size * 0.5f - 8.0f, centre.y - size * 0.5f)
                       .getSmallestIntegerContainer());
    }

    void Knob::resized()
    {
        const auto size = (int) std::ceil ((radius + 14.0f) * 2.0f);
        dial.setBounds ((getWidth() - size) / 2, 0, size, size);
    }

    void Knob::paint (juce::Graphics& g)
    {
        const auto x = (float) getWidth() * 0.5f, labelY = (float) dial.getBottom() - 1.0f;
        ImplantDraw::text (g, label, x, labelY + 4.0f, 10.5f, textDim, juce::Justification::centred, 0.12f);

        if (showValue)
        {
            auto value = dial.getTextFromValue (dial.getValue());

            if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (state.getParameter (id)); p != nullptr && p->getLabel().isNotEmpty())
                value << " " << p->getLabel();

            g.setFont (ImplantDraw::mono (12.5f));
            g.setColour (text.withAlpha (0.9f));
            g.drawText (value, juce::Rectangle<float> (-10.0f, labelY + 8.0f, (float) getWidth() + 20.0f, 16.0f), juce::Justification::centred, false);
        }
    }

    void Knob::Dial::mouseDown (const juce::MouseEvent& e)
    {
        if (e.mods.isPopupMenu())
            owner.showMenu();
        else
            juce::Slider::mouseDown (e);
    }

    void Knob::showMenu()
    {
        juce::PopupMenu menu;
        menu.addSectionHeader (state.getParameter (id)->getName (64) + ": " + dial.getTextFromValue (dial.getValue()));
        menu.addItem ("Reset to " + defaultText (state, id), [this] { resetToDefault (state, id); });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    }

    // ---------------- Fader ----------------

    Fader::Fader (juce::AudioProcessorValueTreeState& stateToUse, const juce::String& paramId, const juce::String& labelToUse, const juce::String&)
        : state (stateToUse), id (paramId), label (labelToUse)
    {
        track.setSliderStyle (juce::Slider::LinearVertical);
        track.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        track.setMouseDragSensitivity (200);
        track.onValueChange = [this] { repaint(); };
        addAndMakeVisible (track);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, id, track);

        if (auto* p = state.getParameter (id))
        {
            track.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
            track.setTooltip (p->getName (64) + " · double-click or right-click to reset");
        }
    }

    void Fader::resized()
    {
        track.setBounds (getLocalBounds().withTrimmedBottom (30));
    }

    void Fader::paint (juce::Graphics& g)
    {
        const auto x = (float) getWidth() * 0.5f, y = (float) track.getBottom();
        ImplantDraw::text (g, label, x, y + 14.0f, 12.0f, text, juce::Justification::centred, 0.1f, true);
        auto value = track.getTextFromValue (track.getValue()).replace (" ms", "").replace (" s", "s");
        g.setFont (ImplantDraw::mono (12.0f));
        g.setColour (textDim);
        g.drawText (value, juce::Rectangle<float> (-8.0f, y + 18.0f, (float) getWidth() + 16.0f, 15.0f), juce::Justification::centred, false);
    }

    void Fader::Track::mouseDown (const juce::MouseEvent& e)
    {
        if (e.mods.isPopupMenu())
            owner.showMenu();
        else
            juce::Slider::mouseDown (e);
    }

    void Fader::showMenu()
    {
        juce::PopupMenu menu;
        menu.addSectionHeader (state.getParameter (id)->getName (64) + ": " + track.getTextFromValue (track.getValue()));
        menu.addItem ("Reset to " + defaultText (state, id), [this] { resetToDefault (state, id); });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    }

    // ---------------- LedButton ----------------

    LedButton::LedButton (juce::AudioProcessorValueTreeState& state, const juce::String& paramId, const juce::String& labelToUse, Glyph glyphToUse)
        : juce::Button (labelToUse), label (labelToUse), glyph (glyphToUse)
    {
        setClickingTogglesState (true);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, paramId, *this);

        if (auto* p = state.getParameter (paramId))
            setTooltip (p->getName (64));
    }

    void LedButton::mouseDown (const juce::MouseEvent& e)
    {
        if (! e.mods.isPopupMenu())
        {
            juce::Button::mouseDown (e);
            return;
        }

        juce::PopupMenu menu;
        menu.addSectionHeader (getTooltip());
        menu.addItem ("On", true, getToggleState(), [this] { setToggleState (true, juce::sendNotification); });
        menu.addItem ("Off", true, ! getToggleState(), [this] { setToggleState (false, juce::sendNotification); });
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    }

    void LedButton::paintButton (juce::Graphics& g, bool highlighted, bool)
    {
        const auto on = getToggleState();
        auto r = getLocalBounds().toFloat().reduced (1.0f, 1.0f).withTrimmedBottom (2.0f);

        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (r.translated (1.0f, 3.0f), 2.0f);
        juce::ColourGradient face (juce::Colour (0xff211c2e), 0.0f, r.getY(), juce::Colour (0xff121019), 0.0f, r.getBottom(), false);
        g.setGradientFill (face);
        g.fillRoundedRectangle (r, 2.0f);

        if (on)
        {
            g.setColour (violet.withAlpha (0.13f));
            g.fillRoundedRectangle (r, 2.0f);
            g.setColour (violet.withAlpha (0.25f));
            g.drawRoundedRectangle (r.expanded (1.5f), 3.0f, 2.0f);
        }

        g.setColour (on ? violet : (highlighted ? line.brighter (0.3f) : line));
        g.drawRoundedRectangle (r, 2.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRect (r.getX() + 4.0f, r.getY() + 4.0f, r.getWidth() - 8.0f, 1.0f);

        if (glyph != Glyph::none)
        {
            const auto gw = 24.0f, gh = 12.0f, gx = r.getCentreX() - gw * 0.5f, gy = r.getCentreY() - gh * 0.5f;
            juce::Path p;

            switch (glyph)
            {
                case Glyph::triangle:
                    p.startNewSubPath (gx, gy + gh); p.lineTo (gx + gw * 0.5f, gy); p.lineTo (gx + gw, gy + gh);
                    break;
                case Glyph::sawtooth:
                    p.startNewSubPath (gx, gy + gh); p.lineTo (gx + gw * 0.5f, gy); p.lineTo (gx + gw * 0.5f, gy + gh); p.lineTo (gx + gw, gy); p.lineTo (gx + gw, gy + gh);
                    break;
                case Glyph::pulse:
                    p.startNewSubPath (gx, gy + gh); p.lineTo (gx, gy); p.lineTo (gx + gw * 0.4f, gy); p.lineTo (gx + gw * 0.4f, gy + gh);
                    p.lineTo (gx + gw, gy + gh); p.lineTo (gx + gw, gy);
                    break;
                case Glyph::noise:
                {
                    static constexpr float shape[] { 0.5f, 0.1f, 0.9f, 0.3f, 0.7f, 0.0f, 1.0f, 0.4f, 0.8f, 0.2f, 0.6f };
                    p.startNewSubPath (gx, gy + gh * shape[0]);

                    for (int i = 1; i < 11; ++i)
                        p.lineTo (gx + gw * (float) i / 10.0f, gy + gh * shape[i]);
                    break;
                }
                case Glyph::none:
                    break;
            }

            if (on)
                ImplantDraw::glowStroke (g, p, violetLight, 1.5f);
            else
            {
                g.setColour (juce::Colour (0xff4a4360));
                g.strokePath (p, juce::PathStrokeType (1.5f));
            }
        }
        else
        {
            ImplantDraw::text (g, label, r.getCentreX(), r.getCentreY() + 4.0f, 10.0f, on ? ImplantColours::text : textDim, juce::Justification::centred, 0.08f);
        }

        // il piccolo LED in alto a destra
        const auto lx = r.getRight() - 6.0f, ly = r.getY() + 6.0f;

        if (on)
        {
            g.setColour (violet.withAlpha (0.35f));
            g.fillEllipse (lx - 4.0f, ly - 4.0f, 8.0f, 8.0f);
        }

        g.setColour (on ? violet : line);
        g.fillEllipse (lx - 2.0f, ly - 2.0f, 4.0f, 4.0f);
    }

    // ---------------- Light ----------------

    Light::Light (const juce::Colour& colourToUse, std::function<float()> levelToUse, const juce::String& labelToUse, bool labelBelowToUse)
        : colour (&colourToUse), level (std::move (levelToUse)), label (labelToUse), labelBelow (labelBelowToUse)
    {
        setInterceptsMouseClicks (false, false);
    }

    void Light::refresh()
    {
        const auto now = level ? level() : 0.0f;

        if (std::abs (now - shown) > 0.01f)
        {
            shown = now;
            repaint();
        }
    }

    void Light::mouseDown (const juce::MouseEvent&)
    {
        if (onClick)
            onClick();
    }

    void Light::paint (juce::Graphics& g)
    {
        const auto x = labelBelow ? (float) getWidth() * 0.5f : 18.0f, y = 18.0f;
        ImplantDraw::led (g, x, y, *colour, std::max (0.0f, shown));

        if (label.isNotEmpty())
        {
            const auto on = shown > 0.02f;

            if (labelBelow)
                ImplantDraw::text (g, label, x, y + 21.0f, 9.5f, on ? text : textDim, juce::Justification::centred, 0.1f);
            else
                ImplantDraw::text (g, label, x + 12.0f, y + 4.0f, 10.0f, on ? text : textDim, juce::Justification::left, 0.14f);
        }
    }
}
