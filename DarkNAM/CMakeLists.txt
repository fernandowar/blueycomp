cmake_minimum_required(VERSION 3.22)

if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "" FORCE)
endif()

project(DarkNAM VERSION 0.1.1)

set(CMAKE_CXX_STANDARD 20)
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

# Motor oficial de NAM (MIT), fijo en v0.6.2. Solo se usan las fuentes: SOURCE_SUBDIR
# apunta a una carpeta sin CMakeLists para no compilar sus herramientas.
FetchContent_Declare(
    namcore
    GIT_REPOSITORY https://github.com/sdatkinson/NeuralAmpModelerCore.git
    GIT_TAG c52bc01c510fefeb466b674a6f4441719f690177
    GIT_SUBMODULES ""
    SOURCE_SUBDIR no-build
)
# Eigen 5.0.1 (MPL2), el mismo commit que usa el motor de NAM
FetchContent_Declare(
    eigen
    GIT_REPOSITORY https://github.com/eigen-mirror/eigen.git
    GIT_TAG bc3b39870ecb690a623a3f49149a358b95c5781d
    SOURCE_SUBDIR no-build
)
FetchContent_MakeAvailable(namcore eigen)

file(GLOB_RECURSE NAM_SOURCES CONFIGURE_DEPENDS "${namcore_SOURCE_DIR}/NAM/*.cpp")

#==============================================================================
if(APPLE)
    set(PLUGIN_FORMATS VST3 AU)
else()
    set(PLUGIN_FORMATS VST3)
endif()

juce_add_plugin(DarkNAM
    COMPANY_NAME "Dark Shape Studios"
    BUNDLE_ID com.darkshapestudios.darknam
    PLUGIN_MANUFACTURER_CODE Dksh
    PLUGIN_CODE Dnam
    FORMATS ${PLUGIN_FORMATS}
    PRODUCT_NAME "Dark NAM"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Distortion
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(DarkNAMData
    HEADER_NAME "DarkNAMData.h"
    NAMESPACE DarkNAMData
    SOURCES
        Fonts/Michroma.ttf
        Fonts/BarlowSemiBold.ttf
        Fonts/BarlowMedium.ttf)

# Las fuentes de NAM van en su propia librería, sin los avisos estrictos de JUCE
add_library(NamCore STATIC ${NAM_SOURCES})
set_target_properties(NamCore PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden)
target_include_directories(NamCore SYSTEM PUBLIC
    "${namcore_SOURCE_DIR}"
    "${namcore_SOURCE_DIR}/Dependencies/nlohmann"
    "${eigen_SOURCE_DIR}")
target_compile_definitions(NamCore PUBLIC NAM_SAMPLE_FLOAT NAM_ENABLE_A2_FAST EIGEN_MPL2_ONLY)
if(MSVC)
    target_compile_definitions(NamCore PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN _USE_MATH_DEFINES)
    target_compile_options(NamCore PRIVATE /bigobj $<$<CONFIG:Release>:/O2>)
else()
    target_compile_options(NamCore PRIVATE $<$<CONFIG:Release>:-O3>)
endif()

target_sources(DarkNAM PRIVATE
    Source/NamEngine.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(DarkNAM PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

if(MSVC)
    target_compile_options(DarkNAM PRIVATE /utf-8 /bigobj)
endif()

target_link_libraries(DarkNAM
    PRIVATE
        DarkNAMData
        NamCore
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

#==============================================================================
# Pruebas (solo desarrollo): cmake -DDARKNAM_TESTS=ON
option(DARKNAM_TESTS "Compilar las pruebas" OFF)
if(DARKNAM_TESTS)
    juce_add_console_app(DarkNAMTests PRODUCT_NAME "DarkNAMTests")
    target_sources(DarkNAMTests PRIVATE
        Tests/Tests.cpp Source/NamEngine.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(DarkNAMTests PRIVATE JucePlugin_VersionString="0.1.1" JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
        NAM_MODELS_DIR="${namcore_SOURCE_DIR}/example_models")
    target_link_libraries(DarkNAMTests PRIVATE DarkNAMData NamCore
        juce::juce_audio_utils juce::juce_audio_formats juce::juce_recommended_config_flags)
endif()
