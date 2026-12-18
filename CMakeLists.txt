cmake_minimum_required(VERSION 3.22)
project(KMDrummaster VERSION 0.2.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE wird beim ersten CMake-Lauf automatisch von GitHub geladen
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    ON)
FetchContent_MakeAvailable(JUCE)

# Plugin nach dem Build in den System-Plugin-Ordner kopieren (im Cloud-Build aus)
option(KM_COPY_AFTER_BUILD "Copy plugin to system folder after build" ON)

juce_add_plugin(KMDrummaster
    COMPANY_NAME                "KieseMusic"
    COMPANY_WEBSITE             "https://www.kiesemusic.de"
    BUNDLE_ID                   "de.kiesemusic.drummaster"
    PRODUCT_NAME                "KieseMusic Drummaster"
    PLUGIN_MANUFACTURER_CODE    Kmus
    PLUGIN_CODE                 Kdm1
    FORMATS                     VST3
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    VST3_CATEGORIES             Fx Dynamics
    COPY_PLUGIN_AFTER_BUILD     ${KM_COPY_AFTER_BUILD})

juce_generate_juce_header(KMDrummaster)

target_sources(KMDrummaster PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

# Logo + MODERN-Samples (13 Anschlagsstärken je Kick/Snare, FLAC) werden ins Plugin eingebettet
file(GLOB KM_SAMPLE_FILES "${CMAKE_CURRENT_SOURCE_DIR}/Assets/samples/*.flac")
juce_add_binary_data(KMDrummasterData SOURCES Assets/logo.png ${KM_SAMPLE_FILES})
target_link_libraries(KMDrummaster PRIVATE KMDrummasterData)
target_compile_definitions(KMDrummaster PRIVATE KM_HAS_LOGO=1 KM_HAS_SAMPLES=1)

target_compile_definitions(KMDrummaster PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(KMDrummaster
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
