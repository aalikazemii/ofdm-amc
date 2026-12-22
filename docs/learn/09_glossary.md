# 09 — Glossary

Alphabetical reference. Each entry gives a one-line definition and the chapter(s) where the term is explained in context. Symbols are listed first by their spoken name.

## Symbols

| Symbol | One-line definition | Chapter |
|---|---|---|
| $b$ | FFT bin index of logical subcarrier $\ell$: $b=(\ell\bmod N+N)\bmod N$, always in $[0,N)$ | 02, 04 |
| $d_{\max}$ ($L-1$) | Largest channel tap delay expressed in whole samples; the shortest CP that avoids ISI | 02, 04 |
| $D_f$ | Pilot spacing in active-position index: pilot positions are $0, D_f, 2D_f,\ldots$ | 02 |
| $\Delta f$ | Subcarrier spacing in Hz (15000 Hz in both shipped configs) | 02 |
| $E_b/N_0$ | Energy per information bit divided by noise power spectral density | 02 |
| $E_s/N_0$ | Energy per data symbol divided by $N_0$; this is what the config's `snr_db` means | 02 |
| $F_s$ | Sampling rate, $F_s = N\Delta f$ (3.84 MHz default, 0.96 MHz demo) | 02 |
| $J_0(\cdot)$ | Zero-order Bessel function of the first kind; used as $J_0(2\pi f_D T_{frame})$ | 02, 04 |
| $K$ | Number of active subcarriers (200 default, 52 demo) | 02 |
| $\ell$ | Logical subcarrier index: $-K/2,\ldots,-1,1,\ldots,K/2$, with 0 (DC) omitted | 02, 04 |
| $M$ | Constellation size / modulation order: 4 (QPSK), 16 (16-QAM), 64 (64-QAM) | 02, 03 |
| $N$ | FFT size in samples per useful OFDM symbol (256 default, 64 demo) | 02 |
| $N_{CP}$ | Cyclic-prefix length in samples (18 default, 16 demo) | 02 |
| $N_{sym}$ | OFDM symbols per frame (14 in both shipped configs) | 02 |
| $P_l$ | Linear power of PDP tap $l$; all $P_l$ sum to 1 | 02 |
| $\rho$ | Normalised frame-to-frame temporal correlation of the channel, $J_0(2\pi f_D T_{frame})$ | 02 |
| $\sigma^2$ | Variance of the complex noise sample $w\sim\mathcal{CN}(0,\sigma^2)$, equal to $10^{-\text{SNR}_{dB}/10}$ | 02 |
| $\tau$ | Continuous tap delay (in ns in the 3GPP tables) before sampling to an integer delay | 02 |
| $T_{frame}$ | Frame duration $N_{sym}(N+N_{CP})T_s$ | 02 |
| $T_s$ | Sample period $1/F_s$ | 02 |
| $T_{symbol}$, $T_u$, $T_{CP}$ | Symbol duration $(N+N_{CP})T_s$, useful part $NT_s$, cyclic prefix $N_{CP}T_s$ | 02 |
| $\eta$ | Efficiency: $(n_{data}/K)\cdot(N/(N+N_{CP}))$ | 02 |
| $|x|^2$ | Instantaneous power of complex baseband sample $x$ (`std::norm(x)`) | 02, 03 |

## A–Z

