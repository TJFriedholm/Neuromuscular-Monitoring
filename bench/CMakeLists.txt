# Bench firmware for bringing up the NME shield V1.0 drivers.
#
#   . ~/esp/esp-idf/export.sh
#   idf.py -C bench build
#   idf.py -C bench -p /dev/cu.usbmodem<...> flash monitor
#
# A serial command line for exercising each driver on its own (type `help`).
# It has no display, no clinical UI and no TOF/correction logic, so it cannot
# show a clinical number.
#
# Two builds:
#   default     NO STIMULATION. I2C scans, ADC and pot register tests, EMG
#               sampling. STIM_PULSE and STIM_OUTPUT_ENABLE are held low by
#               plain GPIO; the pulse generator is not linked in.
#   stimulating opt in, and only into its own build directory, so the default
#               bench/build can never be left in stimulating mode:
#                 idf.py -C bench -B bench/build-stim -DNMT_BENCH_STIM=ON build
#               Resistive dummy loads on CN1 only, never a person.

cmake_minimum_required(VERSION 3.16)

option(NMT_BENCH_STIM "Link the pulse generator and the stimulating commands" OFF)
if(NMT_EMG_TIMING AND NMT_BENCH_STIM)
    message(FATAL_ERROR "Timing comparison is NO-STIM only")
endif()
if(NMT_BENCH_STIM)
    get_filename_component(_bench_stim_dir "${CMAKE_CURRENT_LIST_DIR}/build-stim" ABSOLUTE)
    get_filename_component(_actual_build_dir "${CMAKE_BINARY_DIR}" ABSOLUTE)
    if(NOT _actual_build_dir STREQUAL _bench_stim_dir)
        message(FATAL_ERROR
            "NMT_BENCH_STIM=ON must be built in bench/build-stim (idf.py -B bench/build-stim). "
            "Delete ${CMAKE_BINARY_DIR} and rebuild without -DNMT_BENCH_STIM=ON.")
    endif()
    set(ENV{NMT_CMAKE_BENCH_STIM} "ON")
    set(ENV{NMT_CMAKE_ALLOW_STIMULATION} "ON")
else()
    set(EXCLUDE_COMPONENTS shield_stimulation)
    set(ENV{NMT_CMAKE_BENCH_STIM} "OFF")
    set(ENV{NMT_CMAKE_ALLOW_STIMULATION} "OFF")
endif()

set(EXTRA_COMPONENT_DIRS ${CMAKE_CURRENT_LIST_DIR}/../components)
# Build only main and what it requires, so the UI and LVGL stay out.
set(COMPONENTS main)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(nmt_bench)
if(NMT_BENCH_STIM)
    set(NMT_CURRENT_CALIBRATION "" CACHE FILEPATH "Measured current observations; empty disables mA requests")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/generated")
    # Validate from original observations on EVERY configure. Never trust an
    # unchecked hand-written firmware table, nor reuse another app's table.
    execute_process(COMMAND "${PYTHON}" "${CMAKE_CURRENT_LIST_DIR}/../tools/bench_evidence.py"
        compile-calibration --input "${NMT_CURRENT_CALIBRATION}"
        --output "${CMAKE_BINARY_DIR}/generated/nmt_bench_calibration.hpp"
        RESULT_VARIABLE _cal_result)
    if(NOT _cal_result EQUAL 0)
        message(FATAL_ERROR "Measured current calibration rejected")
    endif()
    if(NMT_CURRENT_CALIBRATION)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${NMT_CURRENT_CALIBRATION}")
    endif()
endif()
if(NOT NMT_BENCH_STIM)
    include(${CMAKE_CURRENT_LIST_DIR}/../cmake/nmt_build_guards.cmake)
    nmt_assert_no_stimulation()
endif()
