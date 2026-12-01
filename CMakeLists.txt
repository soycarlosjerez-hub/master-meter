cmake_minimum_required(VERSION 3.22)

project(MasterMeter VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ---- JUCE 8.0.6 via FetchContent ----
include(FetchContent)
FetchContent_Declare(
  juce
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG        juce-8.0.6
)

FetchContent_MakeAvailable(juce)

# ---- Sources ----
set(MASTER_PLUGIN_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

set(MASTER_DSP_SOURCES
    Source/Dsp/Biquad.h
    Source/Dsp/LoudnessMeter.h
    Source/Dsp/PeakMeter.h
    Source/Dsp/StereoAndTonal.h
)

set(MASTER_TEST_SOURCES
    Tests/dsp_test.cpp
)

# ---- VST3 Plugin ----
juce_add_plugin(MasterMeter
    PLUGIN_NAME          "MasterMeter"
    MANUFACTURER_NAME    "AlfredoProLLC"
    PLUGIN_CODE          "MaMe"
    IS_SYNTH             false
    VST3_CAN_REPLACE_VST2 false
)

target_sources(MasterMeter PRIVATE ${MASTER_PLUGIN_SOURCES} ${MASTER_DSP_SOURCES})

target_compile_definitions(MasterMeter
    PRIVATE
        JUCE_WEB_APP=0
        JUCE_USE_CURL=0
        JUCE_USE_WINURL=0
        JUCE_DISPLAY_SETTINGS_PANEL=0
)

target_include_directories(MasterMeter PRIVATE Source)

if(CMAKE_CROSSCOMPILING)
    set_target_properties(MasterMeter PROPERTIES
        VST3_AUTO_MANIFEST FALSE
    )
endif()

# ---- DSP Tests (native, no JUCE) ----
add_executable(MasterMeter_tests ${MASTER_TEST_SOURCES})

target_include_directories(MasterMeter_tests PRIVATE Source)

target_compile_options(MasterMeter_tests PRIVATE -Wall -Wextra -Wno-unused-parameter)
