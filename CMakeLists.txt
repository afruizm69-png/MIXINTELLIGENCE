cmake_minimum_required(VERSION 3.22)

# macOS: binario universal (Apple Silicon + Intel). Debe definirse antes de project().
if(APPLE)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
endif()

project(MixIntelligence VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Windows: runtime estático => el plugin no depende de los redistribuibles de Visual C++
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(MI_CORE_ONLY    "Compilar solo el núcleo DSP y los tests (sin JUCE)" OFF)
option(MI_BUILD_TESTS  "Compilar los tests del núcleo DSP" ON)
option(MI_COPY_PLUGIN  "Copiar el VST3 a la carpeta de plugins del sistema tras compilar" OFF)

# ------------------------------------------------------------------ Núcleo DSP (sin dependencias)
add_library(mi_core STATIC
    Source/Core/LoudnessMeter.cpp
    Source/Core/TruePeakMeter.cpp
    Source/Core/SpectralAnalyzer.cpp
    Source/Core/Analyzer.cpp
    Source/Core/OfflineAnalysis.cpp
    Source/Core/GenreProfiles.cpp
    Source/Core/ComparisonEngine.cpp
    Source/Core/RecommendationEngine.cpp
    Source/Core/CorrectionProcessor.cpp
    Source/Core/ExplanationBuilder.cpp)
target_include_directories(mi_core PUBLIC Source/Core)
set_target_properties(mi_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(mi_core PRIVATE /W4 /O2 /fp:fast /utf-8)
else()
    target_compile_options(mi_core PRIVATE -Wall -Wextra -O3)
endif()

if(MI_BUILD_TESTS)
    add_executable(mi_core_tests Tests/CoreTests.cpp)
    target_link_libraries(mi_core_tests PRIVATE mi_core)
    if(MSVC)
        target_compile_options(mi_core_tests PRIVATE /utf-8)
    endif()
    enable_testing()
    add_test(NAME mi_core_tests COMMAND mi_core_tests)
endif()

if(MI_CORE_ONLY)
    return()
endif()

# ------------------------------------------------------------------ JUCE
# Prioridad: -DJUCE_DIR=/ruta/a/JUCE  >  ./JUCE  >  ../JUCE  >  descarga automática (FetchContent)
if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${JUCE_DIR}" JUCE)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/JUCE/CMakeLists.txt")
    add_subdirectory(JUCE)
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../JUCE/CMakeLists.txt")
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../JUCE" JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(MI_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND MI_FORMATS AU)
endif()

juce_add_plugin(MixIntelligence
    PRODUCT_NAME                "MIX INTELLIGENCE"
    COMPANY_NAME                "Mix Intelligence"
    BUNDLE_ID                   "com.mixintelligence.plugin"
    PLUGIN_MANUFACTURER_CODE    MxIn
    PLUGIN_CODE                 MxI1
    FORMATS                     ${MI_FORMATS}
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES             Fx Analyzer Tools
    AU_MAIN_TYPE                kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD     ${MI_COPY_PLUGIN}
    MICROPHONE_PERMISSION_ENABLED FALSE)

target_sources(MixIntelligence PRIVATE
    Source/Plugin/PluginProcessor.cpp
    Source/Plugin/PluginEditor.cpp
    Source/Plugin/MixAnalysisEngine.cpp
    Source/Plugin/ReferenceLibrary.cpp
    Source/Plugin/LocalAIClient.cpp
    Source/Plugin/UI/Panels.cpp)

target_compile_definitions(MixIntelligence PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_USE_FLAC=1
    JUCE_USE_OGGVORBIS=1
    JUCE_STRICT_REFCOUNTEDPOINTER=1)

if(UNIX AND NOT APPLE)
    # Linux solo se usa para verificación/CI: sin ALSA/JACK/cURL ni extensiones X11 opcionales
    target_compile_definitions(MixIntelligence PUBLIC JUCE_USE_CURL=0 JUCE_ALSA=0 JUCE_JACK=0
        JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XRENDER=0 JUCE_USE_XCURSOR=0)
endif()

if(MSVC)
    target_compile_options(MixIntelligence PRIVATE /utf-8)
endif()

target_link_libraries(MixIntelligence
    PRIVATE
        mi_core
        juce::juce_audio_utils
        juce::juce_audio_formats
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ------------------------------------------------------------------ Test de integración (headless)
option(MI_BUILD_PLUGIN_TESTS "Compilar el test de integración del plugin" OFF)
if(MI_BUILD_PLUGIN_TESTS)
    add_executable(mi_plugin_tests Tests/PluginIntegrationTest.cpp)
    target_link_libraries(mi_plugin_tests PRIVATE MixIntelligence mi_core)
    target_include_directories(mi_plugin_tests PRIVATE $<TARGET_PROPERTY:MixIntelligence,INCLUDE_DIRECTORIES>)
    target_compile_definitions(mi_plugin_tests PRIVATE $<TARGET_PROPERTY:MixIntelligence,COMPILE_DEFINITIONS>)
    target_compile_options(mi_plugin_tests PRIVATE $<TARGET_PROPERTY:MixIntelligence,COMPILE_OPTIONS>)
endif()
if(MI_BUILD_PLUGIN_TESTS)
    add_executable(mi_ui_snapshot Tests/UISnapshot.cpp)
    target_link_libraries(mi_ui_snapshot PRIVATE MixIntelligence mi_core)
    target_include_directories(mi_ui_snapshot PRIVATE $<TARGET_PROPERTY:MixIntelligence,INCLUDE_DIRECTORIES>)
    target_compile_definitions(mi_ui_snapshot PRIVATE $<TARGET_PROPERTY:MixIntelligence,COMPILE_DEFINITIONS>)
    target_compile_options(mi_ui_snapshot PRIVATE $<TARGET_PROPERTY:MixIntelligence,COMPILE_OPTIONS>)
endif()
