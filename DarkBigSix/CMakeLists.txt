cmake_minimum_required(VERSION 3.22)

if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "" FORCE)
endif()

project(DarkBigSix VERSION 1.0.0)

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

juce_add_plugin(DarkBigSix
    COMPANY_NAME "Dark Shape Studios"
    PLUGIN_MANUFACTURER_CODE Dksh
    PLUGIN_CODE Dbs6
    FORMATS ${PLUGIN_FORMATS}
    PRODUCT_NAME "Dark Big Six"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx EQ Dynamics
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(DarkBigSixFonts
    HEADER_NAME "DarkBigSixFonts.h"
    NAMESPACE BigSixFontData
    SOURCES
        Fonts/Michroma.ttf
        Fonts/BarlowSemiBold.ttf
        Fonts/BarlowMedium.ttf
        Fonts/TomorrowSemiBold.ttf
        Fonts/LiberationSans-Regular.ttf
        Fonts/LiberationSans-Bold.ttf)

target_sources(DarkBigSix PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

# numero de version visible en la interfaz: version manual + hash corto del commit (para saber exactamente que instalaste)
set(DS_VERSION "v1.6")
execute_process(COMMAND git rev-parse --short HEAD WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} OUTPUT_VARIABLE DS_GIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(NOT DS_GIT)
    set(DS_GIT "local")
endif()
target_compile_definitions(DarkBigSix PUBLIC
    DS_VERSION_STRING="${DS_VERSION}-${DS_GIT}"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(DarkBigSix
    PRIVATE
        DarkBigSixFonts
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
