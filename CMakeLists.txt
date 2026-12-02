cmake_minimum_required(VERSION 3.22)

# Universal binary on Mac: runs natively on Apple Silicon and Intel
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")

project(GAB1EQ VERSION 1.4.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE: uses a local copy in ./JUCE if present, otherwise downloads it
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# Copy the finished plugin into the system plug-in folders after building.
# On by default on Mac (your user folder, no admin needed); off on Windows,
# where the VST3 folder needs admin rights.
if(APPLE)
    set(GAB1_COPY_AFTER_BUILD TRUE)
else()
    set(GAB1_COPY_AFTER_BUILD FALSE)
endif()

juce_add_plugin(GAB1EQ
    COMPANY_NAME "Elteko Sound Design"
    COMPANY_WEBSITE ""
    BUNDLE_ID com.eltekosound.gab1eq
    PLUGIN_MANUFACTURER_CODE Eltk
    PLUGIN_CODE Gab1
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "GAB-1 EQ"
    DESCRIPTION "Parametric EQ"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx EQ
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${GAB1_COPY_AFTER_BUILD})

target_sources(GAB1EQ PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/EqGraph.cpp)

target_include_directories(GAB1EQ PRIVATE Source)

target_compile_definitions(GAB1EQ PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

# Only used for test builds on headless Linux machines
option(GAB1_HEADLESS_LINUX_CHECK "Build without ALSA/Xrandr etc. (compile check only)" OFF)
if(GAB1_HEADLESS_LINUX_CHECK)
    target_compile_definitions(GAB1EQ PUBLIC
        JUCE_ALSA=0 JUCE_JACK=0
        JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_USE_XSHM=0 JUCE_USE_XRENDER=0)
endif()

target_link_libraries(GAB1EQ
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Optional test program (runs the processor without a DAW): -DGAB1_BUILD_TESTS=ON
option(GAB1_BUILD_TESTS "Build the GAB-1 EQ test program" OFF)
if(GAB1_BUILD_TESTS)
    juce_add_console_app(Gab1Tests PRODUCT_NAME "Gab1Tests")
    target_sources(Gab1Tests PRIVATE
        Tests/PluginTest.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/EqGraph.cpp)
    target_include_directories(Gab1Tests PRIVATE Source)
    target_compile_definitions(Gab1Tests PRIVATE
        JucePlugin_Name="GAB-1 EQ" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    if(GAB1_HEADLESS_LINUX_CHECK)
        target_compile_definitions(Gab1Tests PRIVATE
            JUCE_ALSA=0 JUCE_JACK=0 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0)
    endif()
    target_link_libraries(Gab1Tests PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
