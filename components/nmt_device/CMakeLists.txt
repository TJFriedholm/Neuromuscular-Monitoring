# The hardware-backed device controller for the DEVICE_STIM build (ADR-0024).
# Pure C++17, no ESP-IDF headers: the firmware supplies the stimulator, EMG
# stream, clock and log through interfaces. Not named "device", which is too
# close to ESP-IDF's own component names.
set(NMT_DEVICE_SRCS src/amplitude.cpp src/device.cpp src/emg_window.cpp src/rolling_trace.cpp src/trace.cpp)

if(ESP_PLATFORM)
    idf_component_register(
        SRCS ${NMT_DEVICE_SRCS}
        INCLUDE_DIRS "include"
        REQUIRES ui calib cmap safety tof nmt_hal shield
    )
else()
    add_library(nmt_device STATIC ${NMT_DEVICE_SRCS})
    target_include_directories(nmt_device PUBLIC include)
    target_link_libraries(nmt_device PUBLIC nmt_ui_model nmt_calib nmt_cmap nmt_safety nmt_tof
                                            nmt_hal nmt_shield)
    target_compile_features(nmt_device PUBLIC cxx_std_17)
endif()
