cmake_minimum_required(VERSION 3.22)

project(IMPLANT VERSION 0.1.0)

# JUCE: di solito in third_party/JUCE (qui è un collegamento a quello di Aether)
set(IMPLANT_JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE" CACHE PATH "Dove sta JUCE")
add_subdirectory("${IMPLANT_JUCE_DIR}" JUCE)

# IMPLANT: il plugin strumento VST3 / LV2 da mettere su una traccia di Sol DAW (o di un'altra DAW), e la stessa
# cosa come app a sé (Standalone) per provarlo con una tastiera MIDI. I chip e la patchbay sono C++ puro, senza JUCE
juce_add_plugin(Implant
    PRODUCT_NAME "IMPLANT"
    COMPANY_NAME "Neon"
    BUNDLE_ID "io.github.neonmusic.implant"
    PLUGIN_MANUFACTURER_CODE Neon
    PLUGIN_CODE Impl
    FORMATS Standalone VST3 LV2
    LV2URI "https://neonmusic.github.io/implant"
    LV2_PLUGIN_CLASS "InstrumentPlugin"
    VST3_CATEGORIES Instrument Synth
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

# I chip e la patchbay, senza finestra: li usano il plugin e i test
set(IMPLANT_CORE_SOURCES
    src/chips/sid/SidChip.cpp
    src/chips/sid/SidBank.cpp
    src/chips/ay/AyChip.cpp
    src/chips/ay/AyBank.cpp
    src/chips/paula/PaulaChip.cpp
    src/chips/pokey/PokeyChip.cpp
    src/chips/pokey/PokeyBank.cpp
    src/chips/paula/PaulaBank.cpp
    src/patch/Patchbay.cpp)

# Il plugin: manopole, processore e la finestra (la macchina)
set(IMPLANT_PLUGIN_SOURCES
    src/plugin/ImplantParams.cpp
    src/plugin/ImplantProcessor.cpp
    src/plugin/AyPlayer.cpp
    src/plugin/PaulaSamples.cpp
    src/plugin/PaulaPlayer.cpp
    src/plugin/PokeyPlayer.cpp
    src/plugin/PlayerTricks.cpp
    src/plugin/ImplantPresets.cpp
    src/plugin/FactoryPresets.cpp
    src/plugin/ImplantEditor.cpp
    src/ui/ImplantLook.cpp
    src/ui/Skins.cpp
    src/ui/Widgets.cpp
    src/ui/Sections.cpp
    src/ui/ChipBay.cpp
    src/ui/PatchPanel.cpp
    src/ui/PlayerPanel.cpp)

target_sources(Implant
    PRIVATE
        ${IMPLANT_CORE_SOURCES}
        ${IMPLANT_PLUGIN_SOURCES})

target_compile_definitions(Implant
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Implant
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Test senza finestra: oscillatore, inviluppo, filtro, SID intero, 6581, patchbay, Safe Output, plugin.
# I suoni da ascoltare finiscono in test-wav/
juce_add_console_app(ImplantTests
    PRODUCT_NAME "ImplantTests")

target_sources(ImplantTests
    PRIVATE
        ${IMPLANT_CORE_SOURCES}
        tests/TestMain.cpp
        tests/OscillatorTests.cpp
        tests/EnvelopeTests.cpp
        tests/ChipTests.cpp
        tests/BankTests.cpp
        tests/AyTests.cpp
        tests/Sid6581Tests.cpp
        tests/PatchbayTests.cpp
        tests/SafeOutputTests.cpp
        tests/PluginTests.cpp
        tests/PolyTests.cpp
        tests/TimingTests.cpp
        tests/AyPlayerTests.cpp
        tests/PaulaTests.cpp
        tests/PaulaPlayerTests.cpp
        tests/PresetTests.cpp
        tests/TricksTests.cpp
        tests/PokeyTests.cpp
        tests/PokeyPlayerTests.cpp
        ${IMPLANT_PLUGIN_SOURCES})

target_compile_definitions(ImplantTests
    PRIVATE
        IMPLANT_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)

target_link_libraries(ImplantTests
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# I test creano il plugin intero sullo stack (più di 1 MB): Windows dà 1 MB, come Linux ne diamo 8. Il plugin vero no:
# la DAW lo crea con new
if(MSVC)
    target_link_options(ImplantTests PRIVATE /STACK:8388608)
endif()

# Prova del plugin come lo vede una DAW (lo carica dal file, suona, salva e ricarica lo stato)
juce_add_console_app(HostCheck
    PRODUCT_NAME "HostCheck")

target_sources(HostCheck
    PRIVATE
        tools/HostCheck.cpp)

target_compile_definitions(HostCheck
    PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_PLUGINHOST_VST3=1
        JUCE_PLUGINHOST_LV2=1)

target_link_libraries(HostCheck
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# La finestra del plugin disegnata in un'immagine (per guardarla senza DAW)
juce_add_console_app(EditorSnapshot
    PRODUCT_NAME "EditorSnapshot")

target_sources(EditorSnapshot
    PRIVATE
        ${IMPLANT_CORE_SOURCES}
        ${IMPLANT_PLUGIN_SOURCES}
        tools/EditorSnapshot.cpp)

target_compile_definitions(EditorSnapshot
    PRIVATE
        JUCE_MODAL_LOOPS_PERMITTED=1 # per far girare i timer mentre si fotografa l'animazione
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)

target_link_libraries(EditorSnapshot
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

# Un giro della finestra registrato fotogramma per fotogramma, per i video (tools/EditorTour.cpp)
juce_add_console_app(EditorTour
    PRODUCT_NAME "EditorTour")

target_sources(EditorTour
    PRIVATE
        ${IMPLANT_CORE_SOURCES}
        ${IMPLANT_PLUGIN_SOURCES}
        tools/EditorTour.cpp)

target_compile_definitions(EditorTour
    PRIVATE
        JUCE_MODAL_LOOPS_PERMITTED=1 # i timer delle animazioni girano mentre si registra
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0)

target_link_libraries(EditorTour
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
