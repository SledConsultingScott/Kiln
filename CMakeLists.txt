cmake_minimum_required(VERSION 3.22)

# Statically link the MSVC runtime so Kiln.vst3 needs no Visual C++ redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(Kiln VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(KILN_BUILD_TESTS "Build the DSP test and screenshot tools" OFF)
set(KILN_JUCE_DIR "" CACHE PATH "Path to an existing JUCE checkout (leave empty to download JUCE 8.0.6)")

if(KILN_JUCE_DIR)
    add_subdirectory(${KILN_JUCE_DIR} JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.6
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(juce)
endif()

set(KILN_FORMATS VST3)
if(KILN_BUILD_TESTS)
    list(APPEND KILN_FORMATS Standalone)
endif()

juce_add_plugin(Kiln
    COMPANY_NAME "KilnAudio"
    BUNDLE_ID com.kilnaudio.kiln
    PLUGIN_MANUFACTURER_CODE Kiln
    PLUGIN_CODE Kln1
    FORMATS ${KILN_FORMATS}
    PRODUCT_NAME "Kiln"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Distortion
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Kiln PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/Dsp.h
    Source/Parameters.h)

target_compile_definitions(Kiln PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Kiln
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(KILN_BUILD_TESTS)
    juce_add_console_app(KilnTest PRODUCT_NAME "KilnTest")
    target_sources(KilnTest PRIVATE Tests/dsp_test.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_include_directories(KilnTest PRIVATE Source)
    target_compile_definitions(KilnTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(KilnTest PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)

    juce_add_console_app(KilnShot PRODUCT_NAME "KilnShot")
    target_sources(KilnShot PRIVATE Tests/screenshot.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_include_directories(KilnShot PRIVATE Source)
    target_compile_definitions(KilnShot PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(KilnShot PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
