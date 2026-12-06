# ESP-IDF project for the ESP32-P4 board (Waveshare ESP32-P4-WIFI6-Touch-LCD-5).
#
#   . ~/esp/esp-idf/export.sh
#   idf.py -C firmware build
#   idf.py -C firmware -p /dev/cu.usbmodem<...> flash monitor
#
# Modes (NMT_FIRMWARE_MODE):
#   SIMULATION               default; the UI driven by sim_device, no shield
#   REAL_DIAGNOSTICS_NO_STIM display/touch/bus diagnostics, no stimulation
#   DEVICE_STIM              the combined device: UI, real stimulation and real
#                            EMG (ADR-0024). Only in firmware/build-device:
#     idf.py -C firmware -B firmware/build-device -DNMT_FIRMWARE_MODE=DEVICE_STIM build
#                            Resistive dummy loads and a signal generator only,
#                            never a person.
#
cmake_minimum_required(VERSION 3.16)

set(NMT_FIRMWARE_MODE "SIMULATION" CACHE STRING "SIMULATION, REAL_DIAGNOSTICS_NO_STIM or DEVICE_STIM")
set_property(CACHE NMT_FIRMWARE_MODE PROPERTY STRINGS SIMULATION REAL_DIAGNOSTICS_NO_STIM DEVICE_STIM)
if(NMT_BENCH_STIM)
    message(FATAL_ERROR "Display firmware has no stimulating mode")
endif()
if(DEFINED NMT_CONFIGURED_FIRMWARE_MODE AND
   NOT NMT_CONFIGURED_FIRMWARE_MODE STREQUAL NMT_FIRMWARE_MODE)
    message(FATAL_ERROR "Use separate fresh build directories for each firmware mode")
endif()
set(NMT_CONFIGURED_FIRMWARE_MODE "${NMT_FIRMWARE_MODE}" CACHE INTERNAL "Build directory mode")
# Restrict every mode to main's dependency closure. In the two original modes
# pure shield definitions may be shared, but acquisition and stimulation
# implementations stay out. Only DEVICE_STIM links them (ADR-0024).
set(COMPONENTS main)
if(NMT_FIRMWARE_MODE STREQUAL "DEVICE_STIM")
    # The same gate as bench/build-stim: stimulation only in its own build
    # directory, so firmware/build can never be left stimulating.
    get_filename_component(_device_dir "${CMAKE_CURRENT_LIST_DIR}/build-device" ABSOLUTE)
    get_filename_component(_actual_build_dir "${CMAKE_BINARY_DIR}" ABSOLUTE)
    if(NOT _actual_build_dir STREQUAL _device_dir)
        message(FATAL_ERROR
            "NMT_FIRMWARE_MODE=DEVICE_STIM must be built in firmware/build-device "
            "(idf.py -C firmware -B firmware/build-device -DNMT_FIRMWARE_MODE=DEVICE_STIM build). "
            "Delete ${CMAKE_BINARY_DIR} and rebuild without DEVICE_STIM.")
    endif()
    set(ENV{NMT_CMAKE_ALLOW_STIMULATION} "ON")
    # Its own sdkconfig, so the other modes' firmware/sdkconfig is untouched,
    # plus the task-watchdog settings this build needs (Test 28).
    set(SDKCONFIG "${CMAKE_BINARY_DIR}/sdkconfig")
    set(SDKCONFIG_DEFAULTS
        "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults;${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults.device")
else()
    set(EXCLUDE_COMPONENTS shield_acquisition shield_stimulation)
    set(ENV{NMT_CMAKE_ALLOW_STIMULATION} "OFF")
endif()
if(NMT_FIRMWARE_MODE STREQUAL "DEVICE_STIM")
    # Real stimulator, real EMG, the real UI and core logic (nmt_device).
elseif(NMT_FIRMWARE_MODE STREQUAL "SIMULATION")
    # The real UI and core logic driven by the simulated patient (sim_device).
elseif(NMT_FIRMWARE_MODE STREQUAL "REAL_DIAGNOSTICS_NO_STIM")
    # Only main and its dependency closure. No simulated controller, clinical
    # algorithm, or stimulation implementation in diagnostics.
    set(COMPONENTS main)
else()
    message(FATAL_ERROR "Unsupported NMT_FIRMWARE_MODE: ${NMT_FIRMWARE_MODE}")
endif()
message(STATUS "NMT firmware mode: ${NMT_FIRMWARE_MODE}")

set(NMT_DIAGNOSTIC_BUS "BARE_BOARD" CACHE STRING "BARE_BOARD or PCB_JUMPERS")
set_property(CACHE NMT_DIAGNOSTIC_BUS PROPERTY STRINGS BARE_BOARD PCB_JUMPERS)
if(NOT NMT_DIAGNOSTIC_BUS STREQUAL "BARE_BOARD" AND
   NOT NMT_DIAGNOSTIC_BUS STREQUAL "PCB_JUMPERS")
    message(FATAL_ERROR "Unsupported NMT_DIAGNOSTIC_BUS: ${NMT_DIAGNOSTIC_BUS}")
