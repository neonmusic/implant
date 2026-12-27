// Test di Safe Output: sotto il tetto il suono passa identico, sopra viene tenuto sotto il tetto, poi torna identico;
// spento non tocca niente.

#include "../src/SafeOutput.h"
#include "TestCheck.h"

#include <algorithm>
#include <cmath>
#include <vector>

void runSafeOutputTests()
{
    std::cout << "\nSafe Output\n";

    static constexpr double rate = 48000.0;
    auto sine = [] (float amplitude, int length)
    {
        std::vector<float> x ((size_t) length);

        for (int n = 0; n < length; ++n)
            x[(size_t) n] = amplitude * (float) std::sin (2.0 * 3.14159265358979323846 * 220.0 * n / rate);

        return x;
    };

    {
        SafeOutput safe;
        safe.prepare (rate);
        auto quiet = sine (0.5f, 48000);
        const auto original = quiet;
        float* channels[] { quiet.data() };
        safe.process (channels, 1, (int) quiet.size());
        check (quiet == original, "sotto il tetto: il suono passa identico, bit per bit");
    }

    {
        // Un colpo a 4 volte il massimo (come un giro da 0 a 255 dell'ADSR con le voci sommate), poi suono normale
        SafeOutput safe;
        safe.prepare (rate);
        auto loud = sine (4.0f, 4800);
        auto later = sine (0.5f, 96000);
        const auto laterOriginal = later;
        float* channels[] { loud.data() };
        safe.process (channels, 1, (int) loud.size());
        float peak = 0.0f;

        for (const auto x : loud)
            peak = std::fmax (peak, std::fabs (x));

        check (peak <= 0.8913f && peak > 0.88f, "sopra il tetto: il colpo resta sotto -1 dB (picco " + juce::String (peak, 3) + ")");

        float* laterChannels[] { later.data() };
        safe.process (laterChannels, 1, (int) later.size());
        const auto tail = (size_t) (rate * 1.5);
        const auto identical = std::equal (later.begin() + (long) tail, later.end(), laterOriginal.begin() + (long) tail);

        check (identical && safe.currentGain() >= 1.0f, "dopo il colpo il volume risale e il suono torna identico (volume " + juce::String (safe.currentGain(), 4) + ")");
    }

    {
        SafeOutput safe;
        safe.prepare (rate);
        safe.setEnabled (false);
        auto loud = sine (4.0f, 4800);
        const auto original = loud;
        float* channels[] { loud.data() };
        safe.process (channels, 1, (int) loud.size());
        check (loud == original, "spento: non tocca niente");
    }
}
