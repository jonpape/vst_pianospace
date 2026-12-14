cmake_minimum_required(VERSION 3.22)

project(Pianospace VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version" FORCE)
endif()

option(PIANOSPACE_COPY_AFTER_BUILD "Copy the plug-ins into your user plug-in folders after building" OFF)
option(PIANOSPACE_BUILD_TOOLS "Build the offline render test tool" OFF)

# JUCE is fetched at configure time. To use a local checkout instead, pass
# -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        9.0.7
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

# ---------------------------------------------------------------------------
# Shared engine code (used by the plug-in and the render tool)
# ---------------------------------------------------------------------------
set(PIANOSPACE_ENGINE_SOURCES
    Source/Engine/PianoEngine.cpp
    Source/Engine/PianoEngine.h
    Source/Engine/SampleLoader.cpp
    Source/Engine/SampleLoader.h
    Source/Engine/SalamanderMap.h
    Source/Engine/RhodesMap.h
    Source/Engine/SfzReader.cpp
    Source/Engine/SfzReader.h)

# ---------------------------------------------------------------------------
# Plug-in
# ---------------------------------------------------------------------------
juce_add_plugin(Pianospace
    PRODUCT_NAME                "Pianospace"
    COMPANY_NAME                "Jon Pape"
    COMPANY_WEBSITE             "https://github.com/jonpape/vst_pianospace"
    BUNDLE_ID                   "com.jonpape.pianospace"
    PLUGIN_MANUFACTURER_CODE    Jpap
    PLUGIN_CODE                 Psp1
    DESCRIPTION                 "Sampled grand piano and Rhodes"
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     ${PIANOSPACE_COPY_AFTER_BUILD}
    AU_MAIN_TYPE                kAudioUnitType_MusicDevice
    VST3_CATEGORIES             Instrument Piano
    FORMATS                     AU VST3 Standalone)

target_sources(Pianospace PRIVATE
    ${PIANOSPACE_ENGINE_SOURCES}
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/PianospaceLookAndFeel.h)

target_include_directories(Pianospace PRIVATE Source)

target_compile_definitions(Pianospace PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_FLAC=1
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Pianospace
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Offline render tool: loads the samples, plays a short test passage and
# writes a WAV file. Handy for checking the engine without a DAW.
# ---------------------------------------------------------------------------
if(PIANOSPACE_BUILD_TOOLS)
    juce_add_console_app(PianospaceRender PRODUCT_NAME "pianospace-render")

    target_sources(PianospaceRender PRIVATE
        ${PIANOSPACE_ENGINE_SOURCES}
        Tools/RenderTest.cpp)

    target_include_directories(PianospaceRender PRIVATE Source)

    target_compile_definitions(PianospaceRender PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_USE_FLAC=1)

    target_link_libraries(PianospaceRender
        PRIVATE
            juce::juce_audio_basics
            juce::juce_audio_formats
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endif()