endif()
message(STATUS "NMT diagnostic bus: ${NMT_DIAGNOSTIC_BUS}")

option(NMT_ADC_REGISTER_CHECK "Read ADS122C04 configuration registers on the PCB bus" OFF)
if(NMT_ADC_REGISTER_CHECK)
    if(NOT NMT_FIRMWARE_MODE STREQUAL "REAL_DIAGNOSTICS_NO_STIM" OR
       NOT NMT_DIAGNOSTIC_BUS STREQUAL "PCB_JUMPERS")
        message(FATAL_ERROR "ADC register check requires REAL_DIAGNOSTICS_NO_STIM and PCB_JUMPERS.")
    endif()
endif()
message(STATUS "NMT ADC register check: ${NMT_ADC_REGISTER_CHECK}")
option(NMT_ADC_WRITE_RESTORE "Test and restore ADC R0 PGA-bypass bit" OFF)
if(NMT_ADC_WRITE_RESTORE AND NOT NMT_ADC_REGISTER_CHECK)
    message(FATAL_ERROR "ADC write/restore requires NMT_ADC_REGISTER_CHECK=ON.")
endif()
message(STATUS "NMT ADC write/restore: ${NMT_ADC_WRITE_RESTORE}")
option(NMT_DIGIPOT_ZERO_CHECK "Program/read AD5241 zero, then request software shutdown" OFF)
if(NMT_DIGIPOT_ZERO_CHECK AND (NOT NMT_ADC_REGISTER_CHECK OR NMT_ADC_WRITE_RESTORE))
    message(FATAL_ERROR "Digipot zero check requires ADC_REGISTER_CHECK=ON and ADC_WRITE_RESTORE=OFF.")
endif()
message(STATUS "NMT digipot zero check: ${NMT_DIGIPOT_ZERO_CHECK}")

# ESP-IDF evaluates component requirements in a separate cmake -P process.
# Project/cache variables are not automatically forwarded to that process.
# Export the validated mode so both passes select the same sources/dependencies.
set(ENV{NMT_CMAKE_BUILD_MODE} "${NMT_FIRMWARE_MODE}")
set(ENV{NMT_CMAKE_DIAGNOSTIC_BUS} "${NMT_DIAGNOSTIC_BUS}")
if(NMT_ADC_REGISTER_CHECK)
    set(ENV{NMT_CMAKE_ADC_REGISTER_CHECK} "ON")
else()
    set(ENV{NMT_CMAKE_ADC_REGISTER_CHECK} "OFF")
endif()

set(EXTRA_COMPONENT_DIRS ${CMAKE_CURRENT_LIST_DIR}/../components)
if(NMT_ADC_WRITE_RESTORE)
    set(ENV{NMT_CMAKE_ADC_WRITE_RESTORE} "ON")
else()
    set(ENV{NMT_CMAKE_ADC_WRITE_RESTORE} "OFF")
endif()

if(NMT_DIGIPOT_ZERO_CHECK)
    set(ENV{NMT_CMAKE_DIGIPOT_ZERO_CHECK} "ON")
else()
    set(ENV{NMT_CMAKE_DIGIPOT_ZERO_CHECK} "OFF")
endif()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(nmt_firmware)
include(${CMAKE_CURRENT_LIST_DIR}/../cmake/nmt_build_guards.cmake)
if(NMT_FIRMWARE_MODE STREQUAL "DEVICE_STIM")
    foreach(nmt_required shield_stimulation shield_acquisition nmt_device cmap ui)
        if(NOT TARGET idf::${nmt_required})
            message(FATAL_ERROR "DEVICE_STIM is missing ${nmt_required}; fix dependency selection.")
        endif()
    endforeach()
    # The simulated patient and the mock stimulator must never stand in for
    # the hardware in this build.
    foreach(nmt_unwanted sim_device hal_mock nmt_bench_diag)
        if(TARGET idf::${nmt_unwanted})
            message(FATAL_ERROR "DEVICE_STIM unexpectedly includes ${nmt_unwanted}.")
        endif()
    endforeach()
else()
    nmt_assert_no_stimulation()
    if(TARGET idf::shield_acquisition)
        message(FATAL_ERROR "Display modes must not include hardware acquisition yet")
    endif()
endif()

if(NMT_FIRMWARE_MODE STREQUAL "REAL_DIAGNOSTICS_NO_STIM")
    foreach(nmt_unwanted calib hal_mock sim_device ui)
        if(TARGET idf::${nmt_unwanted})
            message(FATAL_ERROR "Diagnostics unexpectedly includes ${nmt_unwanted}; fix dependency selection.")
        endif()
    endforeach()
    if(NOT TARGET idf::nmt_bench_diag)
        message(FATAL_ERROR "Diagnostics scan component is missing from the build.")
    endif()
endif()
