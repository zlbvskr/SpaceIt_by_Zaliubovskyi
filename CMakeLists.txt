# SPDX-License-Identifier: AGPL-3.0-or-later
# Copyright (c) 2026 Roman Zaliubovskyi

cmake_minimum_required(VERSION 3.22...4.2)
project(SpaceIt VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

include(CTest)
option(SPACEIT_BUILD_PLUGIN "Build the plug-in formats" ON)


add_library(spaceit_dsp STATIC
    src/dsp/BandDetector.cpp
    src/dsp/DetectionSlopeFilter.cpp
    src/dsp/FreezeControl.cpp
    src/dsp/LinkedCutBank.cpp
    src/dsp/Monitoring.cpp
    src/dsp/OverlapFit.cpp
    src/dsp/SessionState.cpp
    src/dsp/SpaceItEngine.cpp)
target_include_directories(spaceit_dsp PUBLIC src)
target_compile_features(spaceit_dsp PUBLIC cxx_std_20)
set_target_properties(spaceit_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)


if(SPACEIT_BUILD_PLUGIN)
    enable_language(C)
    include(FetchContent)
    set(spaceit_juce_commit 654bdbc7a9db0dae90849b44abe91f339e9f0768)
    set(SPACEIT_JUCE_DIR "$ENV{SPACEIT_JUCE_DIR}" CACHE PATH "Optional local JUCE 9.0.6 source root")
    if(SPACEIT_JUCE_DIR)
        if(NOT EXISTS "${SPACEIT_JUCE_DIR}/CMakeLists.txt")
            message(FATAL_ERROR "SPACEIT_JUCE_DIR must point to the JUCE source root.")
        endif()
        file(STRINGS "${SPACEIT_JUCE_DIR}/CMakeLists.txt" juce_version_line
            REGEX "^project\\(JUCE VERSION 9\\.0\\.6 ")
        if(NOT juce_version_line)
            message(FATAL_ERROR "SpaceIt requires JUCE 9.0.6 (${spaceit_juce_commit}).")
        endif()
        set(spaceit_juce_source "${SPACEIT_JUCE_DIR}")
        add_subdirectory("${spaceit_juce_source}" juce EXCLUDE_FROM_ALL)
    else()
        FetchContent_Declare(juce
            URL "https://api.github.com/repos/juce-framework/JUCE/tarball/${spaceit_juce_commit}"
            URL_HASH SHA256=308ce6fd5aed19a5cf00747a1f839ecd16c21f88b61e3745e9de5100e13e2a96
            DOWNLOAD_NAME juce-654bdbc.tar.gz)
        FetchContent_MakeAvailable(juce)
        set(spaceit_juce_source "${juce_SOURCE_DIR}")
    endif()

    set(plugin_formats VST3 Standalone)
    if(APPLE AND NOT IOS)
        list(APPEND plugin_formats AU)
    endif()

    juce_add_plugin(SpaceIt
        PRODUCT_NAME "SpaceIt by Zaliubovskyi"
        PLUGIN_NAME "SpaceIt by Zaliubovskyi"
        COMPANY_NAME "Roman Zaliubovskyi"
        DESCRIPTION "SpaceIt sidechain dynamic EQ"
        BUNDLE_ID "com.romanzaliubovskyi.spaceit"
        PLUGIN_MANUFACTURER_CODE Rzlv
        PLUGIN_CODE SpIt
        FORMATS ${plugin_formats}
        VST3_CATEGORIES Fx EQ
        IS_SYNTH FALSE
        IS_MIDI_EFFECT FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD FALSE)

    set(skin_directory "${CMAKE_CURRENT_SOURCE_DIR}/ui/assets/webp")
    set(skin_webps cabinet knob_hero knob_standard knob_mini toggle_up toggle_down push
        screw_top_left screw_top_right screw_bottom_left screw_bottom_right)
    list(TRANSFORM skin_webps PREPEND "${skin_directory}/")
    list(TRANSFORM skin_webps APPEND ".webp")
    set(font_directory "${CMAKE_CURRENT_SOURCE_DIR}/ui/assets/fonts")
    set(cormorant_notice "${font_directory}/OFL.txt")
    set(pinyon_notice "${font_directory}/PinyonScript-OFL.txt")
    set(skin_resources ${skin_webps}
        "${font_directory}/CormorantGaramond-Light.ttf" "${cormorant_notice}"
        "${font_directory}/PinyonScript-Regular.ttf" "${pinyon_notice}")
    set(skin_bytes 0)
    foreach(asset IN LISTS skin_resources)
        file(SIZE "${asset}" asset_bytes)
        math(EXPR skin_bytes "${skin_bytes} + ${asset_bytes}")
    endforeach()
    if(skin_bytes GREATER 3000000)
        message(FATAL_ERROR "SpaceIt faceplate assets exceed the 3 MB embedded budget.")
    endif()
    juce_add_binary_data(SpaceItSkinAssets NAMESPACE SpaceItSkin HEADER_NAME SpaceItSkinData.h
        SOURCES ${skin_resources})
    set_target_properties(SpaceItSkinAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

    add_custom_command(TARGET SpaceIt_VST3 POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:SpaceIt_VST3>/../Resources"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${cormorant_notice}"
            "$<TARGET_FILE_DIR:SpaceIt_VST3>/../Resources/Cormorant-Garamond-OFL.txt"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${pinyon_notice}"
            "$<TARGET_FILE_DIR:SpaceIt_VST3>/../Resources/Pinyon-Script-OFL.txt"
        VERBATIM)

    add_library(spaceit_juce_settings INTERFACE)
    target_include_directories(spaceit_juce_settings SYSTEM INTERFACE "${spaceit_juce_source}/modules")
    target_compile_definitions(spaceit_juce_settings INTERFACE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)

    add_library(spaceit_ui OBJECT
        src/ui/AnalysisGraph.cpp
        src/ui/AnalysisGraphGlass.cpp
        src/ui/AnalysisGraphInteraction.cpp
        src/ui/AnalysisGraphMouse.cpp
        src/ui/AnalysisGraphPaint.cpp
        src/ui/AnalysisGraphPreview.cpp
        src/ui/AnalysisGraphRibbon.cpp
        src/ui/AnalysisGraphWaterfall.cpp
        src/ui/EngravingRenderer.cpp
        src/ui/EngravingRasterization.cpp
        src/ui/NumberFormatter.cpp
        src/ui/PanelInteraction.cpp
        src/ui/PanelMonitoring.cpp
        src/ui/PanelPreview.cpp
        src/ui/PanelSetup.cpp
        src/ui/ResponsePlot.cpp
        src/ui/SettingsDrawer.cpp
        src/ui/SettingsDrawerPaint.cpp
        src/ui/DrawerSurface.cpp
        src/ui/SpaceItEditor.cpp
        src/ui/SpaceKnob.cpp
        src/ui/SpectrumAnalyzer.cpp
        src/ui/assets/AssetCache.cpp
        src/ui/assets/FaceplateDrawing.cpp
        src/ui/assets/SpriteResampling.cpp)
    set_target_properties(spaceit_ui PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_compile_definitions(spaceit_ui PRIVATE SPACEIT_VERSION_STRING="${PROJECT_VERSION}")
    target_link_libraries(spaceit_ui PRIVATE spaceit_dsp spaceit_juce_settings SpaceItSkinAssets)
    target_sources(SpaceIt PRIVATE
        src/plugin/SpaceItProcessor.cpp
        src/plugin/ProcessorParameters.cpp
        src/plugin/ProcessorState.cpp)
    target_link_libraries(SpaceIt
        PUBLIC spaceit_dsp spaceit_juce_settings
        PRIVATE spaceit_ui SpaceItSkinAssets juce::juce_audio_utils)
endif()

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
