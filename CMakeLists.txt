cmake_minimum_required(VERSION 3.22)

project(MidiMapperEvo VERSION 0.1.3 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(APPLE)
    # Apple Silicon target
    set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "Build architecture" FORCE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version" FORCE)
endif()

if(MSVC)
    # Static CRT so the plug-in has no Visual C++ redistributable dependency.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# Copying into the system VST3 folder needs admin rights on Windows, so it is
# opt-in there. On macOS it installs to ~/Library/Audio/Plug-Ins/VST3.
if(APPLE)
    set(_copy_default ON)
else()
    set(_copy_default OFF)
endif()
option(MMAP_COPY_PLUGIN "Copy the built plug-in into the system VST3 folder" ${_copy_default})

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(MidiMapperEvo
    COMPANY_NAME              "SLM"
    PLUGIN_MANUFACTURER_CODE  Slmm
    PLUGIN_CODE               Mnmp
    FORMATS                   VST3
    PRODUCT_NAME              "MIDI notes mapper"
    # Built as an instrument with a pass-through stereo bus rather than a pure
    # MIDI effect: Cubase hides VST3 plug-ins with no audio buses and only
    # hosts its own MIDI inserts, so it must load on an Instrument track.
    IS_SYNTH                  TRUE
    IS_MIDI_EFFECT            FALSE
    NEEDS_MIDI_INPUT          TRUE
    NEEDS_MIDI_OUTPUT         TRUE
    VST3_CATEGORIES           "Instrument" "Tools"
    AU_MAIN_TYPE              "kAudioUnitType_MIDIProcessor"
    COPY_PLUGIN_AFTER_BUILD   ${MMAP_COPY_PLUGIN}
)

juce_generate_juce_header(MidiMapperEvo)

target_sources(MidiMapperEvo PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/CurveEditor.cpp
    Source/MappingRowComponent.cpp
)

target_compile_definitions(MidiMapperEvo PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
)

target_link_libraries(MidiMapperEvo PRIVATE
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_gui_extra
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)