| Term | One-line definition | Chapter |
|---|---|---|
| 16-QAM | Square QAM with 16 points, 4 bits/symbol, indices 1 in `Stages` | 02, 04 |
| 64-QAM | Square QAM with 64 points, 6 bits/symbol, index 2 | 02, 04 |
| AddressSanitizer (ASan) | Compiler-instrumented runtime checker for out-of-bounds, use-after-free, double free, and leaks | 06 |
| Anonymous namespace | `namespace { ... }` giving internal linkage: names visible only in that `.cpp` file | 03 |
| AR(1) | First-order autoregressive process with correlation $\rho$ between consecutive frames; the planned fade model (Phase 2) | 04 |
| `ASSERT_*` | GoogleTest assertion that stops the current test function on failure | 07 |
| AWGN | Additive white Gaussian noise; channel noise added independently per sample | 01, 02 |
| Baseband | Complex low-pass representation of a signal; here the complex vector of subcarrier symbols or time samples | 02 |
| BER | Bit error rate: bit errors divided by compared bits | 01 |
| Bessel function $J_0$ | Function $\frac1\pi\int_0^\pi\cos(x\sin\theta)\,d\theta$; computed here by the midpoint rule | 02, 04 |
| CAWGN | Circularly symmetric complex AWGN; real and imaginary parts independent with variance $\sigma^2/2$ each | 02 |
| CI | Continuous integration; here GitHub Actions running three matrix presets | 06 |
| CLI11 | Header-only C++ command-line parser used by `ofdm_sim` | 03, 04 |
| CMake | Build-system generator that writes Ninja files from `CMakeLists.txt` and presets | 05 |
| `CMakePresets.json` | Declarative configure/build/test presets (debug, release, asan, clang-release, clang-asan) | 05 |
| `CMAKE_BUILD_TYPE` | Cache variable selecting Debug or Release flags | 05, 06 |
| `compile_commands.json` | Generated JSON database with the exact compiler command for every translation unit | 06, 08 |
| Comb pilots | Pilots placed at every $D_f$-th active-grid position, interleaved with data | 02, 04 |
| `ConfigError` | Exception for invalid configuration; message starts with `[Vn]` (or `[DP1]`); caught by `main` → exit 1 | 03, 04 |
| `constexpr` | Tells the compiler a value/function can be evaluated at compile time | 03 |
| Core/`core` | Module with shared types, conventions, RNG, config and workspace | 01, 04 |
| CQI | Channel-quality indicator; planned effective SNR for link adaptation (Phase 3) | 04 |
| CRC-16/CCITT-FALSE | 16-bit CRC with polynomial `0x1021`, init `0xFFFF`, check value `0x29B1` on `"123456789"` | 02, 04 |
| CTest | CMake's test runner; executes the 77 registered tests | 05, 07 |
| Cyclic prefix (CP) | Copy of a symbol's last $N_{CP}$ samples prepended to the symbol so the channel acts circularly | 02 |
| `= default` | Ask the compiler to generate a special member function | 03 |
| `= delete` | Forbid a special member function (e.g. copy of `Workspace`) | 03 |
| Debug | Build type with `-g`, no optimisation, assertions active | 05, 06 |
| Dependency injection (DI) | Supplying an object's collaborators from outside (`LinkSimulator(ConfigPtr, Stages)`) | 03, 04 |
| DFT | Discrete Fourier transform; here the unitary forward transform with $1/\sqrt N$ | 02 |
| Doppler | Frame-to-frame channel time variation; enters as $f_D$ in $J_0(2\pi f_D T_{frame})$ | 02 |
| DP1 / DP2 | Design-freeze decisions: DP1 = PocketFFT backend + JSON config; DP2 = frozen interfaces | 01, 04 |
| `enum class` | Scoped enumeration; no implicit conversion to `int` | 03 |
| `EXPECT_*` | GoogleTest non-fatal assertion; the test continues | 07 |
| `explicit` | Blocks implicit conversions through a one-argument constructor | 03 |
| Factory function | Function returning an interface-owned object (`makeFftEngine`, `loadConfig`) | 03, 04 |
| Feedback channel | Delayed, error-free channel carrying past modulation decisions; implemented as a queue seeded with QPSK | 04 |
| FetchContent | CMake module that downloads/extracts pinned dependencies during configure | 05 |
| FFT | Fast Fourier transform algorithm used by PocketFFT to evaluate the DFT in $O(N\log N)$ | 02, 04 |
| `final` | Forbids further inheritance/overriding of a class or virtual function | 03 |
| Frame | One block of $N_{sym}$ OFDM symbols; the simulation granularity | 01, 02 |
| GoogleTest | The C++ unit-test framework used in `tests/` | 07 |
| Goodput | Successfully delivered payload bits per second; peak goodput assumes all packets correct | 02 |
| Guard band | Inactive FFT bins between the active edge and DC where the signal is zero | 02, 04 |
| Header (`.hpp`) | File with declarations included into translation units | 03 |
| `inline` | Allows a function to be defined in a header without violating the one-definition rule | 03 |
| Interface (abstract class) | Class with pure virtual functions that cannot be instantiated (`IFftEngine`, `IChannel`, ...) | 03, 04 |
| `INTERFACE` target | CMake target with usage requirements only (no sources), e.g. `ofdm_warnings`, `pocketfft` | 05 |
| `lround` | `std::lround`: round to nearest integer, halfway cases away from zero (convention C9) | 02, 03 |
| LFSR | Linear feedback shift register generating PN9: $s[i+9]=s[i+5]\oplus s[i]$ | 02, 04 |
| Linear convolution | $y[n]=\sum h_l x[n-l]$ with zero outside the block; becomes circular for the $N$ useful samples when the CP is long enough | 02 |
| Link adaptation | Selecting the modulation per frame from channel quality; Phase 3 policy | 01, 04 |
| `LinkMetrics` | Header-only accumulator of frames, bit/packet errors, packets, goodput | 04 |
| m-sequence | Maximal-length binary sequence from a primitive LFSR polynomial; PN9 has period $2^9-1=511$ | 02 |
| Midpoint rule | Numerical integration rule $\frac1n\sum f((i+\tfrac12)h)$ used to compute $J_0$ | 02 |
| `mt19937_64` | Standard 64-bit Mersenne Twister random engine used in `Rng` | 03 |
| `nlohmann::json` | Header-only JSON library used for config parsing and serialisation | 03, 04 |
| Ninja | Fast lower-level build tool driven by `build.ninja` generated by CMake | 05, 06 |
| `noexcept` | Promises a function does not throw; an escaping exception calls `std::terminate` | 03 |
| Null bin | FFT bin with no active subcarrier (DC and guard bins), used to estimate noise variance | 02, 04 |
| Nyquist condition (for pilots) | Rule V11: $D_f\cdot(d_{\max}+1)\le N$ so the frequency response can be reconstructed from pilots | 02 |
| Object file | Compiled translation unit (`.o`) before linking | 06 |
| ODR (one-definition rule) | Non-inline functions/variables must be defined exactly once in a program | 03 |
| OFDM symbol | $N$ useful samples (unitary IFFT output) plus $N_{CP}$ cyclic-prefix samples | 02 |
| `override` | Verifies a virtual function overrides a base-class virtual | 03 |
| Packet | Payload (`payload_bits_per_packet`, default 1024 bits) plus 16-bit CRC = 1040 bits | 02 |
| Parseval's theorem | Unitary DFT preserves energy: $\sum|X[k]|^2=\sum|x[n]|^2$ | 02 |
| PDP | Power-delay profile: sample delays $d_l$ and normalised powers $P_l$ | 02, 04 |
| PER | Packet error rate: packet errors divided by packets | 07 |
| Pilot | Known reference symbol on every $D_f$-th active position; unit-energy QPSK from PN9 | 02, 04 |
| PocketFFT | Header-only BSD FFT library fetched and pinned; used in `pocketfft_engine.cpp` | 05, 06 |
| PN9 | Pseudo-noise sequence of period 511 from a 9-stage LFSR; generates pilots | 02, 04 |
| Preset | Named CMake configuration (configure/build/test) stored in `CMakePresets.json` | 05 |
| `private`/`public` | Access specifiers: hidden implementation vs visible interface | 03 |
| Pure virtual (`= 0`) | Declares a virtual function with no base implementation, making the class abstract | 03 |
| QPSK | Quadrature phase-shift keying, 4 points, 2 bits/symbol; pilots reuse its unit-power points | 02 |
| RAII | Resource acquisition is initialisation: constructor acquires, destructor releases | 03 |
| Release | Build type with `-O3 -DNDEBUG` | 05, 06 |
| `std::seed_seq` | Standard seeding utility mixing several 32-bit words into an engine's state | 02, 03 |
| `std::shared_ptr<const T>` | Shared-ownership smart pointer; `ConfigPtr = shared_ptr<const SimConfig>` is immutable | 03, 04 |
| `std::span` | Non-owning view of a contiguous sequence (pointer + length) | 03 |
| Spectral efficiency (SE) | Goodput divided by occupied bandwidth $K\Delta f$ | 02 |
| Static library | Archive of object files (`libofdm_core.a`) linked into executables | 06 |
| `static_cast<T>(x)` | Explicit, checked-at-compile-time conversion; also silences conversion warnings deliberately | 03 |
| Subcarrier | One active frequency bin carrying a QAM symbol or pilot | 02 |
| `SYSTEM` include | Marks a dependency's include directory as system headers, suppressing its warnings | 05 |
| Template | Code parameterised by a type or value, e.g. `readOpt<T>`, `requireStage<T>`, `std::span<T>` | 03 |
| Tolerance | Allowed numeric error in a test assertion (`EXPECT_NEAR`, relative `1e-12`, ...) | 07 |
| Translation unit | One `.cpp` file plus everything it includes, compiled as a unit | 03, 06 |
| UBSan | UndefinedBehaviorSanitizer; reports signed overflow etc.; use `UBSAN_OPTIONS=halt_on_error=1` to fail the run | 06 |
| `unique_ptr` | Exclusive-ownership smart pointer; moves only, deletes its object automatically | 03, 04 |
| Unitary DFT | Symmetric transform with factor $1/\sqrt N$ in both forward and inverse directions (C2) | 02 |
| V1–V14 | Validation rules in `validate()`; each rejects a specific invalid config with a `[Vn]` message | 02, 04, 07 |
| `virtual` destructor | Destructor declared virtual so deleting through a base pointer destroys the derived object | 03 |
| `-Wconversion` | GCC/Clang warning about implicit conversions that may change value | 06 |
| `-Werror` | Makes every warning an error | 06 |
| `-Wnon-virtual-dtor` | Warns when a polymorphic class has an accessible non-virtual destructor | 06 |
| `-Wpedantic` | Warns about non-standard extensions | 06 |
| `-Wshadow` | Warns when a declaration hides an outer one | 06 |
| `-Wsign-conversion` | Warns about implicit conversions that may change signedness | 06 |
| `-Wall`, `-Wextra` | Broad sets of common and extra warnings | 06 |
| Workspace | Pre-allocated set of bit, complex and real buffers for one frame; move-only | 03, 04 |
| WBS | Work-breakdown structure numbering in the Phase 2/3 plan (e.g. 2.7 `runPoint`) | 01, 04 |
| Zero-forcing (ZF) | Equaliser dividing the received symbol by the channel estimate, with a floor to avoid divide-by-zero | 04 |
