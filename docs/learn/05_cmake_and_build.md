# 05 — CMake and the Build System

This chapter explains CMake from zero using the repository's real `CMakeLists.txt`, `cmake/Dependencies.cmake`, `cmake/RunAndCheck.cmake`, and `CMakePresets.json`. The actual `CMakeLists.txt` is walked through top to bottom.

## 5.1 What a build system does, and why CMake generates Ninja

A compiler turns one `.cpp` file into an object file (`.o`); a linker combines object files and libraries into an executable or a library. Doing that by hand for 7 sources, 7 test files, and four third-party dependencies would be slow and error-prone: you would have to remember every `-I` path, `-D` definition, warning flag, and which files changed.

**CMake** is a *build-system generator*. You describe targets and usage requirements once in `CMakeLists.txt`; CMake writes files for a lower-level tool. Here the **Ninja** generator is selected in every preset ("generator": "Ninja"). Ninja reads `build.ninja` and runs only the commands needed for changed files, in parallel. Alternatives are Makefiles (slower dependency checks on large projects) or IDE generators; Ninja is fast, cross-platform, and simple.

`CMAKE_EXPORT_COMPILE_COMMANDS ON` (`CMakeLists.txt:7`) makes CMake write `compile_commands.json` — the exact compiler command line for every translation unit (used in `06`).

## 5.2 The actual `CMakeLists.txt`, top to bottom

### Project header and C++ standard

```cmake
# CMakeLists.txt:1-7
cmake_minimum_required(VERSION 3.25)
project(ofdm_amc VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
```

- `cmake_minimum_required(VERSION 3.25)`: requires CMake ≥ 3.25 (the presets file uses `version` 6 semantics and the build uses modern target features).
- `project(ofdm_amc VERSION 0.1.0 LANGUAGES CXX)`: names the project and enables only the C++ language (no C compiler needed). `VERSION` sets project version variables.
- `CMAKE_CXX_STANDARD 20` + `REQUIRED ON`: request C++20 and fail if unavailable. `CMAKE_CXX_EXTENSIONS OFF`: pass `-std=c++20` rather than `-std=gnu++20`, keeping strictly standard C++ (the sanitizer flags and warning probes in `06` confirm this).
- `CMAKE_EXPORT_COMPILE_COMMANDS ON`: produce `compile_commands.json` in each build directory.

### Options

```cmake
# CMakeLists.txt:9-16
option(OFDM_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)
option(OFDM_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(OFDM_BUILD_TESTS "Build the unit tests" ON)

if(OFDM_ENABLE_SANITIZERS)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
endif()
```

`option(name "help" default)` creates a cache variable that users can override with `-D...=ON/OFF`. Defaults are deliberately conservative: warnings-as-errors is OFF for a casual local build but turned ON by `scripts/check_all.sh` and CI; sanitizers OFF except in the `asan` preset; tests ON by default. When `OFDM_ENABLE_SANITIZERS` is ON, directory-scoped `add_compile_options` and `add_link_options` instrument every target in this directory (the core library, CLI, and unit tests) so both compilation and linking use ASan/UBSan.

### Dependencies

```cmake
# CMakeLists.txt:18
include(cmake/Dependencies.cmake)
```

`cmake/Dependencies.cmake` (43 lines) uses `FetchContent` to download and verify four pinned dependencies:

```cmake
# cmake/Dependencies.cmake:5-12
set(JSON_BuildTests OFF CACHE INTERNAL "Disable nlohmann/json tests")
set(JSON_Install OFF CACHE INTERNAL "Disable nlohmann/json install rules")
FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/archive/refs/tags/v3.11.3.tar.gz
    URL_HASH SHA256=0d8ef5af7f9794e3263480193c491549b2ba6cc74bb018906202ada498a79406
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(nlohmann_json)
```

`FetchContent_Declare` names a dependency and says where to get it; `URL_HASH SHA256=...` verifies the downloaded archive so a changed/corrupted tarball fails configuration. `DOWNLOAD_EXTRACT_TIMESTAMP TRUE` sets extracted file timestamps to the extraction time (avoids warning policy CMP0135 and keeps incremental builds stable). `FetchContent_MakeAvailable` downloads (if needed), extracts into `build/<preset>/_deps/`, and processes the dependency's own CMake project if it has one.

