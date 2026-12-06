cmake_minimum_required(VERSION 3.16)
project(nmt_host_tests CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

enable_testing()

# Unity 2.6.0, vendored. Pinned and committed as a SOUP record.
add_library(unity STATIC vendor/unity/unity.c)
target_include_directories(unity PUBLIC vendor/unity)

# Core components. None of these include ESP-IDF headers, which is what lets
# them build and run here.
set(NMT_COMPONENTS ${CMAKE_CURRENT_SOURCE_DIR}/../components)
add_subdirectory(${NMT_COMPONENTS}/tof        ${CMAKE_BINARY_DIR}/tof)
add_subdirectory(${NMT_COMPONENTS}/calib      ${CMAKE_BINARY_DIR}/calib)
add_subdirectory(${NMT_COMPONENTS}/safety     ${CMAKE_BINARY_DIR}/safety)
add_subdirectory(${NMT_COMPONENTS}/nmt_hal    ${CMAKE_BINARY_DIR}/nmt_hal)
add_subdirectory(${NMT_COMPONENTS}/hal_mock   ${CMAKE_BINARY_DIR}/hal_mock)
# Only the pure parts of the shield drivers build here.
add_subdirectory(${NMT_COMPONENTS}/shield     ${CMAKE_BINARY_DIR}/shield)
add_subdirectory(${NMT_COMPONENTS}/nmt_bench_diag ${CMAKE_BINARY_DIR}/nmt_bench_diag)
# Only the UI model builds here; the LVGL view needs the simulator.
add_subdirectory(${NMT_COMPONENTS}/ui         ${CMAKE_BINARY_DIR}/ui)
# Combined device build (ADR-0024): response measurement and the
# hardware-backed controller's pure core.
add_subdirectory(${NMT_COMPONENTS}/cmap       ${CMAKE_BINARY_DIR}/cmap)
add_subdirectory(${NMT_COMPONENTS}/nmt_device ${CMAKE_BINARY_DIR}/nmt_device)

function(nmt_add_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE unity ${ARGN})
    target_compile_options(${name} PRIVATE -Wall -Wextra)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

nmt_add_test(test_tof_compute       nmt_tof)
nmt_add_test(test_calib             nmt_calib nmt_hal_mock)
nmt_add_test(test_fault             nmt_safety)
nmt_add_test(test_tof_state_machine nmt_safety)
nmt_add_test(test_hal_mock          nmt_hal_mock nmt_tof)
nmt_add_test(test_ui_model          nmt_ui_model)
nmt_add_test(test_ui_settings       nmt_ui_model)
nmt_add_test(test_shield            nmt_shield)
nmt_add_test(test_stim_bench        nmt_shield nmt_bench_diag)
nmt_add_test(test_bench_diag        nmt_bench_diag)
nmt_add_test(test_adc_registers     nmt_bench_diag)
nmt_add_test(test_adc_write_restore nmt_bench_diag)
nmt_add_test(test_digipot_zero      nmt_bench_diag)
nmt_add_test(test_cmap              nmt_cmap)
nmt_add_test(test_device            nmt_device nmt_hal_mock)
nmt_add_test(test_emg_window        nmt_device)
nmt_add_test(test_rolling_trace     nmt_device)

# Exercise the actual GPIO/VO4 startup implementation with fault-injecting SDK
# substitutes. No ESP-IDF libraries or physical device are used on the host.
nmt_add_test(test_board_controls   nmt_shield)
target_sources(test_board_controls PRIVATE ${NMT_COMPONENTS}/nmt_board/src/controls.cpp)
target_include_directories(test_board_controls PRIVATE
    stubs ${NMT_COMPONENTS}/nmt_board/include)

# Compile the production acquisition implementation against deterministic
# scheduler/ADC substitutes, including worker and cleanup failure paths.
nmt_add_test(test_shield_emg nmt_shield nmt_hal)
target_sources(test_shield_emg PRIVATE ${NMT_COMPONENTS}/shield/src/shield_emg.cpp)
target_include_directories(test_shield_emg PRIVATE emg_stubs stubs)

# Run the same safety/ownership tests with optional instrumentation enabled.
add_executable(test_shield_emg_timing test_shield_emg.cpp ${NMT_COMPONENTS}/shield/src/shield_emg.cpp)
target_link_libraries(test_shield_emg_timing PRIVATE unity nmt_shield nmt_hal)
target_compile_options(test_shield_emg_timing PRIVATE -Wall -Wextra)
add_test(NAME test_shield_emg_timing COMMAND test_shield_emg_timing)
target_compile_definitions(test_shield_emg_timing PRIVATE NMT_EMG_TIMING=1)
target_include_directories(test_shield_emg_timing PRIVATE emg_stubs stubs)

add_subdirectory(${NMT_COMPONENTS}/verification ${CMAKE_BINARY_DIR}/verification)
nmt_add_test(test_verification nmt_verification)
nmt_add_test(test_verification_presentation nmt_verification)
nmt_add_test(test_pc_link nmt_verification)
nmt_add_test(test_preview nmt_verification)

# ---- Verification Plan Rev 3, Block A (Tests 19, 21, 22) -------------------
# Labelled so they can be run, and reported, on their own:
#   ctest --test-dir tests/build -L verification
# tests/run_verification_block_a.sh does that and saves the evidence.
nmt_add_test(test_v19_current_range     nmt_hal_mock nmt_shield)
nmt_add_test(test_v21_tof_reference     nmt_tof)
nmt_add_test(test_v22_state_transitions nmt_safety)
target_compile_definitions(test_v21_tof_reference PRIVATE
    NMT_TOF_REFERENCE_CSV="${CMAKE_CURRENT_SOURCE_DIR}/reference/tof_reference_vectors.csv")
set_tests_properties(test_v19_current_range PROPERTIES LABELS "verification;test19")
set_tests_properties(test_v21_tof_reference PROPERTIES LABELS "verification;test21")
set_tests_properties(test_v22_state_transitions PROPERTIES LABELS "verification;test22")
