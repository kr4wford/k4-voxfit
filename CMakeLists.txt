cmake_minimum_required(VERSION 3.24)

project(k4VoxFit VERSION 1.0.0 LANGUAGES C CXX)

# Use a JUCE checkout sitting next to this project if present (fast local
# builds); otherwise fetch the latest JUCE 8 automatically (CI, fresh clones).
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../JUCE/CMakeLists.txt")
    message(STATUS "k4VoxFit: using local JUCE at ../JUCE")
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../JUCE
                     ${CMAKE_BINARY_DIR}/JUCE)
else()
    message(STATUS "k4VoxFit: fetching JUCE via FetchContent")
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        master          # latest JUCE 8
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# Signalsmith Stretch (MIT) does the pitch-shift / time-stretch heavy lifting.
# Its CMake fetches signalsmith-linear unless the target already exists, so a
# local ../signalsmith-linear checkout is registered first when available.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../signalsmith-linear/CMakeLists.txt")
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../signalsmith-linear
                     ${CMAKE_BINARY_DIR}/signalsmith-linear)
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../signalsmith-stretch/CMakeLists.txt")
    message(STATUS "k4VoxFit: using local signalsmith-stretch at ../signalsmith-stretch")
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../signalsmith-stretch
                     ${CMAKE_BINARY_DIR}/signalsmith-stretch)
else()
    message(STATUS "k4VoxFit: fetching signalsmith-stretch via FetchContent")
    include(FetchContent)
    FetchContent_Declare(SignalsmithStretch
        GIT_REPOSITORY https://github.com/Signalsmith-Audio/signalsmith-stretch.git
        GIT_TAG        main
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(SignalsmithStretch)
endif()

juce_add_plugin(k4VoxFit
    COMPANY_NAME            "k4 Audio"
    BUNDLE_ID               "com.k4audio.k4voxfit"
    PLUGIN_MANUFACTURER_CODE K4au
    PLUGIN_CODE             Vfit
    FORMATS                 VST3 Standalone
    PRODUCT_NAME            "k4 VoxFit"
    IS_SYNTH                FALSE
    NEEDS_MIDI_INPUT        FALSE
    NEEDS_MIDI_OUTPUT       FALSE
    VST3_CATEGORIES         "Fx" "Tools")

target_sources(k4VoxFit PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/RetimeEngine.cpp
    Source/VocalCleanup.cpp
    Source/WaveformView.cpp)

target_compile_definitions(k4VoxFit PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(k4VoxFit PRIVATE
    juce::juce_audio_utils
    signalsmith-stretch
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags)

# Console smoke test for the offline engine
# (build with: cmake --build build --target k4VoxFitTests)
juce_add_console_app(k4VoxFitTests PRODUCT_NAME "k4VoxFitTests")
target_sources(k4VoxFitTests PRIVATE
    Tests/EngineTest.cpp
    Source/RetimeEngine.cpp
    Source/VocalCleanup.cpp)
target_compile_definitions(k4VoxFitTests PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)
target_link_libraries(k4VoxFitTests PRIVATE
    juce::juce_audio_basics
    juce::juce_events
    signalsmith-stretch
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
