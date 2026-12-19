cmake_minimum_required(VERSION 3.22)

if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "" FORCE)
endif()

project(DarkSampler VERSION 0.2.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.7
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

if(APPLE)
    set(PLUGIN_FORMATS VST3 AU)
else()
    set(PLUGIN_FORMATS VST3)
endif()

juce_add_plugin(DarkSampler
    COMPANY_NAME "Dark Shape Studios"
    PLUGIN_MANUFACTURER_CODE Dksh
    PLUGIN_CODE Dsmp
    FORMATS ${PLUGIN_FORMATS}
    PRODUCT_NAME "Dark Sampler"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Instrument Sampler
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(DarkSamplerFonts
    HEADER_NAME "DarkSamplerFonts.h"
    NAMESPACE DarkSamplerFontData
    SOURCES
        Fonts/ArchivoBold.ttf
        Fonts/PlexMono.ttf)

juce_add_binary_data(DarkSamplerKit
    HEADER_NAME "DarkSamplerKit.h"
    NAMESPACE DarkSamplerKitData
    SOURCES
        Kit/01_KICK.wav
        Kit/02_SNARE.wav
        Kit/03_HAT_C.wav
        Kit/04_HAT_O.wav
        Kit/05_KICK_2.wav
        Kit/06_SNARE_2.wav
        Kit/07_HAT_PED.wav
        Kit/08_RIDE.wav
        Kit/09_TOM_LO.wav
        Kit/10_TOM_MID.wav
        Kit/11_TOM_HI.wav
        Kit/12_CRASH.wav
        Kit/13_RIM.wav
        Kit/14_CLAP.wav
        Kit/15_SHAKER.wav
        Kit/16_CONGA.wav)

target_sources(DarkSampler PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(DarkSampler PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_MP3AUDIOFORMAT=1)

target_link_libraries(DarkSampler
    PRIVATE
        DarkSamplerFonts
        DarkSamplerKit
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
