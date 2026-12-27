#include "Skins.h"

namespace ImplantSkins
{
    namespace
    {
        int chosen = 0;
        bool loaded = false;

        juce::File settingsFile()
        {
            return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("IMPLANT").getChildFile ("skin.txt");
        }
    }

    const std::vector<Skin>& all()
    {
        static const std::vector<Skin> skins {
            // Quella di partenza: i colori di Aether, viola e magenta su un metallo quasi nero
            { "Aether Night", "Violet and magenta on near-black metal, like Aether",
              0xff07060b, 0xff161222, 0xff2a2340, 0xff1c172b, 0xffe4def2, 0xff8a82a0,
              0xffb07cff, 0xffcfa8ff, 0xff6b4bd6, 0xffe07cff,
              0xff15111f, 0xff0f0c17, 0xff0b0911, 0xff2a1a4a, 0x00000000,
              0xff6b4bd6, 0xffb07cff, 0xffe07cff, 0xffcfa8ff, 0xffb07cff, 1.0f, 0.0f },
            // L'antracite e il rosso di Sol DAW, il viola per i misuratori
            { "Sol Anthracite", "Sol DAW's anthracite metal with its red",
              0xff08090b, 0xff1b1e24, 0xff30343c, 0xff22252b, 0xffe6e8ec, 0xffa3a8b2,
              0xffff5a60, 0xffffb0b3, 0xffb03038, 0xffe07cff,
              0xff3c4048, 0xff2e3139, 0xff23262c, 0xff2a1a24, 0x00000000,
              0xff6b4bd6, 0xffb07cff, 0xffe07cff, 0xffffffff, 0xffb07cff, 1.8f, 0.16f },
            // Grigio canna di fucile, chiaro come un synth vero, rosso come accento
            { "Gunmetal", "Light gunmetal grey, like a real hardware synth",
              0xff0b0c0e, 0xff1e2026, 0xff3a3d45, 0xff2a2c32, 0xffeceef2, 0xffd0d3da,
              0xffff4a52, 0xffffb0b3, 0xffa82830, 0xffb07cff,
              0xff6a6e78, 0xff555962, 0xff43474f, 0xff26222a, 0x00000000,
              0xff6b4bd6, 0xffb07cff, 0xffff4a52, 0xffffffff, 0xffb07cff, 1.8f, 0.16f },
            // Synthwave: viola notte che sfuma, magenta e rosa, un tramonto che sale dal basso
            { "Neon Dusk", "Synthwave night violet, pink and a sunset glow",
              0xff0a0612, 0xff24163a, 0xff3d2a5e, 0xff2a1d42, 0xfff1e8ff, 0xffb9a8dc,
              0xffff6ad5, 0xffffb3ec, 0xffa03c9a, 0xffb07cff,
              0xff3d2468, 0xff2c1a4e, 0xff22133c, 0xff3a1a50, 0xffff5aa8,
              0xff7a4dff, 0xffff6ad5, 0xffffd27a, 0xffffffff, 0xffff6ad5, 1.2f, 0.16f },
            // Rosso scuro anodizzato (il rosso di Sol come metallo), anelli e LED lilla
            { "Oxblood", "Dark red anodized metal with lilac lights",
              0xff0a0506, 0xff2a1216, 0xff4a1e24, 0xff33161a, 0xfff2e4e6, 0xffd4aab0,
              0xffcfa8ff, 0xffe9dcff, 0xff6b4bd6, 0xffe07cff,
              0xff6a2029, 0xff4e161d, 0xff3a0f15, 0xff3a1418, 0x00000000,
              0xff6b4bd6, 0xffcfa8ff, 0xffff5a60, 0xffffffff, 0xffcfa8ff, 1.5f, 0.16f },
        };

        return skins;
    }

    int current() { return chosen; }

    juce::ChangeBroadcaster& changes()
    {
        static juce::ChangeBroadcaster broadcaster;
        return broadcaster;
    }

    void apply (int index, bool remember)
    {
        const auto& skins = all();
        chosen = juce::jlimit (0, (int) skins.size() - 1, index);
        const auto& s = skins[(size_t) chosen];

        using namespace ImplantColours;
        background = juce::Colour (s.background);
        raised = juce::Colour (s.raised);
        line = juce::Colour (s.line);
        lineSoft = juce::Colour (s.lineSoft);
        text = juce::Colour (s.text);
        textDim = juce::Colour (s.textDim);
        violet = juce::Colour (s.accent);
        violetLight = juce::Colour (s.accentLight);
        violetDark = juce::Colour (s.accentDark);
        magenta = juce::Colour (s.second);
        faceTop = juce::Colour (s.faceTop);
        faceMiddle = juce::Colour (s.faceMiddle);
        faceBottom = juce::Colour (s.faceBottom);
        veil = juce::Colour (s.veil);
        glow = juce::Colour (s.glow);
        meterLow = juce::Colour (s.meterLow);
        meterMiddle = juce::Colour (s.meterMiddle);
        meterHigh = juce::Colour (s.meterHigh);
        scopeTrace = juce::Colour (s.scopeTrace);
        scopeTrail = juce::Colour (s.scopeTrail);
        brushedAmount = s.brushed;
        sectionShade = s.sectionShade;

        if (remember)
        {
            const auto file = settingsFile();
            file.getParentDirectory().createDirectory();
            file.replaceWithText (s.name);
        }

        changes().sendChangeMessage();
    }

    void loadSaved()
    {
        if (loaded)
            return;

        loaded = true;
        const auto saved = settingsFile().loadFileAsString().trim();
        const auto& skins = all();

        for (size_t i = 0; i < skins.size(); ++i)
            if (saved == skins[i].name)
            {
                apply ((int) i, false);
                return;
            }
    }
}
