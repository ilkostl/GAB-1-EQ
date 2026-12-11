cmake_minimum_required(VERSION 3.22)

# Universal binary on Mac: runs natively on Apple Silicon and Intel
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")

project(GAB1COMP VERSION 0.3.0)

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
    set(GABCOMP_COPY_AFTER_BUILD TRUE)
else()
    set(GABCOMP_COPY_AFTER_BUILD FALSE)
endif()

juce_add_plugin(GAB1COMP
    COMPANY_NAME "Elteko Sound Design"
    COMPANY_WEBSITE ""
    BUNDLE_ID com.eltekosound.gab1comp
    PLUGIN_MANUFACTURER_CODE Eltk
    PLUGIN_CODE GbC1
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "GAB-1 COMP"
    DESCRIPTION "Compressor"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Dynamics
    AU_MAIN_TYPE kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD ${GABCOMP_COPY_AFTER_BUILD})

target_sources(GAB1COMP PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/Displays.cpp)

target_include_directories(GAB1COMP PRIVATE Source)

target_compile_definitions(GAB1COMP PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

# Only used for test builds on headless Linux machines
option(GABCOMP_HEADLESS_LINUX_CHECK "Build without ALSA/Xrandr etc. (compile check only)" OFF)
if(GABCOMP_HEADLESS_LINUX_CHECK)
    target_compile_definitions(GAB1COMP PUBLIC
        JUCE_ALSA=0 JUCE_JACK=0
        JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_USE_XSHM=0 JUCE_USE_XRENDER=0)
endif()

target_link_libraries(GAB1COMP
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Optional test program (runs the processor without a DAW): -DGABCOMP_BUILD_TESTS=ON
option(GABCOMP_BUILD_TESTS "Build the GAB-1 COMP test program" OFF)
if(GABCOMP_BUILD_TESTS)
    juce_add_console_app(CompTests PRODUCT_NAME "CompTests")
    target_sources(CompTests PRIVATE
        Tests/PluginTest.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/Displays.cpp)
    target_include_directories(CompTests PRIVATE Source)
    target_compile_definitions(CompTests PRIVATE
        JucePlugin_Name="GAB-1 COMP" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    if(GABCOMP_HEADLESS_LINUX_CHECK)
        target_compile_definitions(CompTests PRIVATE
            JUCE_ALSA=0 JUCE_JACK=0 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0)
    endif()
    target_link_libraries(CompTests PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
