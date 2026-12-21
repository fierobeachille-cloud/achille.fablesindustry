cmake_minimum_required(VERSION 3.25)

# Sybil (nom de travail) : dé-esseur par événements, qui écoute la voix avant d'agir.
# JUCE et Catch2 sont pris en lecture seule dans ../Krysalys.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" CURRENT_VERSION LIMIT_COUNT 1)
project(Sybil VERSION ${CURRENT_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(SYBIL_JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Krysalys/JUCE" CACHE PATH "Dossier JUCE")
set(SYBIL_CATCH_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Krysalys/build/_deps/catch2-src" CACHE PATH "Dossier Catch2")
add_subdirectory("${SYBIL_JUCE_DIR}" JUCE)

juce_add_plugin(Sybil
    COMPANY_NAME "Fables Audio"
    PRODUCT_NAME "Sybil"
    BUNDLE_ID "com.fablesaudio.sybil"
    PLUGIN_MANUFACTURER_CODE Fbls
    PLUGIN_CODE Sybl
    FORMATS VST3 Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Dynamics
    COPY_PLUGIN_AFTER_BUILD FALSE)

add_library(SharedCode INTERFACE)
file(GLOB SourceFiles CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/source/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/source/*.h")
target_sources(SharedCode INTERFACE ${SourceFiles})
target_include_directories(SharedCode INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/source")
target_compile_definitions(SharedCode INTERFACE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 NOMINMAX=1)
target_compile_options(SharedCode INTERFACE $<$<CXX_COMPILER_ID:MSVC>:/Zc:__cplusplus /utf-8>)

# Polices de la charte (SIL OFL 1.1, textes dans assets/fonts).
file(GLOB FontFiles CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/*.ttf")
juce_add_binary_data(SybilAssets SOURCES ${FontFiles})
target_link_libraries(SharedCode INTERFACE
    SybilAssets juce::juce_audio_utils juce::juce_recommended_config_flags)
target_link_libraries(Sybil PRIVATE SharedCode)

# Sans Catch2, seul le plugin est compilé.
if(EXISTS "${SYBIL_CATCH_DIR}/CMakeLists.txt")
    add_subdirectory("${SYBIL_CATCH_DIR}" catch2 EXCLUDE_FROM_ALL)
    add_executable(SybilTests tests/Tests.cpp)
    target_compile_definitions(SybilTests PRIVATE
        $<TARGET_PROPERTY:Sybil,COMPILE_DEFINITIONS> JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(SybilTests PRIVATE SharedCode Catch2::Catch2)
endif()
