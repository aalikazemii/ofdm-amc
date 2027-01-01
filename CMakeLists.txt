cmake_minimum_required(VERSION 3.25)
project(ofdm_amc VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(OFDM_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)
option(OFDM_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(OFDM_BUILD_TESTS "Build the unit tests" ON)

if(OFDM_ENABLE_SANITIZERS)
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
endif()

include(cmake/Dependencies.cmake)

find_package(Git QUIET)
set(OFDM_PROGRAM_VERSION "unknown")
if(GIT_FOUND)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" describe --always --dirty --tags
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        RESULT_VARIABLE _git_describe_result
        OUTPUT_VARIABLE _git_describe_output
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if(_git_describe_result EQUAL 0 AND NOT _git_describe_output STREQUAL "")
        set(OFDM_PROGRAM_VERSION "${_git_describe_output}")
    endif()
endif()
set(OFDM_COMPILER "${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")

# Warnings are applied to project targets only, never to third-party code.
add_library(ofdm_warnings INTERFACE)
target_compile_options(ofdm_warnings INTERFACE
    -Wall
    -Wextra
    -Wpedantic
    -Wconversion
    -Wsign-conversion
    -Wshadow
    -Wnon-virtual-dtor
)
if(OFDM_WARNINGS_AS_ERRORS)
    target_compile_options(ofdm_warnings INTERFACE -Werror)
endif()

# ---------------------------------------------------------------------------
# ofdm_core
# ---------------------------------------------------------------------------
add_library(ofdm_core STATIC
    src/core/config.cpp
    src/core/workspace.cpp
    src/dsp/pocketfft_engine.cpp
    src/phy/frame_layout.cpp
    src/phy/crc16.cpp
    src/phy/bit_source.cpp
    src/phy/qam_modulator.cpp
    src/phy/ofdm_modulator.cpp
    src/phy/ofdm_demodulator.cpp
    src/channel/pdp.cpp
    src/channel/awgn_channel.cpp
    src/channel/tdl_channel.cpp
    src/sim/link_simulator.cpp
    src/sim/monte_carlo_runner.cpp
    src/sim/result_writer.cpp
    src/sim/stage_factory.cpp
    src/rx/perfect_csi_estimator.cpp
    src/rx/ls_pilot_estimator.cpp
    src/rx/noise_estimators.cpp
    src/rx/equalizers.cpp
    src/link/qam_ber.cpp
    src/link/effective_snr_estimator.cpp
    src/link/threshold_policy.cpp
)
target_include_directories(ofdm_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_definitions(ofdm_core PRIVATE
    "OFDM_PROGRAM_VERSION=\"${OFDM_PROGRAM_VERSION}\""
    "OFDM_COMPILER=\"${OFDM_COMPILER}\""
)
target_link_libraries(ofdm_core
    PUBLIC nlohmann_json::nlohmann_json
    PRIVATE pocketfft ofdm_warnings
)

# ---------------------------------------------------------------------------
# ofdm_sim
# ---------------------------------------------------------------------------
add_executable(ofdm_sim src/main.cpp)
target_link_libraries(ofdm_sim PRIVATE ofdm_core CLI11::CLI11 ofdm_warnings)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(OFDM_BUILD_TESTS)
    enable_testing()

    add_executable(unit_tests
        tests/test_fft.cpp
        tests/test_config.cpp
        tests/test_rng.cpp
        tests/test_frame_layout.cpp
        tests/test_pdp.cpp
        tests/test_workspace.cpp
        tests/test_interfaces.cpp
        tests/test_crc16.cpp
        tests/test_bit_source.cpp
        tests/test_qam.cpp
        tests/test_ofdm_tx.cpp
        tests/test_ofdm_rx.cpp
        tests/test_awgn.cpp
        tests/test_tdl.cpp
        tests/test_run_point.cpp
        tests/test_monte_carlo_runner.cpp
        tests/test_result_writer.cpp
        tests/test_perfect_csi.cpp
        tests/test_ls_estimator.cpp
        tests/test_noise_estimators.cpp
        tests/test_equalizers.cpp
        tests/test_fading_link.cpp
        tests/test_qam_ber.cpp
        tests/test_effective_snr.cpp
        tests/test_policy.cpp
        tests/test_adaptive_link.cpp
    )
    target_link_libraries(unit_tests PRIVATE GTest::gtest_main ofdm_core ofdm_warnings)
    target_compile_definitions(unit_tests PRIVATE
        OFDM_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    )

    include(GoogleTest)
    gtest_discover_tests(unit_tests)

    add_executable(dump_2_1 tests/tools/phase2/dump_2_1.cpp)
    target_link_libraries(dump_2_1 PRIVATE ofdm_core ofdm_warnings)

    add_executable(dump_2_2 tests/tools/phase2/dump_2_2.cpp)
    target_link_libraries(dump_2_2 PRIVATE ofdm_core ofdm_warnings)

    add_executable(dump_2_3 tests/tools/phase2/dump_2_3.cpp)
    target_link_libraries(dump_2_3 PRIVATE ofdm_core ofdm_warnings)

    add_executable(dump_2_4 tests/tools/phase2/dump_2_4.cpp)
    target_link_libraries(dump_2_4 PRIVATE ofdm_core ofdm_warnings)

    add_executable(dump_2_5 tests/tools/phase2/dump_2_5.cpp)
    target_link_libraries(dump_2_5 PRIVATE ofdm_core ofdm_warnings)

    add_executable(dump_2_6 tests/tools/phase2/dump_2_6.cpp)
    target_link_libraries(dump_2_6 PRIVATE ofdm_core ofdm_warnings)

    add_executable(dump_3_1 tests/tools/phase3/dump_3_1.cpp)
    target_link_libraries(dump_3_1 PRIVATE ofdm_core ofdm_warnings)

    add_executable(dump_3_2 tests/tools/phase3/dump_3_2.cpp)
    target_link_libraries(dump_3_2 PRIVATE ofdm_core ofdm_warnings)

    add_executable(dump_3_3 tests/tools/phase3/dump_3_3.cpp)
    target_link_libraries(dump_3_3 PRIVATE ofdm_core ofdm_warnings)

    add_executable(estimation_mse tests/tools/phase3/estimation_mse.cpp)
    target_link_libraries(estimation_mse PRIVATE ofdm_core ofdm_warnings)

    add_executable(dump_3_5 tests/tools/phase3/dump_3_5.cpp)
    target_link_libraries(dump_3_5 PRIVATE ofdm_core ofdm_warnings)

    add_executable(adaptation_study tests/tools/phase3/adaptation_study.cpp)
    target_link_libraries(adaptation_study PRIVATE ofdm_core ofdm_warnings)

    add_executable(bench_stages tests/tools/phase4/bench_stages.cpp)
    target_link_libraries(bench_stages PRIVATE ofdm_core ofdm_warnings)

    function(ofdm_cli_test name)
      cmake_parse_arguments(A "" "EXIT;STDOUT_REGEX;STDERR_REGEX;STDOUT_FILE" "ARGS" ${ARGN})
      list(JOIN A_ARGS "|" joined)
      if(DEFINED OFDM_CLI_WORKDIR)
        set(cli_workdir "${OFDM_CLI_WORKDIR}")
      else()
        set(cli_workdir "${CMAKE_CURRENT_SOURCE_DIR}")
      endif()
      set(defs "-DEXE=$<TARGET_FILE:ofdm_sim>" "-DEXPECT_EXIT=${A_EXIT}" "-DARGS=${joined}"
               "-DWORKDIR=${cli_workdir}")
      foreach(k STDOUT_REGEX STDERR_REGEX STDOUT_FILE)
        if(DEFINED A_${k})
          list(APPEND defs "-D${k}=${A_${k}}")
        endif()
      endforeach()
      add_test(NAME ${name}
               COMMAND ${CMAKE_COMMAND} ${defs} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/RunAndCheck.cmake)
    endfunction()

    ofdm_cli_test(cli_describe_default EXIT 0
        ARGS --config configs/default.json --describe
        STDOUT_FILE tests/data/describe_default.txt)
    ofdm_cli_test(cli_describe_demo EXIT 0
        ARGS --config configs/demo.json --describe
        STDOUT_FILE tests/data/describe_demo.txt)
    ofdm_cli_test(cli_validate_default EXIT 0
        ARGS --config configs/default.json --validate-only
        STDOUT_REGEX "^OK: default")
    ofdm_cli_test(cli_validate_demo EXIT 0
        ARGS --config configs/demo.json --validate-only
        STDOUT_REGEX "^OK: demo")
    ofdm_cli_test(cli_validate_awgn_qpsk EXIT 0
        ARGS --config configs/awgn_qpsk.json --validate-only
        STDOUT_REGEX "^OK: awgn_qpsk")
    ofdm_cli_test(cli_validate_awgn_16qam EXIT 0
        ARGS --config configs/awgn_16qam.json --validate-only
        STDOUT_REGEX "^OK: awgn_16qam")
    ofdm_cli_test(cli_validate_awgn_64qam EXIT 0
        ARGS --config configs/awgn_64qam.json --validate-only
        STDOUT_REGEX "^OK: awgn_64qam")
    ofdm_cli_test(cli_reject_bad_cp EXIT 1
        ARGS --config tests/data/bad_cp_etu.json --validate-only
        STDERR_REGEX "configuration error: \\[V10\\]")
    ofdm_cli_test(cli_reject_unknown_key EXIT 1
        ARGS --config tests/data/unknown_key.json --validate-only
        STDERR_REGEX "unknown key 'ofdm\\.n_cp_len'")
    ofdm_cli_test(cli_reject_not_json EXIT 1
        ARGS --config tests/data/not_json.json --validate-only
        STDERR_REGEX "configuration error")
    ofdm_cli_test(cli_usage_no_args EXIT 2
        STDERR_REGEX "--config")
    ofdm_cli_test(cli_usage_missing_file EXIT 2
        ARGS --config does/not/exist.json)
    ofdm_cli_test(cli_usage_exclusive EXIT 2
        ARGS --config configs/default.json --describe --validate-only)
    ofdm_cli_test(cli_help EXIT 0
        ARGS --help
        STDOUT_REGEX "--config")
    set(OFDM_CLI_WORKDIR ${CMAKE_CURRENT_BINARY_DIR})
    ofdm_cli_test(cli_run_small EXIT 0
        ARGS --config ${CMAKE_CURRENT_SOURCE_DIR}/tests/golden/run/run_demo_16qam_clean.json
        STDOUT_REGEX "run_demo_16qam_clean\\.csv")
    ofdm_cli_test(cli_run_progress EXIT 0
        ARGS --config ${CMAKE_CURRENT_SOURCE_DIR}/tests/golden/run/run_demo_qpsk.json
        STDERR_REGEX "\\[2/4\\] SNR 7 dB: 5 frames")
    ofdm_cli_test(cli_run_not_available EXIT 1
        ARGS --config ${CMAKE_CURRENT_SOURCE_DIR}/tests/golden/run/run_not_available.json
        STDERR_REGEX "receiver\\.estimator")
    ofdm_cli_test(cli_run_bad_output EXIT 1
        ARGS --config ${CMAKE_CURRENT_SOURCE_DIR}/tests/golden/run/run_bad_output.json
        STDERR_REGEX "output error")
    unset(OFDM_CLI_WORKDIR)
endif()
