#include "ImplantLook.h"

using namespace ImplantColours;

namespace ImplantDraw
{
    juce::Font font (float size, bool bold)
    {
        return juce::Font (juce::FontOptions ("Noto Sans", size, bold ? juce::Font::bold : juce::Font::plain));
    }

    juce::Font mono (float size)
    {
        return juce::Font (juce::FontOptions ("DejaVu Sans Mono", size, juce::Font::plain));
    }

    void text (juce::Graphics& g, const juce::String& s, float x, float y, float size, juce::Colour colour, juce::Justification justification,
               float spacing, bool bold)
    {
        size *= textScale;
        auto f = font (size, bold).withExtraKerningFactor (spacing);
        g.setFont (f);
        g.setColour (colour);
        const auto width = juce::GlyphArrangement::getStringWidth (f, s) + 4.0f;
        auto left = x;

        if (justification.testFlags (juce::Justification::horizontallyCentred))  left = x - width * 0.5f;
        else if (justification.testFlags (juce::Justification::right))          left = x - width;

        g.drawText (s, juce::Rectangle<float> (left, y - size, width, size * 1.4f), juce::Justification::centredLeft, false);
    }

    void hud (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, juce::Colour corners)
    {
        g.setColour (line);
        g.drawRect (r, 1.0f);
        constexpr float s = 12.0f;

        for (const auto& [corner, dx, dy] : { std::tuple { r.getTopLeft(), 1.0f, 1.0f }, std::tuple { r.getTopRight(), -1.0f, 1.0f },
                                             std::tuple { r.getBottomLeft(), 1.0f, -1.0f }, std::tuple { r.getBottomRight(), -1.0f, -1.0f } })
        {
            juce::Path p;
            p.startNewSubPath (corner.x, corner.y + dy * s);
            p.lineTo (corner);
            p.lineTo (corner.x + dx * s, corner.y);
            glowStroke (g, p, corners, 2.0f);
        }

        if (title.isNotEmpty())
            text (g, title, r.getX() + 14.0f, r.getY() + 22.0f, 11.5f, violetLight, juce::Justification::left, 0.28f);
    }

    void screw (juce::Graphics& g, float x, float y, float radius, float angle)
    {
        softShadow (g, { x - radius, y - radius + 1.0f, radius * 2.0f, radius * 2.0f }, radius * 0.5f, 0.6f);
        juce::ColourGradient metal (juce::Colour (0xff8a8496), x - radius * 0.4f, y - radius * 0.5f, juce::Colour (0xff1a1820), x + radius, y + radius, true);
        metal.addColour (0.6, juce::Colour (0xff3a3644));
        g.setGradientFill (metal);
        g.fillEllipse (x - radius, y - radius, radius * 2.0f, radius * 2.0f);
        g.setColour (juce::Colour (0xff05040a));
        g.drawEllipse (x - radius, y - radius, radius * 2.0f, radius * 2.0f, 0.8f);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawEllipse (x - radius + 0.5f, y - radius + 0.5f, radius * 2.0f - 1.0f, radius * 2.0f - 1.0f, 0.5f);

        const auto a = juce::degreesToRadians (angle), arm = radius * 0.6f;
        g.setColour (juce::Colour (0xff0a0810));

        for (const auto turn : { 0.0f, juce::MathConstants<float>::halfPi })
            g.drawLine (x - arm * std::cos (a + turn), y - arm * std::sin (a + turn), x + arm * std::cos (a + turn), y + arm * std::sin (a + turn),
                        radius * 0.23f);
    }

