# PARALLEL v1.0 (The Mix x Fables) : rack vocal parallèle de PARALLEL 0.5.0 (moteur copié de ../../../../PARALLEL, jamais
# modifié là-bas), interface « 09 Colonnes » de la charte The Mix, Delay = Ekoz et Reverb = Reflekt.
juce_add_plugin(Parallel
    COMPANY_NAME "Fables Audio"
    PRODUCT_NAME "Parallel"
    BUNDLE_ID "com.fablesaudio.Parallel"
    PLUGIN_MANUFACTURER_CODE Fbls
    PLUGIN_CODE Prll
    FORMATS VST3 Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Delay Reverb
    COPY_PLUGIN_AFTER_BUILD FALSE)

set(PluginsDir "${CMAKE_CURRENT_SOURCE_DIR}/..")
file(GLOB_RECURSE ParallelFiles CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/*.h")
list(FILTER ParallelFiles EXCLUDE REGEX "/tests/")
set(EraFiles
    "${PluginsDir}/Ekoz/EkozProcessor.cpp" "${PluginsDir}/Ekoz/EkozEditor.cpp"
    "${PluginsDir}/Reflekt/ReflektProcessor.cpp" "${PluginsDir}/Reflekt/ReflektEditor.cpp")
set(CalyxDsp "${PROJECT_SOURCE_DIR}/../../Calyx/source/dsp")

function(parallel_setup target)
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${PluginsDir}" "${CalyxDsp}")
    target_link_libraries(${target} PRIVATE SinglesShared)
    target_compile_definitions(${target} PRIVATE PARALLEL_VERSION="${SINGLES_VERSION}")
endfunction()

target_sources(Parallel PRIVATE ${ParallelFiles} ${EraFiles})
parallel_setup(Parallel)

if (SINGLES_BUILD_TESTS)
    file(GLOB testFiles CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.cpp")
    add_executable(ParallelTests ${testFiles} ${ParallelFiles} ${EraFiles} "${PROJECT_SOURCE_DIR}/shared/tests/Catch2Main.cpp")
    parallel_setup(ParallelTests)
    target_include_directories(ParallelTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests" "${PROJECT_SOURCE_DIR}/shared/tests")
    target_compile_definitions(ParallelTests PRIVATE $<TARGET_PROPERTY:Parallel,COMPILE_DEFINITIONS>
        JUCE_MODAL_LOOPS_PERMITTED=1 JucePlugin_Build_Standalone=0)
    target_link_libraries(ParallelTests PRIVATE Catch2::Catch2)
endif ()
