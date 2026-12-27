#include "PatchPanel.h"

using namespace ImplantColours;

namespace
{
    constexpr float jacksTop = 378.0f, rowStep = 60.0f, columnStep = 60.0f;

    // I nomi corti sotto le manopole dei moduli
    juce::String shortName (const juce::String& name)
    {
        static const std::pair<const char*, const char*> names[] { { "FM amount", "FM" }, { "Resonance", "RES" }, { "Mod amount", "MOD" }, { "CV amount", "CV" },
                                                                   { "Attack", "A" }, { "Decay", "D" }, { "Sustain", "S" }, { "Release", "R" } };
        for (const auto& [from, to] : names)
            if (name == from)
                return to;

        return name.toUpperCase();
    }

    juce::String utf8 (const char* s) { return juce::String (juce::CharPointer_UTF8 (s)); }
}

namespace ImplantUi
{
    PatchPanel::PatchPanel (ImplantProcessor& p) : processor (p)
    {
        auto& patch = processor.getPatch();

        // Le manopole dei moduli, a gruppi su tre righe
        const std::array<std::array<int, 2>, 3> rows {{ { Patchbay::oscillator, Patchbay::filter }, { Patchbay::envelope, Patchbay::vca },
                                                        { Patchbay::lfo, Patchbay::output } }};
        for (int r = 0; r < 3; ++r)
        {
            auto x = 16.0f;
            const auto y = 40.0f + (float) r * 104.0f;

            for (const auto m : rows[(size_t) r])
            {
                const auto& module = patch.module (m);
                const auto width = (float) module.numParams() * 54.0f + 12.0f;
                groups.push_back ({ { x, y, width, 94.0f }, juce::String (module.name()).toUpperCase() });

                for (int i = 0; i < module.numParams(); ++i)
                {
                    auto* knob = knobs.add (new ImplantWidgets::Knob (processor.parameters, ImplantParams::patchId (module, i),
                                                                      shortName (module.param (i).name), 12.5f));
                    knob->placeAt ({ x + 33.0f + (float) i * 54.0f, y + 44.0f });
                    addAndMakeVisible (knob);
                }

                x += width + 10.0f;
            }
        }

        // Le prese, come nel disegno: (modulo, presa, uscita?, etichetta), "|" separa due moduli sulla stessa riga
        struct Item { int module = -1, port = 0; bool output = false; const char* label = nullptr; const char* group = nullptr; bool separator = false; };
        const std::vector<std::vector<Item>> grid {
            { { Patchbay::chip, 0, true, "VOICE 1", "CHIP" }, { Patchbay::chip, 1, true, "VOICE 2" }, { Patchbay::chip, 2, true, "VOICE 3" },
              { Patchbay::chip, 9, true, "MIX" }, { Patchbay::chip, 3, true, "OSC 1" }, { Patchbay::chip, 4, true, "OSC 2" }, { Patchbay::chip, 5, true, "OSC 3" } },
            { { Patchbay::chip, 6, true, "ENV 1" }, { Patchbay::chip, 7, true, "ENV 2" }, { Patchbay::chip, 8, true, "ENV 3" }, { -1, 0, false, nullptr, nullptr, true },
              { Patchbay::keys, 0, true, "GATE", "KEYS" }, { Patchbay::keys, 1, true, "PITCH" }, { Patchbay::keys, 2, true, "VEL" } },
            { { Patchbay::oscillator, 0, false, "PITCH", "OSCILLATOR" }, { Patchbay::oscillator, 1, false, "FM" }, { Patchbay::oscillator, 0, true, "OUT" },
              { -1, 0, false, nullptr, nullptr, true }, { Patchbay::envelope, 0, false, "GATE", "ENVELOPE" }, { Patchbay::envelope, 0, true, "OUT" } },
            { { Patchbay::filter, 0, false, "IN", "FILTER" }, { Patchbay::filter, 1, false, "CUTOFF" }, { Patchbay::filter, 0, true, "LOW" },
              { Patchbay::filter, 1, true, "BAND" }, { Patchbay::filter, 2, true, "HIGH" } },
            { { Patchbay::vca, 0, false, "IN", "VCA" }, { Patchbay::vca, 1, false, "CV" }, { Patchbay::vca, 0, true, "OUT" }, { -1, 0, false, nullptr, nullptr, true },
              { Patchbay::lfo, 0, false, "RATE", "LFO" }, { Patchbay::lfo, 0, true, "OUT" } },
            { { Patchbay::mult, 0, false, "IN", "MULT" }, { Patchbay::mult, 0, true, "1" }, { Patchbay::mult, 1, true, "2" }, { Patchbay::mult, 2, true, "3" },
              { -1, 0, false, nullptr, nullptr, true }, { Patchbay::output, 0, false, "L", "OUTPUT" }, { Patchbay::output, 1, false, "R" } } };

        for (size_t r = 0; r < grid.size(); ++r)
        {
            int column = 0, gaps = 0;
            const auto y = jacksTop + (float) r * rowStep;

            for (const auto& item : grid[r])
            {
                if (item.separator)
                {
                    ++gaps;
                    separatorAt.push_back ({ 38.0f + (float) column * columnStep + (float) gaps * 10.0f - 35.0f, y });
                    continue;
                }

                jacks.push_back ({ item.module, item.port, item.output, { 38.0f + (float) column * columnStep + (float) gaps * 10.0f, y },
                                   item.label, item.group != nullptr ? item.group : "" });
                ++column;
            }
        }

        setRepaintsOnMouseActivity (false);
    }

