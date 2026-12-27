// Test di IMPLANT. Si eseguono con: build/ImplantTests_artefacts/Release/ImplantTests
// I suoni da ascoltare finiscono in test-wav/

#include "TestCheck.h"

void runOscillatorTests();
void runEnvelopeTests();
void runChipTests();
void runBankTests();
void runAyTests();
void runSid6581Tests();
void runPatchbayTests();
void runSafeOutputTests();
void runPluginTests();
void runPolyTests();
void runTimingTests();
void runAyPlayerTests();
void runPaulaTests();
void runPaulaPlayerTests();
void runPresetTests();
void runTricksTests();
void runPokeyTests();
void runPokeyPlayerTests();

int main()
{
    std::cout << std::unitbuf; // ogni riga esce subito: se qualcosa si ferma, si vede dove
    runOscillatorTests();
    runEnvelopeTests();
    runChipTests();
    runBankTests();
    runAyTests();
    runSid6581Tests();
    runPatchbayTests();
    runSafeOutputTests();
    runPluginTests();
    runPolyTests();
    runTimingTests();
    runAyPlayerTests();
    runPaulaTests();
    runPaulaPlayerTests();
    runPokeyTests();
    runPokeyPlayerTests();
    runTricksTests();
    runPresetTests();

    std::cout << (testFailures() == 0 ? "\nTutti i test sono passati.\n" : "\nAlcuni test sono falliti.\n");
    return testFailures() == 0 ? 0 : 1;
}
