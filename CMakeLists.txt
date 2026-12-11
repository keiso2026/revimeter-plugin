cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
project(ReviMeter VERSION 1.0.0)
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.10 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
juce_add_plugin(ReviMeter
    COMPANY_NAME "keiso"
    COMPANY_COPYRIGHT "Copyright (c) 2026 keiso"
    BUNDLE_ID "com.keiso.revimeter"
    PLUGIN_MANUFACTURER_CODE Keis
    PLUGIN_CODE RVMT
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "ReviMeter"
    DESCRIPTION "Pass-through loudness and peak meter for track inserts: BS.1770 gated Integrated LUFS, Momentary / Short-term LUFS, LRA, short-term percentiles, sample peak and 4x oversampled true peak, with a Learn pass whose results are stored in the DAW project"
    IS_SYNTH FALSE NEEDS_MIDI_INPUT FALSE NEEDS_MIDI_OUTPUT FALSE IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Analyzer
    AU_MAIN_TYPE kAudioUnitType_Effect)
juce_generate_juce_header(ReviMeter)
target_sources(ReviMeter PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/LoudnessMeter.h)
target_compile_definitions(ReviMeter PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(ReviMeter PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
option(REVIMETER_BUILD_TESTS "Build the ReviMeter DSP test harness" OFF)
if(REVIMETER_BUILD_TESTS)
    juce_add_console_app(ReviMeterTest PRODUCT_NAME "ReviMeterTest" VERSION 1.0.0)
    juce_generate_juce_header(ReviMeterTest)
    target_sources(ReviMeterTest PRIVATE Test/TestMain.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/LoudnessMeter.h)
    target_compile_definitions(ReviMeterTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JucePlugin_Name="ReviMeter" JucePlugin_Desc="Loudness and peak meter" JucePlugin_Manufacturer="keiso" JucePlugin_ManufacturerCode=0x4b656973 JucePlugin_PluginCode=0x52564d54 JucePlugin_VersionString="1.0.0")
    target_link_libraries(ReviMeterTest PRIVATE juce::juce_audio_utils juce::juce_audio_processors juce::juce_dsp juce::juce_gui_basics PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
