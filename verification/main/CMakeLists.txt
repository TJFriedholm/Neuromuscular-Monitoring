set(prototype_mode "$ENV{NMT_CMAKE_PROTOTYPE_MODE}")
if(prototype_mode STREQUAL "DEMO")
    set(PROTOTYPE_BACKEND sim_device)
    set(PROTOTYPE_DEMO 1)
elseif(prototype_mode STREQUAL "REAL_NO_STIM")
    set(PROTOTYPE_BACKEND shield_acquisition)
    set(PROTOTYPE_DEMO 0)
else()
    message(FATAL_ERROR "Validated NMT_CMAKE_PROTOTYPE_MODE is missing")
endif()
idf_component_register(
    SRCS "main.cpp" "verification_view.cpp"
    REQUIRES verification ui_presentation ${PROTOTYPE_BACKEND} nmt_board esp_timer esp_app_format
             esp_driver_i2c esp_driver_uart vfs lvgl__lvgl espressif__esp_lvgl_adapter
             waveshare__esp32_p4_wifi6_touch_lcd_5
)
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE NMT_PROTOTYPE_DEMO=${PROTOTYPE_DEMO}
        NMT_PREVIEW_CHART=$<BOOL:${NMT_PREVIEW_CHART}>)
endif()
