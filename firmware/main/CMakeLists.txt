# The parent exports the validated mode for ESP-IDF's early-expansion child
# process. Read the same value during dependency discovery and compilation.
set(nmt_main_mode "$ENV{NMT_CMAKE_BUILD_MODE}")
if(nmt_main_mode STREQUAL "REAL_DIAGNOSTICS_NO_STIM")
    idf_component_register(
        SRCS "bench_diagnostics.cpp" "../../components/ui/fonts/plex_sans_32.c"
        REQUIRES nmt_bench_diag nmt_board esp_driver_i2c esp_system freertos
                 lvgl__lvgl espressif__esp_lvgl_adapter
                 waveshare__esp32_p4_wifi6_touch_lcd_5
    )
    # Dependency discovery is a cmake -P pass without real CMake targets.
    if(NOT CMAKE_BUILD_EARLY_EXPANSION)
        if("$ENV{NMT_CMAKE_DIAGNOSTIC_BUS}" STREQUAL "PCB_JUMPERS")
            target_compile_definitions(${COMPONENT_LIB} PRIVATE NMT_PCB_JUMPER_SCAN=1)
        elseif("$ENV{NMT_CMAKE_DIAGNOSTIC_BUS}" STREQUAL "BARE_BOARD")
            target_compile_definitions(${COMPONENT_LIB} PRIVATE NMT_PCB_JUMPER_SCAN=0)
        else()
            message(FATAL_ERROR "NMT_CMAKE_DIAGNOSTIC_BUS is missing or invalid.")
        endif()
        if("$ENV{NMT_CMAKE_ADC_REGISTER_CHECK}" STREQUAL "ON")
            target_compile_definitions(${COMPONENT_LIB} PRIVATE NMT_ADC_REGISTER_CHECK=1)
        else()
            target_compile_definitions(${COMPONENT_LIB} PRIVATE NMT_ADC_REGISTER_CHECK=0)
        endif()
        if("$ENV{NMT_CMAKE_ADC_WRITE_RESTORE}" STREQUAL "ON")
            target_compile_definitions(${COMPONENT_LIB} PRIVATE NMT_ADC_WRITE_RESTORE=1)
        else()
            target_compile_definitions(${COMPONENT_LIB} PRIVATE NMT_ADC_WRITE_RESTORE=0)
        endif()
        if("$ENV{NMT_CMAKE_DIGIPOT_ZERO_CHECK}" STREQUAL "ON")
            target_compile_definitions(${COMPONENT_LIB} PRIVATE NMT_DIGIPOT_ZERO_CHECK=1)
        else()
            target_compile_definitions(${COMPONENT_LIB} PRIVATE NMT_DIGIPOT_ZERO_CHECK=0)
        endif()
    endif()
elseif(nmt_main_mode STREQUAL "DEVICE_STIM")
    # The combined device (ADR-0024). Dummy loads only.
    idf_component_register(
        SRCS "device_main.cpp"
        REQUIRES ui nmt_device cmap shield shield_acquisition shield_stimulation nmt_board
                 esp_driver_uart esp_driver_i2c esp_driver_gpio esp_timer esp_system
                 esp_app_format freertos
    )
elseif(nmt_main_mode STREQUAL "SIMULATION")
    idf_component_register(
        SRCS "main.cpp"
        REQUIRES ui sim_device nmt_board esp_driver_uart esp_timer
    )
else()
    message(FATAL_ERROR "NMT_CMAKE_BUILD_MODE is missing or invalid; configure from firmware/CMakeLists.txt.")
endif()
