cmake_minimum_required(VERSION 3.22)
project(BeatRack VERSION 0.6.2)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")

include(FetchContent)
# Pour utiliser une copie locale de JUCE : -DFETCHCONTENT_SOURCE_DIR_JUCE=/chemin/vers/JUCE
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.9
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

if(APPLE)
    set(BR_FORMATS VST3 AU)
else()
    set(BR_FORMATS VST3)
endif()

juce_add_plugin(BeatRack
    COMPANY_NAME "Mathlows"
    PLUGIN_MANUFACTURER_CODE Mthl
    PLUGIN_CODE BtRk
    FORMATS ${BR_FORMATS}
    PRODUCT_NAME "BeatRack"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx
    AU_MAIN_TYPE kAudioUnitType_MusicEffect)

set(BR_SOURCES
    Source/Params.cpp
    Source/Curve.cpp
    Source/Presets.cpp
    Source/CurveBank.cpp
    Source/DSP/Effects.cpp
    Source/PluginProcessor.cpp
    Source/PresetManager.cpp
    Source/Updater.cpp
    Source/UI/CurveEditor.cpp
    Source/UI/EffectTabs.cpp
    Source/UI/PluginEditor.cpp)

target_sources(BeatRack PRIVATE ${BR_SOURCES})
target_include_directories(BeatRack PRIVATE Source)

set(BR_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0
    BEATRACK_VERSION="${PROJECT_VERSION}")

target_compile_definitions(BeatRack PUBLIC ${BR_DEFS})


set(BR_LIBS
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_dsp
    juce::juce_gui_basics)

target_link_libraries(BeatRack
    PRIVATE ${BR_LIBS}
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

option(BEATRACK_TESTS "Build the offline test runner" OFF)
if(BEATRACK_TESTS)
    juce_add_console_app(BeatRackTests PRODUCT_NAME "BeatRackTests")
    target_sources(BeatRackTests PRIVATE Tests/TestMain.cpp ${BR_SOURCES})
    target_include_directories(BeatRackTests PRIVATE Source)
    target_compile_definitions(BeatRackTests PRIVATE ${BR_DEFS} BEATRACK_TESTS=1 JUCE_PLUGINHOST_VST3=1)
    target_link_libraries(BeatRackTests PRIVATE ${BR_LIBS} juce::juce_audio_formats
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
