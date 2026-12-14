# Throwz : throws de voix (réverbe, écho, reverse) avec les moteurs d'Ekoz et de Reflekt.
fables_add_single(Throwz CODE Thrz DISPLAY_NAME "Throwz")

set(PluginsDir "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(ThrowzEngines
    "${PluginsDir}/Ekoz/EkozProcessor.cpp" "${PluginsDir}/Ekoz/EkozEditor.cpp"
    "${PluginsDir}/Reflekt/ReflektProcessor.cpp" "${PluginsDir}/Reflekt/ReflektEditor.cpp")
foreach (target Throwz ThrowzTests)
    if (TARGET ${target})
        target_sources(${target} PRIVATE ${ThrowzEngines})
        target_include_directories(${target} PRIVATE "${PluginsDir}")
    endif ()
endforeach ()
