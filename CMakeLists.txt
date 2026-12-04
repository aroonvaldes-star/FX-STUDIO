cmake_minimum_required(VERSION 3.22)

project(Ardesy61MasterFX VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(Ardesy61MasterFX
    COMPANY_NAME "ARDESY61"
    BUNDLE_ID "com.ardesy61.masterfx"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Ard6
    PLUGIN_CODE Amfx
    FORMATS VST3 Standalone
    PRODUCT_NAME "ARDESY61 Master FX"
    VST3_CATEGORIES Fx Tools
)

target_sources(Ardesy61MasterFX
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/PluginEditor.cpp
        Source/PluginEditor.h
        Source/DSP/IsolatorEQ.h
        Source/DSP/LiveStemsEngine.h
        Source/DSP/StemDeckEngine.h
        Source/DSP/DJEffectsRack.h
        Source/DSP/VDJEffectsBank.h
        Source/DSP/SamplerEngine.h
        Source/DSP/SynthPianoEngine.h
        Source/DSP/MicChannel.h
        Source/UI/ArdesyLookAndFeel.h
        Source/UI/VUMeterComponent.h
        Source/UI/SamplerPadComponent.h
        Source/UI/KeyboardPedalsComponent.h
        Source/UI/XYPadComponent.h
        Source/UI/FXTriggerButton.h
        Source/UI/StemsPanelComponent.h
)

target_include_directories(Ardesy61MasterFX
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/Source
)

juce_add_binary_data(Ardesy61Assets
    SOURCES
        Assets/CarlitoRegular.ttf
        Assets/CarlitoBold.ttf
)

target_compile_definitions(Ardesy61MasterFX
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
        JUCE_DIRECT2D=0
        JUCE_USE_DIRECTWRITE=0
)

target_link_libraries(Ardesy61MasterFX
    PRIVATE
        Ardesy61Assets
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
