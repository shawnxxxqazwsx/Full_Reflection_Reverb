cmake_minimum_required(VERSION 3.22)

# Must be set before project() so Xcode/Ninja get -mmacosx-version-min.
if(APPLE AND NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
endif()

project(FullReflectionReverb VERSION 1.2.12 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Keep JUCE parameter round-trips and opposite-source cancellation consistent
# with the selected non-FMA reference. Apple arm64 otherwise contracts a*b+c
# implicitly, turning requested 0 dB into tiny nonzero gains and leaving a
# fused-accumulation cancellation residual. Explicit std::fma remains explicit.
add_compile_options($<$<COMPILE_LANG_AND_ID:CXX,GNU,Clang,AppleClang>:-ffp-contract=off>)

option(FULLREFLECTION_BUILD_TESTS "Build console ISM/FDN sanity checks" ON)
option(FULLREFLECTION_BUILD_PLUGIN "Fetch JUCE and build VST3/AU/Standalone" ON)
option(FRR_LISTENING_DEBUG_UI "Knobs-only listening editor (Plan stays compiled; OFF restores v7e Plan)" ON)
option(FRR_DEV_DEBUG_UI "Hidden dev page (image counts / EDC / Focus metadata); ship OFF" OFF)
option(FRR_BUILD_UI_SNAPSHOT "Headless editor PNG snapshot tool (docs/ui), needs JUCE" OFF)
option(FRR_COPY_PLUGIN_AFTER_BUILD "Copy built plugins to user install folders (enable only after validation)" OFF)

set(FR_DSP_SOURCES
    Source/ImageSourceEngine.cpp
    Source/FdnReverb.cpp
    Source/ComplexFdn.cpp
    Source/MultiSourceRoom.cpp
    Source/ReceiverField.cpp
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
    target_compile_definitions(IsmSanityCheck PRIVATE FRR_LISTENING_DEBUG_UI=1 FRR_DEV_DEBUG_UI=0)

    enable_testing()
    if(UNIX)
        find_package(Threads REQUIRED)
        add_executable(GeometryStackRegression Tests/GeometryStackRegression.cpp ${FR_DSP_SOURCES})
        target_include_directories(GeometryStackRegression PRIVATE Source)
        target_link_libraries(GeometryStackRegression PRIVATE Threads::Threads)
        add_test(NAME GeometryStackRegression COMMAND GeometryStackRegression)
    endif()
    add_executable(ReceiverFieldCheck Tests/ReceiverFieldCheck.cpp Source/ReceiverField.cpp)
    target_include_directories(ReceiverFieldCheck PRIVATE Source)
    add_test(NAME ReceiverFieldCheck COMMAND ReceiverFieldCheck)
    add_test(NAME IsmSanityCheck COMMAND IsmSanityCheck)
    add_executable(Hash6Regression Tests/Hash6Regression.cpp)
    target_include_directories(Hash6Regression PRIVATE Source)
    add_test(NAME Hash6Regression COMMAND Hash6Regression)

    add_executable(LoopShelfCheck
        Tests/LoopShelf.cpp
        Source/FdnReverb.cpp
    )
    target_include_directories(LoopShelfCheck PRIVATE Source)
    target_compile_features(LoopShelfCheck PRIVATE cxx_std_17)
    add_test(NAME LoopShelfCheck COMMAND LoopShelfCheck)

    add_executable(FdnLoopDiffuserLossCheck
        Tests/FdnLoopDiffuserLossCheck.cpp
        Source/FdnReverb.cpp
    )
    target_include_directories(FdnLoopDiffuserLossCheck PRIVATE Source)
    add_test(NAME FdnLoopDiffuserLossCheck COMMAND FdnLoopDiffuserLossCheck)

    add_executable(MsLateDiffuserCheck Tests/MsLateDiffuserCheck.cpp)
    target_include_directories(MsLateDiffuserCheck PRIVATE Source)
    add_test(NAME MsLateDiffuserCheck COMMAND MsLateDiffuserCheck)

    add_executable(ScatterSmearCheck Tests/ScatterSmearCheck.cpp)
    target_include_directories(ScatterSmearCheck PRIVATE Source)
    add_test(NAME ScatterSmearCheck COMMAND ScatterSmearCheck)

    foreach(check ScatterOnsetRegression ScatterEpsilonEdges)
        add_executable(${check} Tests/${check}.cpp Source/ImageSourceEngine.cpp)
        target_include_directories(${check} PRIVATE Source)
        add_test(NAME ${check} COMMAND ${check})
    endforeach()

    add_executable(LagrangeDelayCheck Tests/LagrangeDelayCheck.cpp)
    target_include_directories(LagrangeDelayCheck PRIVATE Source)
    add_test(NAME LagrangeDelayCheck COMMAND LagrangeDelayCheck)

    find_package(Threads REQUIRED)
    target_link_libraries(ReceiverFieldCheck PRIVATE Threads::Threads)
    foreach(check IsmTimeLaneRegression MultiSourcePositionProjectionRegression MultiSourceStagedResetRegression MultiSourceRoomRegression MultiSourcePublicationRegression FdnPairedRecoveryRegression IsmAuditRegression FdnAuditRegression FdnSideDecodeCheck IsmPublicationCheck PairedGeometryCheck HfPatternCacheCheck)
        add_executable(${check} Tests/${check}.cpp ${FR_DSP_SOURCES})
        target_include_directories(${check} PRIVATE Source)
        target_link_libraries(${check} PRIVATE Threads::Threads)
        add_test(NAME ${check} COMMAND ${check})
    endforeach()
endif()

# ---------------------------------------------------------------------------
# JUCE plugin: VST3 + AU (macOS) + Standalone
# ---------------------------------------------------------------------------
if(FULLREFLECTION_BUILD_PLUGIN)
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.10
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)

    # Comfortaa official statics (display) and Figtree static instances (text).
    # See Fonts/NOTICE.txt. Licenses are copied next to the built bundles below.
    juce_add_binary_data(FrrUiFonts
        NAMESPACE FrrFonts
        HEADER_NAME FrrFonts.h
        SOURCES
            Fonts/comfortaa/Comfortaa-Light.ttf
            Fonts/comfortaa/Comfortaa-SemiBold.ttf
            Fonts/comfortaa/Comfortaa-Bold.ttf
            Fonts/figtree/Figtree-600.ttf
            Fonts/figtree/Figtree-650.ttf
            Fonts/figtree/Figtree-700.ttf
            Fonts/figtree/Figtree-750.ttf
            Fonts/figtree/Figtree-800.ttf
    )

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
        PRODUCT_NAME "Lumora Veil"
        VERSION ${PROJECT_VERSION}
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD ${FRR_COPY_PLUGIN_AFTER_BUILD}
        VST3_CATEGORIES Reverb
        AU_MAIN_TYPE kAudioUnitType_Effect
        AU_EXPORT_PREFIX FullReflectionReverbAU
        AU_SANDBOX_SAFE TRUE
        HARDENED_RUNTIME_ENABLED ${APPLE}
        MICROPHONE_PERMISSION_ENABLED FALSE
    )

    set(FR_PLUGIN_SOURCES
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/PlanEditor.cpp
        Source/ConsoleLook.cpp
        Source/ConsoleKnob.cpp
        Source/MeterBridge.cpp
        Source/PositionPad.cpp
        Source/RoomPlanComponent.cpp
        Source/ElevationComponent.cpp
        Source/RoomPlanPanel.cpp
        ${FR_DSP_SOURCES}
    )

    target_sources(FullReflectionReverb
        PRIVATE
            ${FR_PLUGIN_SOURCES}
            Source/PluginProcessor.h
            Source/PluginEditor.h
            Source/PlanEditor.h
            Source/Parameters.h
            Source/RoomSizePresets.h
            Source/FanWrapPresets.h
            Source/PlanTypes.h
            Source/PlanGeometry.h
            Source/PlanLook.h
            Source/RoomPlanComponent.h
            Source/ElevationComponent.h
            Source/RoomPlanPanel.h
            Source/SpeakerLayout.h
            Source/ImageSourceEngine.h
            Source/FdnReverb.h
            Source/DspCommon.h
            Source/EdcExport.h
            Source/Materials.h
            Source/ScatterSmear.h
            Source/UiMode.h
            Source/UiCatalog.h
            Source/UiTokens.h
            Source/ConsoleLook.h
            Source/ConsoleKnob.h
            Source/MeterBridge.h
            Source/PositionPad.h
    )

    target_include_directories(FullReflectionReverb PRIVATE Source)

    target_compile_definitions(FullReflectionReverb
        PUBLIC
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_VST3_CAN_REPLACE_VST2=0
            JUCE_REPORT_APP_USAGE=0
        PRIVATE
            FRR_LISTENING_DEBUG_UI=$<BOOL:${FRR_LISTENING_DEBUG_UI}>
            FRR_DEV_DEBUG_UI=$<BOOL:${FRR_DEV_DEBUG_UI}>
    )

    target_link_libraries(FullReflectionReverb
        PRIVATE
            FrrUiFonts
            juce::juce_audio_utils
            juce::juce_dsp
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
    )

    # Processor-level DSP checks (C1 / H4 / H5 / M5). No editor sources.
    # Same option as IsmSanityCheck. FRR_DSP_BATCH1_TEST is only defined here,
    # so the shipping plugin target does not compile the test editor stub.
    if(FULLREFLECTION_BUILD_TESTS)
        juce_add_console_app(FrrDspBatch1 PRODUCT_NAME "FrrDspBatch1")
        target_sources(FrrDspBatch1 PRIVATE
            Tests/DspBatch1.cpp
            Source/PluginProcessor.cpp
            ${FR_DSP_SOURCES})
        target_include_directories(FrrDspBatch1 PRIVATE Source)
        target_compile_definitions(FrrDspBatch1
            PRIVATE
                JUCE_WEB_BROWSER=0
                JUCE_USE_CURL=0
                JUCE_MODAL_LOOPS_PERMITTED=1
                FRR_DSP_BATCH1_TEST=1
                FRR_LISTENING_DEBUG_UI=1
                FRR_DEV_DEBUG_UI=0)
        target_link_libraries(FrrDspBatch1
            PRIVATE
                juce::juce_audio_utils
                juce::juce_dsp
                juce::juce_recommended_config_flags)
        add_test(NAME FrrDspBatch1 COMMAND FrrDspBatch1)

        juce_add_console_app(FrrDspBatch2 PRODUCT_NAME "FrrDspBatch2")
        target_sources(FrrDspBatch2 PRIVATE
            Tests/DspBatch2.cpp
            Source/PluginProcessor.cpp
            ${FR_DSP_SOURCES})
        target_include_directories(FrrDspBatch2 PRIVATE Source)
        target_compile_definitions(FrrDspBatch2
            PRIVATE
                JUCE_WEB_BROWSER=0
                JUCE_USE_CURL=0
                JUCE_MODAL_LOOPS_PERMITTED=1
                FRR_DSP_BATCH1_TEST=1
                FRR_LISTENING_DEBUG_UI=1
                FRR_DEV_DEBUG_UI=0)
        target_link_libraries(FrrDspBatch2
            PRIVATE
                juce::juce_audio_utils
                juce::juce_dsp
                juce::juce_recommended_config_flags)
        add_test(NAME FrrDspBatch2 COMMAND FrrDspBatch2)

        juce_add_console_app(ProcessorAuditRegression PRODUCT_NAME "ProcessorAuditRegression")
        target_sources(ProcessorAuditRegression PRIVATE Tests/ProcessorAuditRegression.cpp
            Source/PluginProcessor.cpp ${FR_DSP_SOURCES})
        target_include_directories(ProcessorAuditRegression PRIVATE Source)
        target_compile_definitions(ProcessorAuditRegression PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
            JUCE_MODAL_LOOPS_PERMITTED=1 FRR_DSP_BATCH1_TEST=1 FRR_LISTENING_DEBUG_UI=1 FRR_DEV_DEBUG_UI=0)
        target_link_libraries(ProcessorAuditRegression PRIVATE juce::juce_audio_utils juce::juce_dsp
            juce::juce_recommended_config_flags)
        add_test(NAME ProcessorAuditRegression COMMAND ProcessorAuditRegression)

        juce_add_console_app(SourceSceneUiCheck PRODUCT_NAME "SourceSceneUiCheck")
        target_sources(SourceSceneUiCheck PRIVATE Tests/SourceSceneUiCheck.cpp)
        target_include_directories(SourceSceneUiCheck PRIVATE Source)
        target_compile_definitions(SourceSceneUiCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
            JUCE_MODAL_LOOPS_PERMITTED=1 FRR_LISTENING_DEBUG_UI=1 FRR_DEV_DEBUG_UI=0)
        target_link_libraries(SourceSceneUiCheck PRIVATE FullReflectionReverb FrrUiFonts
            juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
        add_test(NAME SourceSceneUiCheck COMMAND SourceSceneUiCheck)

        juce_add_console_app(ProcessorMultiSourceRegression PRODUCT_NAME "ProcessorMultiSourceRegression")
        target_sources(ProcessorMultiSourceRegression PRIVATE Tests/ProcessorMultiSourceRegression.cpp
            Source/PluginProcessor.cpp ${FR_DSP_SOURCES})
        target_include_directories(ProcessorMultiSourceRegression PRIVATE Source)
        target_compile_definitions(ProcessorMultiSourceRegression PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
            JUCE_MODAL_LOOPS_PERMITTED=1 FRR_DSP_BATCH1_TEST=1 FRR_LISTENING_DEBUG_UI=1 FRR_DEV_DEBUG_UI=0)
        target_link_libraries(ProcessorMultiSourceRegression PRIVATE juce::juce_audio_utils juce::juce_dsp
            juce::juce_recommended_config_flags)
        add_test(NAME ProcessorMultiSourceRegression COMMAND ProcessorMultiSourceRegression)

        juce_add_console_app(ProcessorStereoInputRegression PRODUCT_NAME "ProcessorStereoInputRegression")
        target_sources(ProcessorStereoInputRegression PRIVATE Tests/ProcessorStereoInputRegression.cpp
            Source/PluginProcessor.cpp ${FR_DSP_SOURCES})
        target_include_directories(ProcessorStereoInputRegression PRIVATE Source)
        target_compile_definitions(ProcessorStereoInputRegression PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
            JUCE_MODAL_LOOPS_PERMITTED=1 FRR_DSP_BATCH1_TEST=1 FRR_LISTENING_DEBUG_UI=1 FRR_DEV_DEBUG_UI=0)
        target_link_libraries(ProcessorStereoInputRegression PRIVATE juce::juce_audio_utils juce::juce_dsp
            juce::juce_recommended_config_flags)
        add_test(NAME ProcessorStereoInputRegression COMMAND ProcessorStereoInputRegression)
    endif()

    # Headless editor → PNG (docs/ui screenshots). Run under Xvfb on Linux.
    if(FRR_BUILD_UI_SNAPSHOT)
        juce_add_console_app(FrrUiSnapshot PRODUCT_NAME "FrrUiSnapshot")
        target_sources(FrrUiSnapshot PRIVATE Tools/UiSnapshot.cpp ${FR_PLUGIN_SOURCES})
        target_include_directories(FrrUiSnapshot PRIVATE Source)
        target_compile_definitions(FrrUiSnapshot
            PRIVATE
                JUCE_WEB_BROWSER=0
                JUCE_USE_CURL=0
                JUCE_MODAL_LOOPS_PERMITTED=1
                FRR_LISTENING_DEBUG_UI=$<BOOL:${FRR_LISTENING_DEBUG_UI}>
                FRR_DEV_DEBUG_UI=$<BOOL:${FRR_DEV_DEBUG_UI}>
        )
        target_link_libraries(FrrUiSnapshot
            PRIVATE
                FrrUiFonts
                juce::juce_audio_utils
                juce::juce_dsp
                juce::juce_recommended_config_flags
        )
    endif()

    # OFL requires the license to travel with the fonts. Copy NOTICE + both
    # OFL.txt files into each bundle, and install the same trio.
    function(frr_copy_font_licenses target dest)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory
                    "${dest}/comfortaa" "${dest}/figtree"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_SOURCE_DIR}/Fonts/NOTICE.txt" "${dest}/NOTICE.txt"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_SOURCE_DIR}/Fonts/comfortaa/OFL.txt" "${dest}/comfortaa/OFL.txt"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${CMAKE_SOURCE_DIR}/Fonts/figtree/OFL.txt" "${dest}/figtree/OFL.txt"
            VERBATIM)
    endfunction()

    if(APPLE)
        frr_copy_font_licenses(FullReflectionReverb_VST3
            "$<TARGET_FILE_DIR:FullReflectionReverb_VST3>/../Resources/Licenses")
        frr_copy_font_licenses(FullReflectionReverb_AU
            "$<TARGET_FILE_DIR:FullReflectionReverb_AU>/../Resources/Licenses")
        frr_copy_font_licenses(FullReflectionReverb_Standalone
            "$<TARGET_FILE_DIR:FullReflectionReverb_Standalone>/../Resources/Licenses")
    else()
        frr_copy_font_licenses(FullReflectionReverb_VST3
            "$<TARGET_FILE_DIR:FullReflectionReverb_VST3>/../Resources/Licenses")
        frr_copy_font_licenses(FullReflectionReverb_Standalone
            "$<TARGET_FILE_DIR:FullReflectionReverb_Standalone>/Licenses")
    endif()

    install(FILES "${CMAKE_SOURCE_DIR}/Fonts/NOTICE.txt" DESTINATION Licenses)
    install(FILES "${CMAKE_SOURCE_DIR}/Fonts/comfortaa/OFL.txt" DESTINATION Licenses/comfortaa)
    install(FILES "${CMAKE_SOURCE_DIR}/Fonts/figtree/OFL.txt" DESTINATION Licenses/figtree)
endif()