    const PatchPanel::JackSpot* PatchPanel::findJack (int module, int port, bool output) const
    {
        for (const auto& j : jacks)
            if (j.module == module && j.port == port && j.output == output)
                return &j;

        return nullptr;
    }

    juce::Point<float> PatchPanel::jackPosition (int module, int port, bool output) const
    {
        const auto* j = findJack (module, port, output);
        return j != nullptr ? j->centre : juce::Point<float>();
    }

    const PatchPanel::JackSpot* PatchPanel::jackAt (juce::Point<float> p) const
    {
        for (const auto& j : jacks)
            if (j.centre.getDistanceFrom (p) < 14.0f)
                return &j;

        return nullptr;
    }

    juce::String PatchPanel::nameOf (const JackSpot& j) const
    {
        const auto& module = processor.getPatch().module (j.module);
        return juce::String (module.name()) + utf8 (" \xc2\xb7 ") + (j.output ? module.output (j.port).name : module.input (j.port).name);
    }

    juce::Colour PatchPanel::cableColour (const Patchbay::Cable& c) const
    {
        if (c.to.module == Patchbay::output)
            return text;

        return processor.getPatch().module (c.from.module).output (c.from.port).kind == Patch::Signal::audio ? magenta : violet;
    }

    juce::Path PatchPanel::cablePath (juce::Point<float> a, juce::Point<float> b)
    {
        // Un cavo vero pende: più è lungo, più scende
        const auto sag = 24.0f + a.getDistanceFrom (b) * 0.16f;
        juce::Path p;
        p.startNewSubPath (a);
        p.quadraticTo ((a.x + b.x) * 0.5f, std::max (a.y, b.y) + sag, b.x, b.y);
        return p;
    }

    std::optional<Patchbay::Cable> PatchPanel::cableAt (juce::Point<float> p) const
    {
        for (const auto& c : processor.getPatch().cables())
        {
            const auto* from = findJack (c.from.module, c.from.port, true);
            const auto* to = findJack (c.to.module, c.to.port, false);

            if (from == nullptr || to == nullptr)
                continue;

            juce::Point<float> nearest;
            const auto path = cablePath (from->centre, to->centre);

            if (path.getNearestPoint (p, nearest) < 1.0e9f && nearest.getDistanceFrom (p) < 6.0f)
                return c;
        }

        return std::nullopt;
    }