    void led (juce::Graphics& g, float x, float y, juce::Colour colour, float level)
    {
        level = juce::jlimit (0.0f, 1.0f, level);

        if (level > 0.02f)
        {
            juce::ColourGradient halo (colour.withAlpha (0.38f * level), x, y, colour.withAlpha (0.0f), x + 17.0f, y, true);
            g.setGradientFill (halo);
            g.fillEllipse (x - 17.0f, y - 17.0f, 34.0f, 34.0f);
        }

        softShadow (g, { x - 6.6f, y - 5.0f, 13.2f, 13.2f }, 3.0f, 0.7f);
        juce::ColourGradient bezel (juce::Colour (0xffe2dde9), x - 2.5f, y - 3.0f, juce::Colour (0xff2a2731), x + 6.0f, y + 6.0f, true);
        bezel.addColour (0.55, juce::Colour (0xff7a7486));
        g.setGradientFill (bezel);
        g.fillEllipse (x - 6.6f, y - 6.6f, 13.2f, 13.2f);

        const auto off = colour.interpolatedWith (juce::Colour (0xff0a0810), 0.8f);
        g.setColour (off.interpolatedWith (colour, level));
        g.fillEllipse (x - 4.6f, y - 4.6f, 9.2f, 9.2f);

        if (level > 0.02f)
        {
            juce::ColourGradient hot (juce::Colours::white.withAlpha (0.95f * level), x - 0.5f, y - 0.8f, juce::Colours::white.withAlpha (0.0f), x + 3.0f, y + 3.0f, true);
            g.setGradientFill (hot);
            g.fillEllipse (x - 4.6f, y - 4.6f, 9.2f, 9.2f);
        }

        g.setColour (juce::Colours::white.withAlpha (level > 0.02f ? 0.75f : 0.35f));
        g.fillEllipse (x - 3.2f, y - 2.9f, 3.6f, 2.2f);
    }

    void glowStroke (juce::Graphics& g, const juce::Path& p, juce::Colour colour, float thickness)
    {
        for (const auto& [extra, alpha] : { std::pair { 5.0f, 0.10f }, std::pair { 3.0f, 0.18f }, std::pair { 1.5f, 0.3f } })
        {
            g.setColour (colour.withAlpha (alpha));
            g.strokePath (p, juce::PathStrokeType (thickness + extra, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void softShadow (juce::Graphics& g, juce::Rectangle<float> r, float spread, float alpha)
    {
        const auto c = r.getCentre();
        juce::ColourGradient shadow (juce::Colours::black.withAlpha (alpha), c.x, c.y, juce::Colours::black.withAlpha (0.0f),
                                     c.x + r.getWidth() * 0.5f + spread, c.y, true);
        shadow.addColour (r.getWidth() * 0.5f / (r.getWidth() * 0.5f + spread), juce::Colours::black.withAlpha (alpha * 0.7f));
        g.setGradientFill (shadow);
        g.fillEllipse (r.expanded (spread));
    }

    juce::Image brushedMetal (int width, int height)
    {
        // Righe orizzontali di grana, un po' più chiare e un po' più scure, lunghe e sottili
        juce::Image image (juce::Image::ARGB, std::max (1, width), std::max (1, height), true);
        juce::Graphics g (image);
        juce::Random random (7);

        for (int i = 0; i < width * height / 90; ++i)
        {
            const auto y = random.nextFloat() * (float) height;
            const auto x = random.nextFloat() * (float) width;
            const auto length = 20.0f + random.nextFloat() * 160.0f;
            const auto light = random.nextBool();
            g.setColour ((light ? juce::Colour (0xffc8bfe0) : juce::Colours::black).withAlpha ((light ? 0.035f : 0.10f) * brushedAmount));
            g.fillRect (x, y, length, 1.0f);
        }

        return image;
    }

    void chip (juce::Graphics& g, juce::Rectangle<float> body, int pinsPerSide, const juce::String& name, const juce::String& sub, bool ready)
    {
        const auto pinColour = ready ? juce::Colour (0xffc8c4d0) : juce::Colour (0xff5a5566);
        const auto pinWidth = body.getWidth() / (float) pinsPerSide * 0.36f, pinLength = body.getHeight() * 0.16f;

        for (int i = 0; i < pinsPerSide; ++i)
        {
            const auto x = body.getX() + body.getWidth() * ((float) i + 0.5f) / (float) pinsPerSide - pinWidth * 0.5f;
            g.setColour (pinColour);
            g.fillRect (x, body.getY() - pinLength, pinWidth, pinLength);
            g.fillRect (x, body.getBottom(), pinWidth, pinLength);
        }

        juce::ColourGradient epoxy (juce::Colour (0xff2a2830), 0.0f, body.getY(), juce::Colour (0xff0f0e13), 0.0f, body.getBottom(), false);
        epoxy.addColour (0.1, juce::Colour (0xff1b1a20));
        g.setGradientFill (epoxy);
        g.setOpacity (ready ? 1.0f : 0.55f);
        g.fillRoundedRectangle (body, 1.5f);
        g.setOpacity (1.0f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (body, 1.5f, 1.0f);

        // la tacca
        juce::Path notch;
        notch.addCentredArc (body.getX(), body.getCentreY(), body.getHeight() * 0.13f, body.getHeight() * 0.13f, 0.0f, 0.0f, juce::MathConstants<float>::pi, true);
        g.setColour (juce::Colour (0xff050407));
        g.fillPath (notch);

        const auto big = body.getHeight() * 0.27f;
        g.setColour (ready ? juce::Colour (0xffd9d5e0) : juce::Colour (0xff6a6578));
        g.setFont (mono (big).boldened());
        g.drawText (name, body.withTrimmedBottom (body.getHeight() * 0.35f).withTrimmedTop (body.getHeight() * 0.08f), juce::Justification::centredBottom, false);
        g.setColour (ready ? juce::Colour (0xff8e8a98) : juce::Colour (0xff55505f));
        g.setFont (mono (big * 0.68f));
        g.drawText (sub, body.withTrimmedTop (body.getHeight() * 0.62f), juce::Justification::centredTop, false);
    }
}

ImplantLook::ImplantLook()
{
    applySkin();
}

void ImplantLook::applySkin()
{
    using Scheme = juce::LookAndFeel_V4::ColourScheme;
    setColourScheme (Scheme { background, panel, panel, line, text, violet, juce::Colours::white, violetDark, text });
    setColour (juce::PopupMenu::backgroundColourId, background.interpolatedWith (raised, 0.6f));
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, violetDark.withAlpha (0.55f));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::TooltipWindow::backgroundColourId, background.interpolatedWith (raised, 0.6f));
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::TooltipWindow::outlineColourId, line);

    // Le finestrelle (salvare un preset, le domande)
    setColour (juce::AlertWindow::backgroundColourId, background.interpolatedWith (raised, 0.7f));
    setColour (juce::AlertWindow::textColourId, text);
    setColour (juce::AlertWindow::outlineColourId, violet);
    setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff0c0a14));
    setColour (juce::TextEditor::textColourId, text);
    setColour (juce::TextEditor::outlineColourId, line);
    setColour (juce::TextEditor::focusedOutlineColourId, violet);
    setColour (juce::TextEditor::highlightColourId, violetDark.withAlpha (0.6f));
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff0c0a14));
    setColour (juce::ComboBox::textColourId, text);
    setColour (juce::ComboBox::outlineColourId, line);
    setColour (juce::ComboBox::arrowColourId, violetLight);
    setColour (juce::TextButton::buttonColourId, raised);
    setColour (juce::TextButton::textColourOffId, text);
}

