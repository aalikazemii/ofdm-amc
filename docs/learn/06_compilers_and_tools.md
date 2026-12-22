# 06 — Compilers, Warnings, Sanitizers, Ninja, and CI

This chapter covers how compilation and linking work in this project, the exact compiler flags used by the Debug and Release presets, every warning flag with a real diagnostic, sanitizers, Ninja, `.clang-format`, and the CI workflow line by line.

## 6.1 Compiling and linking

**Compiling** translates one translation unit (a `.cpp` file plus all headers it includes) into an object file containing machine code and unresolved symbol references. **Linking** combines object files and libraries, resolves symbols, and produces an executable or archive.

Real artifacts from `build/release`:

```text
$ file build/release/libofdm_core.a build/release/ofdm_sim build/release/unit_tests
build/release/libofdm_core.a: current ar archive
build/release/ofdm_sim:       ELF 64-bit LSB pie executable, x86-64, ...
build/release/unit_tests:     ELF 64-bit LSB pie executable, x86-64, ...
```

`libofdm_core.a` is a **static library**: an `ar` archive of object files. `ar t` lists its members:

```text
$ ar t build/release/libofdm_core.a
config.cpp.o
workspace.cpp.o
pocketfft_engine.cpp.o
frame_layout.cpp.o
pdp.cpp.o
link_simulator.cpp.o
```

When an executable links a static library, the linker pulls in the needed object files and copies their code into the final executable. Header-only dependencies (nlohmann/json, PocketFFT) contribute no object files; their code is compiled into our translation units where included. The examples in `docs/learn/examples/` link `build/release/libofdm_core.a` directly, e.g.:

```sh
g++ -std=c++20 -Wall -Wextra -Wconversion -Wsign-conversion \
    -Iinclude -Ibuild/release/_deps/nlohmann_json-src/include \
    docs/learn/examples/ex04_fft8.cpp build/release/libofdm_core.a -o /tmp/ex04_fft8
```

`-std=c++20` selects the C++20 language standard. `-Iinclude` makes `ofdm/...` headers visible; `-Ibuild/release/_deps/nlohmann_json-src/include` makes `<nlohmann/json_fwd.hpp>` visible because `config.hpp` includes it. `-o` names the output executable.

## 6.2 Debug vs Release: the real commands from `compile_commands.json`

`compile_commands.json` records the exact command for every source file. In this workspace, the entry for `src/core/config.cpp` was:

```text
# build/debug/compile_commands.json
/usr/bin/c++ -DPOCKETFFT_NO_MULTITHREADING -I/home/ali/fara/ofdm-amc/include
  -I/home/ali/fara/ofdm-amc/build/debug/_deps/nlohmann_json-src/include
  -isystem /home/ali/fara/ofdm-amc/build/debug/_deps/pocketfft-src
  -g -std=c++20 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion
  -Wshadow -Wnon-virtual-dtor -Werror -o CMakeFiles/ofdm_core.dir/src/core/config.cpp.o
  -c /home/ali/fara/ofdm-amc/src/core/config.cpp

# build/release/compile_commands.json
/usr/bin/c++ -DPOCKETFFT_NO_MULTITHREADING -I/home/ali/fara/ofdm-amc/include
  -I/home/ali/fara/ofdm-amc/build/release/_deps/nlohmann_json-src/include
  -isystem /home/ali/fara/ofdm-amc/build/release/_deps/pocketfft-src
  -O3 -DNDEBUG -std=c++20 -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion
  -Wshadow -Wnon-virtual-dtor -Werror -o CMakeFiles/ofdm_core.dir/src/core/config.cpp.o
  -c /home/ali/fara/ofdm-amc/src/core/config.cpp
```

(Line breaks added for readability; each is one line in the JSON.)

