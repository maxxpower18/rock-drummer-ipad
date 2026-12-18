cmake_minimum_required(VERSION 3.22)

if(APPLE)
    project(RockDrummer VERSION 0.1.0 LANGUAGES C CXX OBJC OBJCXX)
else()
    project(RockDrummer VERSION 0.1.0 LANGUAGES C CXX)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(RD_BUILD_PLUGIN "Build the plugin (downloads JUCE)" ON)
if(IOS)
    option(RD_BUILD_TESTS "Build the engine tests" OFF)
else()
    option(RD_BUILD_TESTS "Build the engine tests" ON)
endif()

set(RD_ENGINE_SOURCES
    Source/engine/DrumTypes.cpp
    Source/engine/Engine.cpp
    Source/engine/Generator.cpp
    Source/engine/Library.cpp)

# ---------------------------------------------------------------- plugin
if(RD_BUILD_PLUGIN)
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)

    if(IOS)
        set(RD_PLUGIN_FORMATS AUv3 Standalone)
        set(RD_IS_SYNTH FALSE)
        set(RD_IS_MIDI_EFFECT TRUE)
        set(RD_AU_MAIN_TYPE kAudioUnitType_MIDIProcessor)
        set(RD_PLIST_TO_MERGE "<plist><dict><key>UIFileSharingEnabled</key><true/><key>LSSupportsOpeningDocumentsInPlace</key><true/></dict></plist>")
    else()
        set(RD_PLUGIN_FORMATS VST3)
        set(RD_IS_SYNTH TRUE)
        set(RD_IS_MIDI_EFFECT FALSE)
        set(RD_AU_MAIN_TYPE kAudioUnitType_MusicDevice)
        set(RD_PLIST_TO_MERGE "")
    endif()

    juce_add_plugin(RockDrummer
        COMPANY_NAME "maxxpower18"
        BUNDLE_ID "com.maxxpower18.rockdrummer"
        PLUGIN_MANUFACTURER_CODE Mxpw
        PLUGIN_CODE RkDr
        PRODUCT_NAME "Rock Drummer"
        FORMATS ${RD_PLUGIN_FORMATS}
        IS_SYNTH ${RD_IS_SYNTH}
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        IS_MIDI_EFFECT ${RD_IS_MIDI_EFFECT}
        AU_MAIN_TYPE ${RD_AU_MAIN_TYPE}
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD FALSE
        VST3_CATEGORIES Instrument Generator
        MICROPHONE_PERMISSION_ENABLED FALSE
        BLUETOOTH_PERMISSION_ENABLED FALSE
        NEEDS_STORE_KIT FALSE
        REQUIRES_FULL_SCREEN FALSE
        IPHONE_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight
        IPAD_SCREEN_ORIENTATIONS UIInterfaceOrientationLandscapeLeft UIInterfaceOrientationLandscapeRight UIInterfaceOrientationPortrait UIInterfaceOrientationPortraitUpsideDown
        ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/AppIcon.png"
        PLIST_TO_MERGE "${RD_PLIST_TO_MERGE}")

    target_sources(RockDrummer PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/KitPresets.cpp
        Source/MidiExport.cpp
        ${RD_ENGINE_SOURCES})

    if(IOS)
        target_sources(RockDrummer PRIVATE Source/IosMidiDrag.mm)
        set_source_files_properties(Source/IosMidiDrag.mm PROPERTIES
            COMPILE_FLAGS "-fobjc-arc")
        target_link_libraries(RockDrummer PRIVATE
            "-framework UIKit"
            "-framework UniformTypeIdentifiers")
    endif()

    target_compile_definitions(RockDrummer PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)

    target_link_libraries(RockDrummer
        PRIVATE
            juce::juce_audio_processors
            juce::juce_audio_utils
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
endif()

# ---------------------------------------------------------------- tests
if(RD_BUILD_TESTS)
    enable_testing()
    add_executable(EngineTests tests/EngineTests.cpp ${RD_ENGINE_SOURCES})
    add_test(NAME EngineTests COMMAND EngineTests)
endif()
