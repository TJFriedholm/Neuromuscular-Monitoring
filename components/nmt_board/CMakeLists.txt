idf_component_register(
    SRCS "src/controls.cpp"
    INCLUDE_DIRS "include"
    REQUIRES shield esp_driver_gpio esp_hw_support
)