// La manopola: scala serigrafata, anello luminoso del valore, ombra, gonna, cappuccio zigrinato, indice chiaro
void ImplantLook::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float position, float startAngle, float endAngle, juce::Slider&)
{
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height);
    const auto r = std::min (bounds.getWidth(), bounds.getHeight()) * 0.5f - 14.0f;
    const auto c = bounds.getCentre();
    const auto angle = startAngle + position * (endAngle - startAngle);
    auto at = [c] (float a, float radius) { return juce::Point<float> (c.x + radius * std::sin (a), c.y - radius * std::cos (a)); };

    for (int i = 0; i <= 10; ++i)
    {
        const auto a = startAngle + (endAngle - startAngle) * (float) i / 10.0f;
        g.setColour (textDim.withAlpha (0.55f));
        g.drawLine ({ at (a, r + 9.0f), at (a, r + (i % 5 == 0 ? 13.0f : 11.0f)) }, 1.0f);
    }

    if (position > 0.003f)
    {
        juce::Path arc;
        arc.addCentredArc (c.x, c.y, r + 6.0f, r + 6.0f, 0.0f, startAngle, angle, true);
        ImplantDraw::glowStroke (g, arc, violet, 2.2f);
    }

    ImplantDraw::softShadow (g, juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c.translated (2.0f, 4.0f)), 4.0f, 0.75f);

    juce::ColourGradient skirt (juce::Colour (0xff3a3448), c.x - r * 0.3f, c.y - r * 0.5f, juce::Colour (0xff0c0a12), c.x + r, c.y + r, true);
    g.setGradientFill (skirt);
    g.fillEllipse (juce::Rectangle<float> ((r + 3.0f) * 2.0f, (r + 3.0f) * 2.0f).withCentre (c));

    juce::ColourGradient side (juce::Colour (0xff4a4458), c.x, c.y - r, juce::Colour (0xff0a090e), c.x, c.y + r, false);
    side.addColour (0.5, juce::Colour (0xff1d1a26));
    g.setGradientFill (side);
    g.fillEllipse (juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c));

    const auto ridges = std::max (18, (int) (r * 2.2f));
    g.setColour (juce::Colours::black.withAlpha (0.45f));

    for (int i = 0; i < ridges; ++i)
    {
        const auto a = juce::MathConstants<float>::twoPi * (float) i / (float) ridges;
        g.drawLine ({ at (a, r - 0.5f), at (a, r * 0.8f) }, 0.8f);
    }

    juce::ColourGradient top (juce::Colour (0xff3b3548), c.x - r * 0.25f, c.y - r * 0.35f, juce::Colour (0xff131119), c.x + r * 0.7f, c.y + r * 0.7f, true);
    top.addColour (0.7, juce::Colour (0xff1b1824));
    g.setGradientFill (top);
    g.fillEllipse (juce::Rectangle<float> (r * 1.48f, r * 1.48f).withCentre (c));
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.fillEllipse (juce::Rectangle<float> (r * 0.84f, r * 0.4f).withCentre (c.translated (-r * 0.22f, -r * 0.32f)));

    g.setColour (text);
    g.drawLine ({ at (angle, r * 0.18f), at (angle, r * 0.7f) }, r > 12.0f ? 2.0f : 1.6f);
}