The four dependencies and their pins (also documented in `THIRD_PARTY.md`):

| Dependency | Pin | Purpose | Visibility |
|---|---|---|---|
| nlohmann/json | `v3.11.3` | JSON config parsing/serialisation | `ofdm_core` PUBLIC |
| PocketFFT | commit `2b80f5e...` | FFT backend (header-only) | `ofdm_core` PRIVATE |
| CLI11 | `v2.4.2` | CLI parsing | `ofdm_sim` only |
| GoogleTest | `v1.15.2` | unit tests | fetched only if `OFDM_BUILD_TESTS` |

A subtle point for PocketFFT:

```cmake
# cmake/Dependencies.cmake:22-24
add_library(pocketfft INTERFACE)
target_include_directories(pocketfft SYSTEM INTERFACE ${pocketfft_SOURCE_DIR})
target_compile_definitions(pocketfft INTERFACE POCKETFFT_NO_MULTITHREADING)
```

PocketFFT is a header-only library whose upstream repository has **no CMake project**. `FetchContent_MakeAvailable(pocketfft)` therefore only downloads/extracts it; there is no imported target to link. The repository defines a hand-made **INTERFACE** target: it has no compiled sources, only usage requirements. `SYSTEM` marks the include directory as system headers, so compiler warnings from `pocketfft_hdronly.h` are suppressed even under `-Wall -Wextra -Wpedantic -Werror`; our own code stays warning-clean. The `INTERFACE` compile definition `POCKETFFT_NO_MULTITHREADING` applies to anything using the target (`06` shows it in `compile_commands.json`).

GoogleTest is guarded by `if(OFDM_BUILD_TESTS)` (`Dependencies.cmake:35-43`), so a library-only build does not download it.

### Warn once, apply everywhere: `ofdm_warnings` INTERFACE target

```cmake
# CMakeLists.txt:20-33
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
```

The `ofdm_warnings` target contains no code; it carries compile options as **INTERFACE** requirements. Project targets that link it (`ofdm_core` PRIVATE, `ofdm_sim` PRIVATE, `unit_tests` PRIVATE) inherit the flags; third-party targets do not, because the warning flags are not added globally. This directly supports the comment: warnings are used only on our code, never on fetched dependencies.

### The three key target commands and the PUBLIC / PRIVATE / INTERFACE rule

CMake's visibility keywords control *usage requirements* (include directories, compile options, compile definitions, linked libraries):

- **PRIVATE**: only this target uses the requirement; consumers do not inherit it.
- **INTERFACE**: this target does not use it itself (typical for header-only targets); consumers inherit it.
- **PUBLIC**: both this target *and* its consumers inherit it.

```cmake
# CMakeLists.txt:38-50
add_library(ofdm_core STATIC
    src/core/config.cpp
    src/core/workspace.cpp
    src/dsp/pocketfft_engine.cpp
    src/phy/frame_layout.cpp
    src/channel/pdp.cpp
    src/sim/link_simulator.cpp
)
target_include_directories(ofdm_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(ofdm_core
    PUBLIC nlohmann_json::nlohmann_json
    PRIVATE pocketfft ofdm_warnings
)
```

- `add_library(ofdm_core STATIC ...)` builds a static archive `libofdm_core.a` from the six Phase 1 `.cpp` files.
- `target_include_directories(... PUBLIC include)` makes `include/` available to `ofdm_core` and to every target that links it (`ofdm_sim`, `unit_tests`), because public headers include `ofdm/...` headers.
- `PUBLIC nlohmann_json::nlohmann_json`: `config.hpp` includes `<nlohmann/json_fwd.hpp>`, so consumers of `ofdm_core` headers also need nlohmann's include path.
- `PRIVATE pocketfft ofdm_warnings`: PocketFFT is used only inside `src/dsp/pocketfft_engine.cpp`, and warnings apply only to our target, so neither leaks to consumers.
- `target_compile_definitions(unit_tests PRIVATE OFDM_SOURCE_DIR="...")` (below) is another PRIVATE usage requirement: tests see the source root path; no library consumer does.

```cmake
# CMakeLists.txt:55-56
add_executable(ofdm_sim src/main.cpp)
target_link_libraries(ofdm_sim PRIVATE ofdm_core CLI11::CLI11 ofdm_warnings)
```