    void PatchPanel::drawJack (juce::Graphics& g, const JackSpot& j) const
    {
        const auto c = j.centre;
        ImplantDraw::softShadow (g, juce::Rectangle<float> (24.0f, 24.0f).withCentre (c.translated (1.0f, 3.0f)), 3.0f, 0.7f);

        juce::Path nut;
        for (int k = 0; k < 6; ++k)
        {
            const auto a = juce::MathConstants<float>::pi / 6.0f + (float) k * juce::MathConstants<float>::pi / 3.0f;
            const auto point = c + juce::Point<float> (std::cos (a), std::sin (a)) * 12.0f;

            if (k == 0) nut.startNewSubPath (point);
            else        nut.lineTo (point);
        }

        nut.closeSubPath();
        juce::ColourGradient metal (juce::Colour (0xffb9b3c4), c.x - 4.0f, c.y - 5.0f, juce::Colour (0xff2a2731), c.x + 10.0f, c.y + 10.0f, true);
        metal.addColour (0.55, juce::Colour (0xff5d5868));
        g.setGradientFill (metal);
        g.fillPath (nut);
        g.setColour (juce::Colour (0xff05040a));
        g.strokePath (nut, juce::PathStrokeType (0.8f));

        juce::ColourGradient barrel (juce::Colour (0xffd6d1de), c.x - 1.0f, c.y - 2.0f, juce::Colour (0xff4a4654), c.x + 7.0f, c.y + 7.0f, true);
        g.setGradientFill (barrel);
        g.fillEllipse (juce::Rectangle<float> (15.0f, 15.0f).withCentre (c));
        g.setColour (juce::Colour (0xff010103));
        g.fillEllipse (juce::Rectangle<float> (8.4f, 8.4f).withCentre (c));

        if (hovered == &j)
        {
            g.setColour (violet.withAlpha (0.6f));
            g.drawEllipse (juce::Rectangle<float> (28.0f, 28.0f).withCentre (c), 1.5f);
        }

        if (j.output)
        {
            const auto tag = juce::Rectangle<float> (j.centre.x - 28.0f, j.centre.y + 14.0f, 56.0f, 18.0f);
            g.setColour (lilac);
            g.fillRoundedRectangle (tag, 1.0f);
            ImplantDraw::text (g, j.label, tag.getCentreX(), tag.getBottom() - 3.5f, 11.5f, panel, juce::Justification::centred, 0.0f, true);
        }
        else
        {
            ImplantDraw::text (g, j.label, j.centre.x, j.centre.y + 30.0f, 11.5f, textDim, juce::Justification::centred, 0.02f);
        }

        if (j.group.isNotEmpty())
            ImplantDraw::text (g, j.group, j.centre.x - 14.0f, j.centre.y - 15.0f, 11.5f, violetLight, juce::Justification::left, 0.12f);
    }

    void PatchPanel::paint (juce::Graphics& g)
    {
        for (const auto& [box, name] : groups)
        {
            g.setColour (lineSoft);
            g.drawRect (box, 1.0f);
            ImplantDraw::text (g, name, box.getX() + 8.0f, box.getY() + 15.0f, 11.0f, violetLight, juce::Justification::left, 0.16f);
        }

        g.setColour (lineSoft);
        g.drawHorizontalLine ((int) (jacksTop - 44.0f), 14.0f, (float) getWidth() - 14.0f);

        for (const auto& s : separatorAt)
            g.drawVerticalLine ((int) s.x, s.y - 24.0f, s.y + 30.0f);

        for (const auto& [x, y] : { std::pair { 14.0f, jacksTop - 34.0f }, std::pair { (float) getWidth() - 14.0f, jacksTop - 34.0f },
                                    std::pair { 14.0f, jacksTop + 5.0f * rowStep + 40.0f }, std::pair { (float) getWidth() - 14.0f, jacksTop + 5.0f * rowStep + 40.0f } })
            ImplantDraw::screw (g, x, y, 4.2f, x + y * 0.7f);

        for (const auto& j : jacks)
            drawJack (g, j);

        ImplantDraw::text (g, utf8 ("LIGHT LABEL = OUTPUT \xc2\xb7 DRAG JACK TO JACK \xc2\xb7 RIGHT-CLICK FOR MENUS"),
                           (float) getWidth() * 0.5f, (float) getHeight() - 9.0f, 9.5f, textDim, juce::Justification::centred, 0.04f);
    }

