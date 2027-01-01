cmake_minimum_required(VERSION 3.22)
project(FXStudio VERSION 3.4.6 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_gui_app(FXStudio
    COMPANY_NAME "ARDESY61"
    PRODUCT_NAME "FX STUDIO"
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
)

target_sources(FXStudio PRIVATE
    Source/Main.cpp
    Source/MainComponent.h
    Source/DSP/IsolatorEQ.h
)

target_include_directories(FXStudio PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Source
)

target_compile_definitions(FXStudio PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_JACK=0
)

if(UNIX AND NOT APPLE)
    target_compile_definitions(FXStudio PUBLIC JUCE_ALSA=1)
endif()

target_link_libraries(FXStudio PRIVATE
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_gui_extra
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)