`ofdm_sim` is the CLI executable. It links `ofdm_core` (which transitively provides `include/` and nlohmann), CLI11 (only this executable uses it), and the warning options.

### Tests, `gtest_discover_tests`, and the CLI-test helper

```cmake
# CMakeLists.txt:61-79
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
    )
    target_link_libraries(unit_tests PRIVATE GTest::gtest_main ofdm_core ofdm_warnings)
    target_compile_definitions(unit_tests PRIVATE
        OFDM_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    )

    include(GoogleTest)
    gtest_discover_tests(unit_tests)
```

`enable_testing()` turns on CTest support for this directory. `unit_tests` compiles all seven test files into one executable and links `GTest::gtest_main` (GoogleTest plus a `main`), `ofdm_core`, and `ofdm_warnings`. `OFDM_SOURCE_DIR` lets tests open `configs/default.json` and golden files regardless of the working directory (`sourcePath` in `test_config.cpp:22`). `include(GoogleTest)` loads CMake's GoogleTest integration; `gtest_discover_tests(unit_tests)` runs `unit_tests --gtest_list_tests` at **build time** and registers one CTest test per GoogleTest case (including each parameterised expansion and each `TEST_P` instance). That is how the 66 GoogleTest CTest entries in `07` appear automatically.

For the 11 CLI tests, the file defines a helper function:

```cmake
# CMakeLists.txt:81-93
    function(ofdm_cli_test name)
      cmake_parse_arguments(A "" "EXIT;STDOUT_REGEX;STDERR_REGEX;STDOUT_FILE" "ARGS" ${ARGN})
      list(JOIN A_ARGS "|" joined)
      set(defs "-DEXE=$<TARGET_FILE:ofdm_sim>" "-DEXPECT_EXIT=${A_EXIT}" "-DARGS=${joined}"
               "-DWORKDIR=${CMAKE_CURRENT_SOURCE_DIR}")
      foreach(k STDOUT_REGEX STDERR_REGEX STDOUT_FILE)
        if(DEFINED A_${k})
          list(APPEND defs "-D${k}=${A_${k}}")
        endif()
      endforeach()
      add_test(NAME ${name}
               COMMAND ${CMAKE_COMMAND} ${defs} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/RunAndCheck.cmake)
    endfunction()
```

- `cmake_parse_arguments(A "" "EXIT;STDOUT_REGEX;STDERR_REGEX;STDOUT_FILE" "ARGS" ${ARGN})`: one-value keywords `EXIT`, `STDOUT_REGEX`, `STDERR_REGEX`, `STDOUT_FILE`, and multi-value keyword `ARGS`; results are prefixed `A_`.
- `list(JOIN A_ARGS "|" joined)`: arguments are joined with `|` because CMake list separators are semicolons and passing them through `-D` would be ambiguous; `RunAndCheck.cmake` splits on `|`.
- `$<TARGET_FILE:ofdm_sim>` is a **generator expression**: CMake evaluates it at generate time to the absolute path of the built executable (in this build, `.../build/release/ofdm_sim`). No hard-coded build type or platform suffix.
- `add_test(NAME ... COMMAND ${CMAKE_COMMAND} ... -P cmake/RunAndCheck.cmake)` registers a CTest test that runs CMake in **script mode** (`-P`).

The 11 calls at `CMakeLists.txt:95-125` each pass `EXIT`, `ARGS`, and one checker (`STDOUT_FILE`, `STDOUT_REGEX`, or `STDERR_REGEX`). They are listed in `07`.

### `cmake -P` script mode and `RunAndCheck.cmake` line by line

`cmake -P file.cmake` runs a CMake script as a program: no project, no generator, no build files — just sequential CMake language commands with variables passed via `-DNAME=value`. `cmake/RunAndCheck.cmake` (44 lines) is such a script:

```cmake
# cmake/RunAndCheck.cmake:5-20
cmake_minimum_required(VERSION 3.25)
foreach(v EXE EXPECT_EXIT)
  if(NOT DEFINED ${v})
    message(FATAL_ERROR "RunAndCheck: ${v} not set")
  endif()
endforeach()
set(_args "")
if(DEFINED ARGS AND NOT ARGS STREQUAL "")
  string(REPLACE "|" ";" _args "${ARGS}")
endif()
if(NOT DEFINED WORKDIR)
  set(WORKDIR "${CMAKE_CURRENT_LIST_DIR}")
endif()
execute_process(COMMAND "${EXE}" ${_args}
                WORKING_DIRECTORY "${WORKDIR}"
                RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
```

