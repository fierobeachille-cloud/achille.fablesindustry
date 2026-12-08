# Pitch Shift : transposition (PitchShift de Chrysalis) + moteur Spectral (Signalsmith Stretch, MIT).
fables_add_single(PitchShift CODE Ptch DISPLAY_NAME "Pitch Shift")
target_include_directories(PitchShift PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
if (TARGET PitchShiftTests)
    target_include_directories(PitchShiftTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party")
endif ()