- **Debug** passes `-g` (and no optimisation flag, equivalent to `-O0`): fast compiles, full debug symbols, predictable stepping. **Release** passes `-O3 -DNDEBUG`: aggressive optimisation and `assert()` disabled.
- `-DPOCKETFFT_NO_MULTITHREADING` comes from the `INTERFACE` compile definition of the `pocketfft` target.
- `-I.../include` is `ofdm_core`'s PUBLIC include; `-isystem .../pocketfft-src` is PocketFFT's SYSTEM include (warnings there suppressed).
- `-I.../nlohmann_json-src/include` is PUBLIC via `nlohmann_json::nlohmann_json`.
- The warning set is identical in both presets because it comes from `ofdm_warnings`; `-Werror` appears because this build was configured with `-DOFDM_WARNINGS_AS_ERRORS=ON` (as `scripts/check_all.sh` and CI do).
- The ASan preset adds `-fsanitize=address,undefined -fno-omit-frame-pointer` (from `CMakeLists.txt:13-16`) and uses Debug plus the sanitizer flags.

## 6.3 Every warning flag, with a real 3-line trigger

The project enables these flags on its own targets (`CMakeLists.txt:21-33`). Each probe below was compiled with `g++ (Ubuntu 13.3.0) -std=c++20 -fsyntax-only`; the diagnostics are real output. Without `-Werror`, GCC still exits 0 while printing the warning; with `-Werror` (last probe) the same warning becomes an error and exits 1.

### `-Wall`: basic suspicious constructs (unused variables, suspicious expressions)

```cpp
// /tmp/probes/warn_wall.cpp
int main() {
    int unused = 1;
    return 0;
}
```

```text
$ g++ -std=c++20 -Wall -fsyntax-only /tmp/probes/warn_wall.cpp
rc=0
/tmp/probes/warn_wall.cpp: In function ‘int main()’:
/tmp/probes/warn_wall.cpp:2:9: warning: unused variable ‘unused’ [-Wunused-variable]
    2 |     int unused = 1;
      |         ^~~~~~
```

### `-Wextra`: additional checks beyond `-Wall` (e.g. unused parameters)

```cpp
// /tmp/probes/warn_wextra.cpp
int f(int x) { return 0; }
int main() {
    return f(1);
}
```

```text
$ g++ -std=c++20 -Wall -Wextra -fsyntax-only /tmp/probes/warn_wextra.cpp
rc=0
/tmp/probes/warn_wextra.cpp: In function ‘int f(int)’:
/tmp/probes/warn_wextra.cpp:1:11: warning: unused parameter ‘x’ [-Wunused-parameter]
    1 | int f(int x) { return 0; }
      |       ~~~~^
```

### `-Wpedantic`: non-standard extensions

```cpp
// /tmp/probes/warn_pedantic.cpp
int main() {
    int a[0];
    return 0;
}
```

```text
$ g++ -std=c++20 -Wpedantic -fsyntax-only /tmp/probes/warn_pedantic.cpp
rc=0
/tmp/probes/warn_pedantic.cpp: In function ‘int main()’:
/tmp/probes/warn_pedantic.cpp:2:11: warning: ISO C++ forbids zero-size array ‘a’ [-Wpedantic]
    2 |     int a[0];
      |           ^
```

### `-Wconversion`: implicit conversions that may change value

```cpp
// /tmp/probes/warn_conversion.cpp
int main() {
    long long big = 5000000000LL;
    int i = big;
    return i;
}
```

```text
$ g++ -std=c++20 -Wconversion -fsyntax-only /tmp/probes/warn_conversion.cpp
rc=0
/tmp/probes/warn_conversion.cpp: In function ‘int main()’:
/tmp/probes/warn_conversion.cpp:3:13: warning: conversion from ‘long long int’ to ‘int’ may change value [-Wconversion]
    3 |     int i = big;
      |             ^~~
```

### `-Wsign-conversion`: signed/unsigned conversions (included in `-Wconversion` only partially by some compilers — see 6.4)

