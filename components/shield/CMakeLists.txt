# Pure shield definitions and amplitude-table math, shared with host tests.
# Hardware acquisition lives in shield_acquisition; pulse/output control lives
# in shield_stimulation. Including board.hpp must not pull either into an app.

if(ESP_PLATFORM)
    idf_component_register(
        SRCS "src/amplitude_table.cpp"
        INCLUDE_DIRS "include"
        REQUIRES nmt_hal
    )
else()
    add_library(nmt_shield STATIC src/amplitude_table.cpp)
    target_include_directories(nmt_shield PUBLIC include)
    target_link_libraries(nmt_shield PUBLIC nmt_hal)
    target_compile_features(nmt_shield PUBLIC cxx_std_17)
endif()
