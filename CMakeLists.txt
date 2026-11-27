cmake_minimum_required(VERSION 3.22)

project(MateoMastering VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(NOT DEFINED JUCE_DIR)
    set(JUCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/JUCE)
endif()
add_subdirectory(${JUCE_DIR} JUCE)

juce_add_plugin(MateoMastering
    COMPANY_NAME                "Mateo"
    PLUGIN_MANUFACTURER_CODE    Mteo
    PLUGIN_CODE                 MtMp
    PRODUCT_NAME                "Mateo Mastering Procesor"
    FORMATS                     VST3
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES             Fx Mastering
    COPY_PLUGIN_AFTER_BUILD     FALSE)

# all source files sit next to this CMakeLists.txt (no subfolder)
target_sources(MateoMastering PRIVATE
    PluginProcessor.cpp
    PluginEditor.cpp
    UIComponents.cpp
    Scopes.cpp
    Learn.cpp)

target_compile_definitions(MateoMastering PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(MateoMastering
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
