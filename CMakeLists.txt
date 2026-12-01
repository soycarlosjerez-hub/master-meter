cmake_minimum_required(VERSION 3.22)

project(MasterMeter VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ---- DSP Tests (native C++ only, no JUCE) ----
add_executable(MasterMeter_tests Tests/dsp_test.cpp)
target_include_directories(MasterMeter_tests PRIVATE Source)
target_compile_options(MasterMeter_tests PRIVATE
    $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wno-unused-parameter>
    $<$<CXX_COMPILER_ID:MSVC>:/W3>
)

# ---- JUCE Plugin Build (only if JUCE directory exists) ----
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE")
    add_subdirectory(JUCE)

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

    juce_add_plugin(MasterMeter
        PLUGIN_NAME    "MasterMeter"
        MANUFACTURER   "AlfredoProLLC"
        PLUGIN_CODE    "MaMe"
        IS_SYNTH       false
        VST3_CAN_REPLACE_VST2  false
        FORMATS        VST3
    )

    target_sources(MasterMeter PRIVATE ${MASTER_PLUGIN_SOURCES} ${MASTER_DSP_SOURCES})
    target_include_directories(MasterMeter PRIVATE Source)

    target_compile_definitions(MasterMeter PRIVATE _USE_MATH_DEFINES)
endif()
