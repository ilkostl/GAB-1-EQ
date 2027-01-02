cmake_minimum_required(VERSION 3.22)

# Universal binary on Mac: runs natively on Apple Silicon and Intel
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Mac architectures")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(GABSAMPLER VERSION 0.3.3)

# The name people see: in the window, in the DAW's list, on the app and on the downloads. Change it here and nowhere else.
# GABSAMPLER, the bundle ID, the two codes and the folder in Core::folder() are never shown. They must stay as they are, because
# saved projects and presets are found by them.
set(VISIBLE_NAME "GAB-SOUNDCRATE")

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
    enable_language(OBJCXX)
    set(GABSAMPLER_COPY_AFTER_BUILD TRUE)
else()
    set(GABSAMPLER_COPY_AFTER_BUILD FALSE)
endif()

juce_add_plugin(GABSAMPLER
    COMPANY_NAME "Elteko Sound Design"
    COMPANY_WEBSITE ""
    BUNDLE_ID com.eltekosound.gabsampler
    PLUGIN_MANUFACTURER_CODE Eltk
    PLUGIN_CODE GbS1
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "${VISIBLE_NAME}"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/UI/icon/icon.png"
    ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/UI/icon/icon-small.png"
    DESCRIPTION "Drum and instrument sampler"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    NEEDS_WEB_BROWSER TRUE
    NEEDS_WEBVIEW2 TRUE
    VST3_CATEGORIES Instrument Sampler
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    MICROPHONE_PERMISSION_ENABLED FALSE
    COPY_PLUGIN_AFTER_BUILD ${GABSAMPLER_COPY_AFTER_BUILD})

# The page of the window, and what a new copy of the plugin starts with
juce_add_binary_data(GABSAMPLER_Data SOURCES UI/index.html UI/default.json UI/title.png)

set(GABSAMPLER_SOURCES
    Source/Engine.cpp
    Source/SampleData.cpp
    Source/Core.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)
if(APPLE)
    list(APPEND GABSAMPLER_SOURCES Source/MacDrops.mm)
endif()

if(NOT MSVC) # the engine asks "exactly zero?" on purpose, like the web app it was carried over from
    set_source_files_properties(${GABSAMPLER_SOURCES} PROPERTIES COMPILE_OPTIONS "-Wno-float-equal;-Wno-shadow")
endif()

target_sources(GABSAMPLER PRIVATE ${GABSAMPLER_SOURCES})
target_sources(GABSAMPLER_Standalone PRIVATE Source/Standalone.cpp)
target_include_directories(GABSAMPLER PRIVATE Source)
target_include_directories(GABSAMPLER_Standalone PRIVATE Source)

set(GABSAMPLER_DEFINITIONS
    JUCE_WEB_BROWSER=1
    JUCE_USE_WIN_WEBVIEW2_WITH_STATIC_LINKING=1
    JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
target_compile_definitions(GABSAMPLER PUBLIC ${GABSAMPLER_DEFINITIONS} JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1)

target_link_libraries(GABSAMPLER
    PRIVATE
        GABSAMPLER_Data
        juce::juce_audio_utils
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Optional test program (runs the plugin without a DAW): -DGABSAMPLER_BUILD_TESTS=ON
option(GABSAMPLER_BUILD_TESTS "Build the test program" OFF)
if(GABSAMPLER_BUILD_TESTS)
    juce_add_console_app(SamplerTests PRODUCT_NAME "SamplerTests" NEEDS_WEB_BROWSER TRUE NEEDS_WEBVIEW2 TRUE)
    target_sources(SamplerTests PRIVATE Tests/PluginTest.cpp ${GABSAMPLER_SOURCES})
    target_include_directories(SamplerTests PRIVATE Source)
    if(APPLE) # only for the machine that runs it
        set_target_properties(SamplerTests PROPERTIES OSX_ARCHITECTURES ${CMAKE_HOST_SYSTEM_PROCESSOR})
    endif()
    target_compile_definitions(SamplerTests PRIVATE ${GABSAMPLER_DEFINITIONS} JucePlugin_Name="${VISIBLE_NAME}" JucePlugin_VersionString="${PROJECT_VERSION}" JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(SamplerTests PRIVATE GABSAMPLER_Data juce::juce_audio_utils juce::juce_gui_extra juce::juce_recommended_config_flags)
endif()
