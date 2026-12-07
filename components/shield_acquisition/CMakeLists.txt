# Hardware acquisition only. No pulse generator or output-enable implementation.
option(NMT_EMG_TIMING "Bounded RAM-only EMG timing diagnostics" OFF)

# The combined device keeps the EMG path in internal RAM (sample ring and
# code). Other apps (bench, verification) keep their measured behaviour.
set(nmt_emg_fragments "")
if("$ENV{NMT_CMAKE_BUILD_MODE}" STREQUAL "DEVICE_STIM")
    set(nmt_emg_fragments "emg_iram.lf")
endif()

idf_component_register(
    SRCS "../shield/src/ads122c04.cpp"
         "../shield/src/ad5241.cpp"
         "../shield/src/shield_emg.cpp"
    REQUIRES shield esp_driver_i2c esp_driver_gptimer esp_timer heap
    LDFRAGMENTS ${nmt_emg_fragments}
)
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC NMT_EMG_TIMING=$<BOOL:${NMT_EMG_TIMING}>)
    if("$ENV{NMT_CMAKE_BUILD_MODE}" STREQUAL "DEVICE_STIM")
        target_compile_definitions(${COMPONENT_LIB} PRIVATE NMT_EMG_INTERNAL_RAM=1)
    endif()
endif()
