cmake_minimum_required(VERSION 3.25)

# Organisation reprise du template Pamplejuce (MIT, Sudara Williams, voir THIRD_PARTY_LICENSES.md) :
# JUCE en sous-module, tout le code du plugin dans une cible « SharedCode » compilée à l'identique
# dans le plugin, les tests et les benchmarks. Les fonctions CMake sont écrites ici (pas de cmake-includes).

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" CURRENT_VERSION LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")

# macOS : binaire universel (Apple Silicon et Intel), macOS 11 et suivants. À régler avant project(), donc sans condition
# (CMake ne connaît pas encore le système ici) ; sans effet sous Windows.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Version minimale de macOS")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Architectures macOS")

project(Chrysalis VERSION ${CURRENT_VERSION} LANGUAGES C CXX)

if (APPLE)
    enable_language(OBJC OBJCXX)
endif ()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Runtime C++ intégré dans le plugin : rien d'autre à installer sur le PC qui l'utilise.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(CHRYSALIS_BUILD_TESTS "Construire les tests et benchmarks Catch2" ON)
option(CHRYSALIS_LTO "Optimisation à l'édition de liens (paquets livrés ; OFF pour un build de développement rapide)" ON)
option(CHRYSALIS_RTSAN "Build de test RealtimeSanitizer (Clang 20+, Linux ou macOS)" OFF)

# JUCE : sous-module JUCE/ (git submodule update --init).
add_subdirectory(JUCE)

# Inspecteur d'interface (développement).
add_subdirectory(modules/melatonin_inspector)

# Format CLAP (Suite 7) : clap-juce-extensions et ses sous-modules clap / clap-helpers (MIT).
# Première installation : git submodule update --init --recursive modules/clap-juce-extensions
add_subdirectory(modules/clap-juce-extensions EXCLUDE_FROM_ALL)

# Audio Unit (Logic, GarageBand) : seulement sur macOS.
set(CHRYSALIS_FORMATS VST3 Standalone)
if (APPLE)
    list(APPEND CHRYSALIS_FORMATS AU)
endif ()

juce_add_plugin(Chrysalis
    COMPANY_NAME "Momentum"
    PRODUCT_NAME "Chrysalis"
    BUNDLE_ID "com.momentum.chrysalis"
    PLUGIN_MANUFACTURER_CODE Mmtm
    PLUGIN_CODE Chry
    FORMATS ${CHRYSALIS_FORMATS}
    AU_MAIN_TYPE kAudioUnitType_Effect
    HARDENED_RUNTIME_ENABLED TRUE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Chrysalis uses the audio input to process your sound."
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx
    COPY_PLUGIN_AFTER_BUILD FALSE)

# Tout le code du plugin, partagé avec les tests et les benchmarks.
add_library(SharedCode INTERFACE)

file(GLOB_RECURSE SourceFiles CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/source/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/source/*.h")
target_sources(SharedCode INTERFACE ${SourceFiles})
target_include_directories(SharedCode INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/source")
# Code tiers MIT en en-têtes seuls (Signalsmith Stretch et Linear) : « SYSTEM », pour ne pas y chercher nos avertissements.
target_include_directories(SharedCode SYSTEM INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/source/dsp/third_party")

target_compile_definitions(SharedCode INTERFACE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    # Suite 2 : le plugin ne lit aucun fichier audio ni image WebP. Ces décodeurs tiers (BSD) restent hors du
    # binaire : moins de code livré, moins de licences à citer. WAV et PNG (code JUCE / libpng) restent disponibles.
    JUCE_USE_FLAC=0
    JUCE_USE_OGGVORBIS=0
    JUCE_USE_OPUS=0
    JUCE_USE_MP3AUDIOFORMAT=0
    JUCE_USE_WEBP=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    CHRYSALIS_VERSION="${CURRENT_VERSION}")

if (MSVC)
    target_compile_options(SharedCode INTERFACE /Zc:__cplusplus)
endif ()

# Polices embarquées dans le binaire (SIL OFL 1.1, voir THIRD_PARTY_LICENSES.md) : jamais de police système.
file(GLOB FontFiles CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/*.ttf")
set(LogoFiles "${CMAKE_CURRENT_SOURCE_DIR}/assets/logo/crysalys-logo-ui.png" "${CMAKE_CURRENT_SOURCE_DIR}/assets/logo/crysalys-logo-glow.png")
juce_add_binary_data(ChrysalisAssets SOURCES ${FontFiles} ${LogoFiles})
set_target_properties(ChrysalisAssets PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

target_link_libraries(SharedCode INTERFACE
    ChrysalisAssets
    melatonin_inspector
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    $<$<BOOL:${CHRYSALIS_LTO}>:juce::juce_recommended_lto_flags>
    juce::juce_recommended_warning_flags)

target_link_libraries(Chrysalis PRIVATE SharedCode)

# Cible Chrysalis_CLAP, à côté du VST3 et du standalone (même code, mêmes paramètres).
clap_juce_extensions_plugin(TARGET Chrysalis
    CLAP_ID "com.momentum.chrysalis"
    CLAP_FEATURES audio-effect stereo distortion chorus)

# RealtimeSanitizer : toute allocation ou tout lock dans processBlock fait planter le test.
# Uniquement avec Clang 20+ (Linux, macOS) ; sans effet avec MSVC.
if (CHRYSALIS_RTSAN)
    if (CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        target_compile_options(SharedCode INTERFACE -fsanitize=realtime)
        target_link_options(SharedCode INTERFACE -fsanitize=realtime)
        target_compile_definitions(SharedCode INTERFACE CHRYSALIS_RTSAN=1)
    else ()
        message(WARNING "CHRYSALIS_RTSAN demande Clang 20+ (Linux ou macOS) : option ignorée.")
    endif ()
endif ()

if (CHRYSALIS_BUILD_TESTS)
    include(FetchContent)

    # Catch2 (BSL-1.0) : sert seulement aux tests, jamais livré dans le plugin.
    FetchContent_Declare(Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.8.1
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(Catch2)
    include("${catch2_SOURCE_DIR}/extras/Catch.cmake")

    enable_testing()

    # Ajoute un exécutable Catch2 qui compile tout le code du plugin.
    function(chrysalis_add_catch2_target target directory)
        file(GLOB_RECURSE files CONFIGURE_DEPENDS "${directory}/*.cpp" "${directory}/*.h")
        add_executable(${target} ${files})
        target_include_directories(${target} PRIVATE "${directory}")
        target_compile_definitions(${target} PRIVATE
            $<TARGET_PROPERTY:Chrysalis,COMPILE_DEFINITIONS>
            JUCE_MODAL_LOOPS_PERMITTED=1)
        target_link_libraries(${target} PRIVATE SharedCode Catch2::Catch2)
    endfunction()

    chrysalis_add_catch2_target(Tests "${CMAKE_CURRENT_SOURCE_DIR}/tests")
    catch_discover_tests(Tests DISCOVERY_MODE PRE_TEST)

    chrysalis_add_catch2_target(Benchmarks "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks")
endif ()