- Lines 6–10 require `EXE` and `EXPECT_EXIT`, otherwise fatal error.
- Lines 11–14 turn the `|`-separated `ARGS` string into a CMake list `_args` (semicolon-separated).
- Lines 15–17 default `WORKDIR` to the script's directory if not supplied.
- Lines 18–20 run the executable with `execute_process`, capturing exit code `_rc`, stdout `_out`, and stderr `_err`. Running with `WORKING_DIRECTORY` set to the source root (passed by `CMakeLists.txt:85`) is why relative arguments like `configs/default.json` work — the fix recorded as errata E7 in `docs/archive/phase1/PHASE1_DOCUMENTATION.md`.

The rest checks expectations and fails with a detailed message:

```cmake
# cmake/RunAndCheck.cmake:21-43
set(_fail "")
if(NOT "${_rc}" STREQUAL "${EXPECT_EXIT}")
  string(APPEND _fail "exit code '${_rc}', expected '${EXPECT_EXIT}'\n")
endif()
if(DEFINED STDOUT_REGEX AND NOT _out MATCHES "${STDOUT_REGEX}")
  string(APPEND _fail "stdout does not match /${STDOUT_REGEX}/\n")
endif()
...
if(DEFINED STDOUT_FILE)
  if(NOT IS_ABSOLUTE "${STDOUT_FILE}")
    set(STDOUT_FILE "${WORKDIR}/${STDOUT_FILE}")
  endif()
  file(READ "${STDOUT_FILE}" _golden)
  string(REPLACE "\r\n" "\n" _golden "${_golden}")
  string(REPLACE "\r\n" "\n" _norm "${_out}")
  if(NOT _norm STREQUAL _golden)
    string(APPEND _fail "stdout differs from ${STDOUT_FILE}\n--- got ---\n${_out}--- expected ---\n${_golden}")
  endif()
endif()
if(_fail)
  message(FATAL_ERROR "RunAndCheck failed for: ${EXE} ${_args}\n${_fail}--- stdout ---\n${_out}--- stderr ---\n${_err}")
endif()
```

Key details: exit code is compared as a string to `EXPECT_EXIT`; stdout/stderr regexes use CMake's `MATCHES`; golden files are resolved relative to `WORKDIR` if not absolute, and both golden and actual output have `\r\n` normalised to `\n` so Windows checkouts still match; any accumulated failure ends with `message(FATAL_ERROR)`, which makes CTest mark the test failed and prints the diff plus captured streams. If everything matches, the script exits successfully.

### What lives in `build/<preset>/` and why it is ignored

A configured release tree contains (verified in this workspace):

```text
CMakeCache.txt
CMakeFiles/
CTestTestfile.cmake
Testing/
_deps/
bin/
build.ninja
cmake_install.cmake
compile_commands.json
lib/
libofdm_core.a
ofdm_sim
unit_tests
unit_tests[1]_include.cmake
unit_tests[1]_tests.cmake
```

- `CMakeCache.txt` stores configuration choices (compiler, build type, options).
- `build.ninja`, `CMakeFiles/`, `cmake_install.cmake` are generated build rules and compiler-specific metadata.
- `compile_commands.json` is the per-file command database.
- `_deps/` holds fetched source trees (`nlohmann_json-src`, `pocketfft-src`, `cli11-src`, `googletest-src`) and their build trees.
- `libofdm_core.a`, `ofdm_sim`, `unit_tests` are the actual outputs; `lib/` holds `libgtest.a`, etc.
- `Testing/` stores CTest logs; the `unit_tests[1]_*` files are generated by `gtest_discover_tests`.

All of this is generated, large, and machine/toolchain-specific. `.gitignore:1-3` ignores `build/`, `results/`, and `compile_commands.json`, so a clean source checkout never commits binaries or caches. A fresh configure recreates everything from `CMakeLists.txt`, `CMakePresets.json`, and the pinned dependency hashes.

## 5.3 `CMakePresets.json`: configure, build, and test presets

`CMakePresets.json` (version 6, minimum CMake 3.25) defines five configure presets, matching build presets, and matching test presets:

