# Hardware acquisition only. No pulse generator or output-enable implementation.
option(NMT_EMG_TIMING "Bounded RAM-only EMG timing diagnostics" OFF)
idf_component_register(
    SRCS "../shield/src/ads122c04.cpp"
         "../shield/src/ad5241.cpp"
         "../shield/src/shield_emg.cpp"
    REQUIRES shield esp_driver_i2c esp_driver_gptimer esp_timer
)
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC NMT_EMG_TIMING=$<BOOL:${NMT_EMG_TIMING}>)
endif()