```cpp
// /tmp/probes/warn_signconversion.cpp
int main() {
    int i = -1;
    unsigned u = i;
    return 0;
}
```

```text
$ g++ -std=c++20 -Wsign-conversion -fsyntax-only /tmp/probes/warn_signconversion.cpp
rc=0
/tmp/probes/warn_signconversion.cpp: In function ‘int main()’:
/tmp/probes/warn_signconversion.cpp:3:18: warning: conversion to ‘unsigned int’ from ‘int’ may change the sign of the result [-Wsign-conversion]
    3 |     unsigned u = i;
      |                  ^
```

### `-Wshadow`: a local declaration hides an outer/global one

```cpp
// /tmp/probes/warn_shadow.cpp
int value = 1;
int main() {
    int value = 2;
    return value;
}
```

```text
$ g++ -std=c++20 -Wshadow -fsyntax-only /tmp/probes/warn_shadow.cpp
rc=0
/tmp/probes/warn_shadow.cpp: In function ‘int main()’:
/tmp/probes/warn_shadow.cpp:3:9: warning: declaration of ‘value’ shadows a global declaration [-Wshadow]
    3 |     int value = 2;
      |         ^~~~~
/tmp/probes/warn_shadow.cpp:1:5: note: shadowed declaration is here
    1 | int value = 1;
      |     ^~~~~
```

### `-Wnon-virtual-dtor`: a polymorphic base class with a public non-virtual destructor

```cpp
// /tmp/probes/warn_nonvirtualdtor.cpp
struct B {
    virtual void f() {}
};
struct D : B {};
int main() { D d; B* p = &d; p->f(); return 0; }
```

```text
$ g++ -std=c++20 -Wnon-virtual-dtor -fsyntax-only /tmp/probes/warn_nonvirtualdtor.cpp
rc=0
/tmp/probes/warn_nonvirtualdtor.cpp:1:8: warning: ‘struct B’ has virtual functions and accessible non-virtual destructor [-Wnon-virtual-dtor]
    1 | struct B {
      |        ^
/tmp/probes/warn_nonvirtualdtor.cpp:4:8: warning: base class ‘struct B’ has accessible non-virtual destructor [-Wnon-virtual-dtor]
    4 | struct D : B {};
      |        ^
/tmp/probes/warn_nonvirtualdtor.cpp:4:8: warning: ‘struct D’ has virtual functions and accessible non-virtual destructor [-Wnon-virtual-dtor]
```

This is why `IFftEngine`, `IModulator`, `IChannel`, and all other interfaces have `virtual ~I...() = default;`.

### `-Werror`: turn warnings into errors

```cpp
// /tmp/probes/warn_werror.cpp
int main() {
    int unused = 1;
    return 0;
}
```

```text
$ g++ -std=c++20 -Wall -Werror -fsyntax-only /tmp/probes/warn_werror.cpp
rc=1
/tmp/probes/warn_werror.cpp: In function ‘int main()’:
/tmp/probes/warn_werror.cpp:2:9: error: unused variable ‘unused’ [-Werror=unused-variable]
    2 |     int unused = 1;
      |         ^~~~~~
cc1plus: all warnings being treated as errors
```

## 6.4 GCC vs Clang differences seen in this project

Both compilers were actually invoked in this workspace (`g++ 13.3.0`, `clang++ 18.1.3` under `~/.local/bin`). The main observed difference is sign-conversion diagnostics on the same probe:

```text
$ g++ -std=c++20 -Wconversion -fsyntax-only /tmp/probes/warn_signconversion.cpp
rc=0
(no diagnostics)

$ clang++ -std=c++20 -Wconversion -fsyntax-only /tmp/probes/warn_signconversion.cpp
rc=0
/tmp/probes/warn_signconversion.cpp:3:18: warning: implicit conversion changes signedness: 'int' to 'unsigned int' [-Wsign-conversion]
    3 |     unsigned u = i;
      |              ~   ^
1 warning generated.
```