| Preset | Inherits | Generator | Binary dir | Cache variables |
|---|---|---|---|---|
| `debug` | — | Ninja | `build/debug` | `CMAKE_BUILD_TYPE=Debug` |
| `release` | — | Ninja | `build/release` | `CMAKE_BUILD_TYPE=Release` |
| `asan` | — | Ninja | `build/asan` | `CMAKE_BUILD_TYPE=Debug`, `OFDM_ENABLE_SANITIZERS=ON` |
| `clang-release` | `release` | Ninja (inherited) | `build/clang-release` | `CMAKE_CXX_COMPILER=clang++` |
| `clang-asan` | `asan` | Ninja (inherited) | `build/clang-asan` | `CMAKE_CXX_COMPILER=clang++` |

```json
// CMakePresets.json:27-54
    {
      "name": "asan",
      "displayName": "Debug + ASan/UBSan",
      "generator": "Ninja",
      "binaryDir": "${sourceDir}/build/asan",
      "cacheVariables": {
        "CMAKE_BUILD_TYPE": "Debug",
        "OFDM_ENABLE_SANITIZERS": "ON"
      }
    },
    {
      "name": "clang-release",
      "displayName": "Clang Release",
      "inherits": "release",
      "binaryDir": "${sourceDir}/build/clang-release",
      "cacheVariables": {
        "CMAKE_CXX_COMPILER": "clang++"
      }
    },
```

- `binaryDir` uses `${sourceDir}`, so each preset gets its own build tree and they do not clobber each other's `CMakeCache.txt`.
- `inherits: "release"` lets `clang-release` reuse the generator and `Release` build type, overriding only the binary dir and compiler; `clang-asan` inherits from `asan`.
- Build presets (`:56-77`) each name their `configurePreset`; test presets (`:78-114`) each name `configurePreset` and set `"output": {"outputOnFailure": true}`, so CTest prints details only for failing tests.

Typical workflow:

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

For the real configure/build output (debug preset, shortened):

```text
$ cmake --preset debug
Preset CMake variables:

  CMAKE_BUILD_TYPE="Debug"

-- The CXX compiler identification is GNU 13.3.0
...
-- Using the multi-header code from /home/ali/fara/ofdm-amc/build/debug/_deps/nlohmann_json-src/include/
...
-- Configuring done (26.9s)
-- Generating done (0.0s)
-- Build files have been written to: /home/ali/fara/ofdm-amc/build/debug

$ cmake --build --preset debug
[1/25] Building CXX object CMakeFiles/ofdm_core.dir/src/channel/pdp.cpp.o
...
[16/25] Linking CXX static library libofdm_core.a
[17/25] Building CXX object CMakeFiles/ofdm_sim.dir/src/main.cpp.o
[18/25] Linking CXX executable ofdm_sim
...
[25/25] Linking CXX executable unit_tests
```

The configure time was dominated by the one-time dependency download; subsequent configures are fast because `_deps` is already populated.

## 5.4 `scripts/check_all.sh`

```sh
# scripts/check_all.sh:1-19
#!/usr/bin/env bash
# Configure, build and test every preset. Spec: section 10, closeout T1.4.
set -euo pipefail

for preset in debug release asan clang-release; do
    cmake --preset "${preset}" -DOFDM_WARNINGS_AS_ERRORS=ON
    cmake --build --preset "${preset}"
    ctest --preset "${preset}"
done

if ! cmake --preset clang-asan -DOFDM_WARNINGS_AS_ERRORS=ON; then
    echo "clang-asan: SKIPPED (configure failed)"
elif ! cmake --build --preset clang-asan; then
    echo "clang-asan: SKIPPED (build/link failed)"
else
    ctest --preset clang-asan
fi

echo "ALL GREEN"
```

`set -euo pipefail` makes the script stop on any error, treat unset variables as errors, and propagate failures inside pipelines. The first loop configures, builds, and tests `debug`, `release`, `asan`, and `clang-release` with warnings-as-errors forced ON (overriding the default OFF via `-D`). The `clang-asan` preset is attempted separately because Clang sanitizer runtime support may be missing on some machines; configure or build/link failure is reported as SKIPPED, while a successful build must pass its tests. On success it prints `ALL GREEN`. In this workspace, Clang is installed locally under `~/.local`, so `PATH="$HOME/.local/bin:$PATH"` is needed before invoking Clang presets.
