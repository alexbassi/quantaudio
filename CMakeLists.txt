cmake_minimum_required(VERSION 3.22)
project(Quantaudio VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(MSVC)
    add_compile_options(/utf-8)
endif()

# JUCE: si usa la cartella ./JUCE se presente, altrimenti viene scaricata.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                         GIT_TAG 8.0.18-security GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(Quantaudio
    COMPANY_NAME "Quantaudio"
    PLUGIN_MANUFACTURER_CODE Qtau
    PLUGIN_CODE Qnt1
    FORMATS VST3 Standalone
    PRODUCT_NAME "Quantaudio"
    VST3_CATEGORIES Fx Tools
    NEEDS_MIDI_INPUT FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE)

target_sources(Quantaudio PRIVATE
    Source/PluginProcessor.cpp Source/PluginEditor.cpp
    Source/dsp/Analysis.cpp Source/dsp/Render.cpp)

target_compile_definitions(Quantaudio PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Quantaudio
    PRIVATE juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

enable_testing()
add_executable(EngineTests tests/test_engine.cpp Source/dsp/Analysis.cpp Source/dsp/Render.cpp)
add_test(NAME engine COMMAND EngineTests)