GCC's `-Wconversion` alone did not flag `int` → `unsigned` in this case, whereas Clang did (with a diagnostic labelled `-Wsign-conversion`). Adding explicit `-Wsign-conversion` makes GCC catch it too:

```text
$ g++ -std=c++20 -Wsign-conversion -fsyntax-only /tmp/probes/warn_signconversion.cpp
rc=0
/tmp/probes/warn_signconversion.cpp:3:18: warning: conversion to ‘unsigned int’ from ‘int’ may change the sign of the result [-Wsign-conversion]
```

That is why the project enables both `-Wconversion` and `-Wsign-conversion`. Their wording also differs (e.g. GCC says "conversion from 'long long int' to 'int'", Clang says "implicit conversion loses integer precision: 'long long' to 'int' [-Wshorten-64-to-32]" for `-Wconversion` on the 64→32 probe), but under `-Werror` both fail the build. In this environment Clang is installed locally and must be put on `PATH` (`PATH="$HOME/.local/bin:$PATH"`); the `clang-release` and `clang-asan` presets simply set `CMAKE_CXX_COMPILER=clang++`.

## 6.5 AddressSanitizer and UndefinedBehaviorSanitizer

The `asan` preset enables `-fsanitize=address,undefined -fno-omit-frame-pointer` for compilation and linking (`CMakeLists.txt:13-16`). In this workspace the preset was configured, built, and tested: **77/77 tests pass** without any sanitizer report (test time about 2.3 s versus 0.23 s for plain Release).

**AddressSanitizer (ASan)** detects memory errors: heap/stack/global buffer overflows, use-after-free, use-after-scope, double free, and (with LeakSanitizer) leaks. It instruments memory accesses and surrounds allocations with red zones. Because the historical Phase 1 ASan example is not stored in the repository, the following minimal standalone reproduction was compiled and run in this workspace to show the diagnostic; it is an illustration, not a repo test file:

```cpp
// /tmp/probes/asan_uaf.cpp
int main() {
    int* p = new int(7);
    delete p;
    return *p;
}
```

```text
$ g++ -std=c++20 -g -fsanitize=address,undefined -fno-omit-frame-pointer /tmp/probes/asan_uaf.cpp -o /tmp/asan_uaf
compile rc=0
$ /tmp/asan_uaf
rc=1
==16837==ERROR: AddressSanitizer: heap-use-after-free on address 0x502000000010 at pc 0x555fb6e9e33d bp 0x7ffc51fc1370 sp 0x7ffc51fc1360
READ of size 4 at 0x502000000010 thread T0
    #0 0x555fb6e9e33c in main /tmp/probes/asan_uaf.cpp:4
freed by thread T0 here:
    #0 0x7f778873e5e8 in operator delete(void*, unsigned long) ...
previously allocated by thread T0 here:
    #0 0x7f778873d548 in operator new(unsigned long) ...
SUMMARY: AddressSanitizer: heap-use-after-free /tmp/probes/asan_uaf.cpp:4 in main
```

**UndefinedBehaviorSanitizer (UBSan)** detects undefined behaviour such as signed integer overflow, invalid shifts, misaligned loads, and out-of-bounds array indexing in some cases. A critical detail is that **by default UBSan prints a runtime error but does not change the exit code**, so a test can silently pass under UB; setting `UBSAN_OPTIONS=halt_on_error=1` makes it abort/exit nonzero. Real demonstration:

```cpp
// /tmp/probes/ubsan_overflow.cpp
#include <climits>
int main() {
    int x = INT_MAX;
    return x + 1;
}
```

```text
$ g++ -std=c++20 -g -fsanitize=undefined /tmp/probes/ubsan_overflow.cpp -o /tmp/ubsan_overflow
compile rc=0
$ /tmp/ubsan_overflow
rc=0
/tmp/probes/ubsan_overflow.cpp:4:16: runtime error: signed integer overflow: 2147483647 + 1 cannot be represented in type 'int'
$ UBSAN_OPTIONS=halt_on_error=1 /tmp/ubsan_overflow
rc=1
/tmp/probes/ubsan_overflow.cpp:4:16: runtime error: signed integer overflow: 2147483647 + 1 cannot be represented in type 'int'
```

