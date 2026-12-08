cmake_minimum_required(VERSION 3.25)

# Plugins seuls The Mix x Fables : un plugin par effet de Chrysalis.
# Organisation : JUCE pris (en lecture seule) dans ../../Krysalys/JUCE, code commun dans shared/, un dossier par
# plugin dans plugins/ (ajouté automatiquement : il suffit d'y mettre un CMakeLists.txt).

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" SINGLES_VERSION LIMIT_COUNT 1)
project(FablesSingles VERSION ${SINGLES_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(SINGLES_BUILD_TESTS "Construire les tests Catch2" ON)

set(SINGLES_JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../Krysalys/JUCE" CACHE PATH "Dossier JUCE 9 (lecture seule)")
add_subdirectory("${SINGLES_JUCE_DIR}" "${CMAKE_BINARY_DIR}/JUCE")

# Polices de la charte The Mix (SIL OFL 1.1) et logo, embarqués dans chaque plugin.
file(GLOB SinglesFontFiles CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shared/assets/fonts/*.ttf")
juce_add_binary_data(SinglesAssets SOURCES ${SinglesFontFiles} "${CMAKE_CURRENT_SOURCE_DIR}/shared/assets/themix-logo-blanc.png")
set_target_properties(SinglesAssets PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

# Code commun : DSP de Chrysalis (copie privée) + socle des plugins seuls. Compilé dans chaque plugin.
add_library(SinglesShared INTERFACE)
file(GLOB_RECURSE SinglesSharedFiles CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/shared/chrysalis/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/shared/chrysalis/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/shared/single/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/shared/single/*.h")
target_sources(SinglesShared INTERFACE ${SinglesSharedFiles})
target_include_directories(SinglesShared INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}/shared"
    "${CMAKE_CURRENT_SOURCE_DIR}/shared/chrysalis")
target_compile_definitions(SinglesShared INTERFACE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_FLAC=0
    JUCE_USE_OGGVORBIS=0
    JUCE_USE_OPUS=0
    JUCE_USE_MP3AUDIOFORMAT=0
    JUCE_USE_WEBP=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    SINGLES_VERSION="${SINGLES_VERSION}")
if (MSVC)
    target_compile_options(SinglesShared INTERFACE /Zc:__cplusplus /utf-8 /bigobj)
endif ()
target_link_libraries(SinglesShared INTERFACE
    SinglesAssets
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags)

# fables_add_single(<Nom> CODE <4 lettres> [SOURCES ...]) : un plugin VST3 + Standalone.
# Les fichiers .cpp/.h du dossier du plugin sont ajoutés automatiquement.
function(fables_add_single name)
    cmake_parse_arguments(ARG "" "CODE;DISPLAY_NAME" "" ${ARGN})
    if (NOT ARG_DISPLAY_NAME)
        set(ARG_DISPLAY_NAME "${name}")
    endif ()
    juce_add_plugin(${name}
        COMPANY_NAME "Fables Audio"
        PRODUCT_NAME "${ARG_DISPLAY_NAME}"
        BUNDLE_ID "com.fablesaudio.${name}"
        PLUGIN_MANUFACTURER_CODE Fbls
        PLUGIN_CODE ${ARG_CODE}
        FORMATS VST3 Standalone
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        VST3_CATEGORIES Fx
        COPY_PLUGIN_AFTER_BUILD FALSE)
    file(GLOB_RECURSE files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/*.h")
    list(FILTER files EXCLUDE REGEX "/tests/")
    target_sources(${name} PRIVATE ${files})
    target_include_directories(${name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(${name} PRIVATE SinglesShared)

    # Tests du plugin (dossier tests/ du plugin), avec le code du plugin sauf le point d'entrée.
    if (SINGLES_BUILD_TESTS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests")
        file(GLOB_RECURSE testFiles CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")
        set(codeFiles ${files})
        list(FILTER codeFiles EXCLUDE REGEX "PluginEntry\\.cpp$")
        add_executable(${name}Tests ${testFiles} ${codeFiles} "${PROJECT_SOURCE_DIR}/shared/tests/Catch2Main.cpp")
        target_include_directories(${name}Tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/shared/tests")
        target_compile_definitions(${name}Tests PRIVATE
            $<TARGET_PROPERTY:${name},COMPILE_DEFINITIONS>
            JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Build_Standalone=0)
        target_link_libraries(${name}Tests PRIVATE SinglesShared Catch2::Catch2)
    endif ()
endfunction()

if (SINGLES_BUILD_TESTS)
    include(FetchContent)
    # Catch2 (BSL-1.0), tests seulement, jamais livré. Reprend la copie déjà téléchargée par Chrysalis si elle existe.
    set(_catchLocal "${CMAKE_CURRENT_SOURCE_DIR}/../../Krysalys/build/_deps/catch2-src")
    if (EXISTS "${_catchLocal}/CMakeLists.txt" AND NOT FETCHCONTENT_SOURCE_DIR_CATCH2)
        set(FETCHCONTENT_SOURCE_DIR_CATCH2 "${_catchLocal}" CACHE PATH "" FORCE)
    endif ()
    FetchContent_Declare(Catch2 GIT_REPOSITORY https://github.com/catchorg/Catch2.git GIT_TAG v3.8.1 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(Catch2)
endif ()

option(SINGLES_BUILD_EXAMPLE "Construire l'exemple du socle" ON)
if (SINGLES_BUILD_EXAMPLE)
    add_subdirectory(examples/SingleExample)
endif ()

file(GLOB pluginLists CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/plugins/*/CMakeLists.txt")
foreach (list ${pluginLists})
    get_filename_component(dir "${list}" DIRECTORY)
    add_subdirectory("${dir}")
endforeach ()
