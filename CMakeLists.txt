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
  GIT_TAG 8.0.6
)
FetchContent_MakeAvailable(juce)

# ---- Sources ----
set(PROJECT_PLUGIN_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
)

set(PROJECT_DSP_SOURCES
    Source/Dsp/Biquad.h
    Source/Dsp/LoudnessMeter.h
    Source/Dsp/PeakMeter.h
    Source/Dsp/StereoAndTonal.h
)

set(PROJECT_TEST_SOURCES
    Tests/dsp_test.cpp
)

# ---- VST3 Plugin ----
juce_add_plugin(MasterMeter
    COMPANY_NAME AlfredoProLLC
    BUNDLE_ID com.alfredopro.mastermeter
    PLUGIN_MANUFACTURER_NAME AlfredoProLLC
    PLUGIN_NAME MasterMeter
    PLUGIN_GUID 0x4D61737465724D65
    IS_SYNTH false
    VST3_CAN_REPLACE_VST2 false
    PRODUCES_MIDI false
    ACCEPTS_MIDI false
    NEEDS_MIDI_OUTPUT false
    COPY_PLUGIN_AFTER_BUILD TRUE
)

target_sources(MasterMeter PRIVATE ${PROJECT_PLUGIN_SOURCES} ${PROJECT_DSP_SOURCES})

target_compile_definitions(MasterMeter
    PRIVATE
        JUCE_WEB_APP=0
        JUCE_USE_CURL=0
        JUCE_USE_WINURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SETTINGS_PANEL=0
)

target_include_directories(MasterMeter PRIVATE Source)

if(CMAKE_CROSSCOMPILING)
    set_target_properties(MasterMeter PROPERTIES
        VST3_AUTO_MANIFEST FALSE
    )
endif()

# ---- Standalone Plugin ----
juce_add_plugin(MasterMeter_Standalone
    COMPANY_NAME AlfredoProLLC
    BUNDLE_ID com.alfredopro.mastermeter.standalone
    PLUGIN_MANUFACTURER_NAME AlfredoProLLC
    PLUGIN_NAME "MasterMeter"
    PLUGIN_GUID 0x4D61737465724D45
    IS_PLUGIN FALSE
)

target_sources(MasterMeter_Standalone PRIVATE ${PROJECT_PLUGIN_SOURCES} ${PROJECT_DSP_SOURCES})

target_compile_definitions(MasterMeter_Standalone
    PRIVATE
        JUCE_WEB_APP=0
        JUCE_USE_CURL=0
        JUCE_USE_WINURL=0
        JUCE_USE_OSC=0
        STANDALONE_BUILD=1
)

target_include_directories(MasterMeter_Standalone PRIVATE Source)

# ---- DSP Tests (native, no JUCE) ----
add_executable(MasterMeter_tests ${PROJECT_TEST_SOURCES})

target_include_directories(MasterMeter_tests PRIVATE Source)

target_compile_definitions(MasterMeter_tests PRIVATE JUCE_STANDALONE_APP=0)

target_compile_options(MasterMeter_tests PRIVATE -Wall -Wextra -Wno-unused-parameter)