With `halt_on_error=1`, the same UB becomes a failing run.

## 6.6 Ninja

Ninja is the generator backend for all presets. `cmake --preset release` writes `build/release/build.ninja`; `cmake --build --preset release` invokes `ninja -C build/release`-style build rules. Ninja executes only steps whose inputs changed, runs independent compiles in parallel, and is driven by the dependency graph CMake emits. Real outputs:

```text
$ cmake --build --preset release --target clean
[1/1] Cleaning all built files...
Cleaning... 26 files.

$ cmake --build --preset release
[1/25] Building CXX object CMakeFiles/ofdm_core.dir/src/channel/pdp.cpp.o
...
[25/25] Linking CXX executable unit_tests
```

## 6.7 `.clang-format`

```text
# .clang-format:1-4
BasedOnStyle: Google
IndentWidth: 4
ColumnLimit: 120
AccessModifierOffset: -4
```

This configures `clang-format` to start from Google style, use 4-space indentation (Google's default is 2), wrap lines at 120 columns, and indent access specifiers (`public:`, `private:`) by 4 columns to the left of the class member indentation (i.e. at the class's own indentation). The repository code follows this layout (4-space indentation, class access specifiers at class column, long lines wrapped around 120). Note: in this workspace `clang-format` was **not installed** — `clang-format --version` returned `/bin/sh: 1: clang-format: not found` (exit 127) — so only the static configuration can be explained; no formatting command output is shown.

## 6.8 The CI workflow line by line

```yaml
# .github/workflows/ci.yml:1-37
name: CI

on:
  push:
  pull_request:

jobs:
  build-and-test:
    runs-on: ubuntu-24.04
    strategy:
      fail-fast: false
      matrix:
        include:
          - name: gcc-release
            preset: release
          - name: gcc-asan
            preset: asan
          - name: clang-release
            preset: clang-release

    name: ${{ matrix.name }}
    steps:
      - uses: actions/checkout@v4

      - name: Install toolchain
        run: |
          sudo apt-get update
          sudo apt-get install -y ninja-build g++ clang

      - name: Configure
        run: cmake --preset ${{ matrix.preset }} -DOFDM_WARNINGS_AS_ERRORS=ON

      - name: Build
        run: cmake --build --preset ${{ matrix.preset }}

      - name: Test
        run: ctest --preset ${{ matrix.preset }}
```

- `on: push` and `pull_request`: run on every push and every pull request.
- One job `build-and-test` on `ubuntu-24.04` (which provides CMake and GCC 13; the workflow installs Ninja, g++, clang explicitly).
- `strategy.fail-fast: false`: if one matrix leg fails, the others still finish, giving complete feedback.
- `matrix.include` defines three independent jobs: `gcc-release` (preset `release`), `gcc-asan` (preset `asan`), and `clang-release` (preset `clang-release`). Note that `clang-asan` is in `CMakePresets.json` and `scripts/check_all.sh` but **not** in the CI matrix.
- `name: ${{ matrix.name }}` sets the displayed job name; `${{ matrix.preset }}` substitutes the preset name in commands.
- `actions/checkout@v4` fetches the repository.
- "Install toolchain" runs `apt-get update` and installs `ninja-build g++ clang`.
- "Configure" runs `cmake --preset <preset> -DOFDM_WARNINGS_AS_ERRORS=ON`, so warnings are fatal in every CI configuration.
- "Build" runs `cmake --build --preset <preset>` with Ninja.
- "Test" runs `ctest --preset <preset>`; a nonzero exit fails the job. Dependencies are fetched by CMake using the pinned URLs and SHA256 hashes in `cmake/Dependencies.cmake`.