    void PatchPanel::drawCable (juce::Graphics& g, juce::Point<float> a, juce::Point<float> b, juce::Colour colour) const
    {
        const auto path = cablePath (a, b);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.strokePath (path, juce::PathStrokeType (11.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::translation (5.0f, 9.0f));
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.strokePath (path, juce::PathStrokeType (16.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::translation (5.0f, 10.0f));
        g.setColour (juce::Colour (0xff05040a));
        g.strokePath (path, juce::PathStrokeType (9.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (colour);
        g.strokePath (path, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (juce::Colours::white.withAlpha (0.28f));
        g.strokePath (path, juce::PathStrokeType (1.6f), juce::AffineTransform::translation (-1.2f, -1.6f));

        // Gli spinotti: metallo e gomma del colore del cavo
        for (const auto p : { a, b })
        {
            ImplantDraw::softShadow (g, juce::Rectangle<float> (22.0f, 22.0f).withCentre (p.translated (2.0f, 4.0f)), 3.0f, 0.8f);
            juce::ColourGradient metal (juce::Colour (0xffcfc9d8), p.x - 3.0f, p.y - 4.0f, juce::Colour (0xff2a2731), p.x + 9.0f, p.y + 9.0f, true);
            metal.addColour (0.6, juce::Colour (0xff6a6574));
            g.setGradientFill (metal);
            g.fillEllipse (juce::Rectangle<float> (21.0f, 21.0f).withCentre (p));
            g.setColour (colour);
            g.fillEllipse (juce::Rectangle<float> (15.0f, 15.0f).withCentre (p));
            juce::ColourGradient shine (juce::Colours::white.withAlpha (0.35f), p.x - 2.5f, p.y - 3.0f, juce::Colours::black.withAlpha (0.35f), p.x + 6.0f, p.y + 6.0f, true);
            shine.addColour (0.5, juce::Colours::white.withAlpha (0.0f));
            g.setGradientFill (shine);
            g.fillEllipse (juce::Rectangle<float> (15.0f, 15.0f).withCentre (p));
        }
    }

    void PatchPanel::paintOverChildren (juce::Graphics& g)
    {
        for (const auto& c : processor.getPatch().cables())
        {
            const auto* from = findJack (c.from.module, c.from.port, true);
            const auto* to = findJack (c.to.module, c.to.port, false);

            if (from != nullptr && to != nullptr)
                drawCable (g, from->centre, to->centre, cableColour (c));
        }

        if (fixed)
        {
            const auto kind = fixed->output ? processor.getPatch().module (fixed->module).output (fixed->port).kind : Patch::Signal::audio;
            drawCable (g, fixed->centre, hand, kind == Patch::Signal::audio ? magenta : violet);
        }
    }

    void PatchPanel::mouseMove (const juce::MouseEvent& e)
    {
        const auto* now = jackAt (e.position);

        if (now == hovered)
            return;

        hovered = now;

        if (hovered != nullptr)
        {
            auto tip = nameOf (*hovered) + (hovered->output ? "  (output)" : "  (input)");

            if (! hovered->output)
                if (auto normal = Patchbay::normalFor ({ hovered->module, hovered->port }); normal.isValid())
                {
                    // Mix L e Mix R non hanno ancora la loro presa sul pannello: si mostra MIX
                    if (normal.module == Patchbay::chip && (normal.port == Patch::ChipModule::mixLeft || normal.port == Patch::ChipModule::mixRight))
                        normal.port = Patch::ChipModule::chipMix;

                    if (const auto* source = findJack (normal.module, normal.port, true))
                        tip << " · without a cable: " << nameOf (*source);
                }

            setTooltip (tip);
        }
        else
        {
            setTooltip ({});
        }

        repaint();
    }

    void PatchPanel::mouseDown (const juce::MouseEvent& e)
    {
        auto& patch = processor.getPatch();
        const auto* jack = jackAt (e.position);

        if (e.mods.isPopupMenu())
        {
            if (jack != nullptr)
                showJackMenu (*jack);
            else
                showMenu (e.position);

            return;
        }

        if (jack == nullptr)
            return;

        hand = e.position;

        // Da una presa col cavo: si stacca quella estremità e si porta altrove (l'altra resta dov'è)
        for (const auto& c : patch.cables())
        {
            const auto here = jack->output ? c.from : c.to;

            if (here.module == jack->module && here.port == jack->port)
            {
                const auto other = jack->output ? c.to : c.from;

                if (const auto* stays = findJack (other.module, other.port, ! jack->output))
                    fixed = *stays;

                if (jack->output) patch.disconnectOutput ({ jack->module, jack->port });
                else              patch.disconnectInput ({ jack->module, jack->port });

                repaint();
                return;
            }
        }

        fixed = *jack;
        repaint();
    }

    void PatchPanel::mouseDrag (const juce::MouseEvent& e)
    {
        if (! fixed)
            return;

        hand = e.position;
        hovered = jackAt (e.position);
        repaint();
    }

    void PatchPanel::mouseUp (const juce::MouseEvent& e)
    {
        if (! fixed)
            return;

        const auto start = *fixed;
        fixed.reset();

        if (const auto* end = jackAt (e.position); end != nullptr && end->output != start.output)
        {
            const auto& out = start.output ? start : *end;
            const auto& in = start.output ? *end : start;
            processor.getPatch().connect ({ out.module, out.port }, { in.module, in.port });
        }

        repaint();
    }

    void PatchPanel::showJackMenu (const JackSpot& jack)
    {
        auto& patch = processor.getPatch();
        juce::PopupMenu menu, targets;
        menu.addSectionHeader (nameOf (jack));
        juce::String lastGroup;

        for (const auto& other : jacks)
        {
            if (other.output == jack.output)
                continue;

            const auto from = jack.output ? Patchbay::Jack { jack.module, jack.port } : Patchbay::Jack { other.module, other.port };
            const auto to = jack.output ? Patchbay::Jack { other.module, other.port } : Patchbay::Jack { jack.module, jack.port };
            const auto connected = std::any_of (patch.cables().begin(), patch.cables().end(),
                                                [&] (const Patchbay::Cable& c) { return c.from == from && c.to == to; });
            targets.addItem (nameOf (other), true, connected, [this, from, to] { processor.getPatch().connect (from, to); repaint(); });
        }

        menu.addSubMenu (jack.output ? "Connect to" : "Connect from", targets);

        const auto hasCable = std::any_of (patch.cables().begin(), patch.cables().end(), [&] (const Patchbay::Cable& c)
        {
            const auto here = jack.output ? c.from : c.to;
            return here.module == jack.module && here.port == jack.port;
        });

        menu.addItem ("Unplug", hasCable, false, [this, jack]
        {
            if (jack.output) processor.getPatch().disconnectOutput ({ jack.module, jack.port });
            else             processor.getPatch().disconnectInput ({ jack.module, jack.port });
            repaint();
        });

        menu.addSeparator();
        menu.addItem ("Remove all cables", ! patch.cables().empty(), false, [this] { processor.getPatch().clearCables(); repaint(); });
        menu.showMenuAsync (juce::PopupMenu::Options());
    }

    void PatchPanel::showMenu (juce::Point<float> at)
    {
        juce::PopupMenu menu;

        if (const auto cable = cableAt (at))
        {
            const auto* from = findJack (cable->from.module, cable->from.port, true);
            const auto* to = findJack (cable->to.module, cable->to.port, false);
            menu.addSectionHeader (nameOf (*from) + "  ->  " + nameOf (*to));
            const auto target = cable->to;
            menu.addItem ("Unplug this cable", [this, target] { processor.getPatch().disconnectInput (target); repaint(); });
            menu.addSeparator();
        }

        menu.addItem ("Remove all cables", ! processor.getPatch().cables().empty(), false, [this] { processor.getPatch().clearCables(); repaint(); });

        if (addCommonItems)
            addCommonItems (menu);

        menu.showMenuAsync (juce::PopupMenu::Options());
    }
}
