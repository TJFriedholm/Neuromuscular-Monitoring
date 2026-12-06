# Evoked-response amplitude from EMG samples around one pulse (ADR-0024).
# Pure; builds for the board and the host.
if(ESP_PLATFORM)
    idf_component_register(
        SRCS "src/cmap.cpp"
        INCLUDE_DIRS "include"
    )
else()
    add_library(nmt_cmap STATIC src/cmap.cpp)
    target_include_directories(nmt_cmap PUBLIC include)
    target_compile_features(nmt_cmap PUBLIC cxx_std_17)
endif()
