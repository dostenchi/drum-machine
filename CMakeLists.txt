cmake_minimum_required(VERSION 3.22)
project(DrumMachine VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 20)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

option(COPY_AFTER_BUILD "Install the plugin into the system plugin folder after building" ON)

juce_add_plugin(DrumMachine
    COMPANY_NAME "OpenCode"
    PLUGIN_MANUFACTURER_CODE Ocde
    PLUGIN_CODE Drm8
    FORMATS VST3
    PRODUCT_NAME "Drum Machine"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD ${COPY_AFTER_BUILD})

target_sources(DrumMachine PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Sequencer.cpp
    Source/SynthEngine.cpp
    Source/SampleLayer.cpp
    Source/Randomizer.cpp)

target_compile_definitions(DrumMachine PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0)

target_link_libraries(DrumMachine
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(MSVC)
    target_compile_options(DrumMachine PRIVATE /W4)
endif()
