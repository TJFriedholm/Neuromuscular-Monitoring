set(nmt_bench_requires shield_acquisition nmt_board nmt_hal nmt_bench_diag console
    esp_driver_i2c esp_driver_gpio esp_timer esp_system esp_app_format)
# ESP-IDF reads this file once in a separate early-expansion process.
if("$ENV{NMT_CMAKE_BENCH_STIM}" STREQUAL "ON")
    list(APPEND nmt_bench_requires shield_stimulation)
elseif(NOT "$ENV{NMT_CMAKE_BENCH_STIM}" STREQUAL "OFF")
    message(FATAL_ERROR "Configure the bench from bench/CMakeLists.txt")
endif()
idf_component_register(
    SRCS "bench_main.cpp"
    REQUIRES ${nmt_bench_requires}
)

# 1 only in the opt-in stimulating build (see ../CMakeLists.txt).
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    if("$ENV{NMT_CMAKE_BENCH_STIM}" STREQUAL "ON")
        target_compile_definitions(${COMPONENT_LIB} PRIVATE NMT_BENCH_STIM=1)
        target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_BINARY_DIR}/generated")
    else()
        target_compile_definitions(${COMPONENT_LIB} PRIVATE NMT_BENCH_STIM=0)
    endif()
endif()