// Il fader: la fessura con la scala, il cappuccio di metallo con la riga viola
void ImplantLook::drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float position, float, float,
                                    juce::Slider::SliderStyle, juce::Slider&)
{
    const auto cx = (float) x + (float) width * 0.5f;
    const auto top = (float) y + 8.0f, bottom = (float) (y + height) - 8.0f;

    g.setColour (juce::Colour (0xff030206));
    g.fillRoundedRectangle (cx - 3.0f, top, 6.0f, bottom - top, 3.0f);
    g.setColour (line);
    g.drawRoundedRectangle (cx - 3.0f, top, 6.0f, bottom - top, 3.0f, 1.0f);

    g.setColour (textDim.withAlpha (0.5f));

    for (int i = 0; i <= 5; ++i)
    {
        const auto yy = top + (bottom - top) * (float) i / 5.0f;
        g.drawLine (cx - 12.0f, yy, cx - 7.0f, yy, 1.0f);
        g.drawLine (cx + 7.0f, yy, cx + 12.0f, yy, 1.0f);
    }

    const auto cy = position;
    const auto cap = juce::Rectangle<float> (cx - 12.0f, cy - 8.0f, 24.0f, 16.0f);
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (cap.translated (1.0f, 4.0f).expanded (1.0f), 3.0f);
    juce::ColourGradient metal (juce::Colour (0xff5a5468), 0.0f, cap.getY(), juce::Colour (0xff3a3545), 0.0f, cap.getBottom(), false);
    metal.addColour (0.45, juce::Colour (0xff2a2633));
    metal.addColour (0.55, juce::Colour (0xff1a1721));
    g.setGradientFill (metal);
    g.fillRoundedRectangle (cap, 2.0f);
    g.setColour (juce::Colour (0xff05040a));
    g.drawRoundedRectangle (cap, 2.0f, 1.0f);
    juce::Path mark;
    mark.addRectangle (cap.getX(), cap.getCentreY() - 1.0f, cap.getWidth(), 2.0f);
    g.setColour (violet.withAlpha (0.35f));
    g.fillRect (cap.getX(), cap.getCentreY() - 2.0f, cap.getWidth(), 4.0f);
    g.setColour (violet);
    g.fillPath (mark);
}
