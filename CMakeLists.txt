cmake_minimum_required(VERSION 3.22)

project(FullReflectionReverb VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(FULLREFLECTION_BUILD_TESTS "Build console ISM/FDN sanity checks" ON)
option(FULLREFLECTION_BUILD_PLUGIN "Fetch JUCE and build VST3/AU/Standalone" ON)

set(FR_DSP_SOURCES
    Source/ImageSourceEngine.cpp
    Source/FdnReverb.cpp
)

# ---------------------------------------------------------------------------
# Headless DSP tests (no JUCE)
# ---------------------------------------------------------------------------
if(FULLREFLECTION_BUILD_TESTS)
    add_executable(IsmSanityCheck
        Tests/IsmSanityCheck.cpp
        ${FR_DSP_SOURCES}
    )
    target_include_directories(IsmSanityCheck PRIVATE Source)
    target_compile_features(IsmSanityCheck PRIVATE cxx_std_17)

    enable_testing()
    add_test(NAME IsmSanityCheck COMMAND IsmSanityCheck)
endif()

# ---------------------------------------------------------------------------
# JUCE plugin: VST3 + AU (macOS) + Standalone
# ---------------------------------------------------------------------------
if(FULLREFLECTION_BUILD_PLUGIN)
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.8
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)

    if(APPLE)
        set(FR_FORMATS VST3 AU Standalone)
    else()
        set(FR_FORMATS VST3 Standalone)
    endif()

    juce_add_plugin(FullReflectionReverb
        COMPANY_NAME "FullReflection"
        BUNDLE_ID com.fullreflection.reverb
        PLUGIN_MANUFACTURER_CODE FlRf
        PLUGIN_CODE FrRv
        FORMATS ${FR_FORMATS}
        PRODUCT_NAME "全反射混响"
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD ${APPLE}
        VST3_CATEGORIES Reverb
        AU_MAIN_TYPE kAudioUnitType_Effect
        MICROPHONE_PERMISSION_ENABLED FALSE
    )

    target_sources(FullReflectionReverb
        PRIVATE
            Source/PluginProcessor.cpp
            Source/PluginEditor.cpp
            ${FR_DSP_SOURCES}
            Source/PluginProcessor.h
            Source/PluginEditor.h
            Source/Parameters.h
            Source/ImageSourceEngine.h
            Source/FdnReverb.h
            Source/DspCommon.h
    )

    target_include_directories(FullReflectionReverb PRIVATE Source)

    target_compile_definitions(FullReflectionReverb
        PUBLIC
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_VST3_CAN_REPLACE_VST2=0
            JUCE_DISPLAY_SPLASH_SCREEN=0
            JUCE_REPORT_APP_USAGE=0
    )

    target_link_libraries(FullReflectionReverb
        PRIVATE
            juce::juce_audio_utils
            juce::juce_dsp
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
    )
endif()
