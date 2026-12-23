# 03 — A C++ Course Built Only from This Repository

This chapter teaches the modern C++ used in `ofdm-amc`. Each section gives: (a) a real excerpt with a `path:line` citation, (b) what it does / why it is written this way / what the alternative would be, (c) the common beginner mistake and how the compiler or a test reacts, and (d) a standalone example in `docs/learn/examples/`. Every example compiled with `-Wall -Wextra -Wconversion -Wsign-conversion` and zero warnings.

---

## 1. Headers vs sources, `#include`, `#pragma once`, and the one-definition rule (ODR)

A **header (`.hpp`)** contains declarations (what a function's signature is, what members a class has); a **source (`.cpp`)** contains definitions of function bodies. When `main.cpp` does `#include "something.hpp"`, the header's contents are copied where the `#include` appears.

```cpp
// include/ofdm/dsp/pocketfft_engine.hpp:1-14
#pragma once
...
std::unique_ptr<IFftEngine> makeFftEngine(std::size_t n, std::string_view backend = "pocketfft");
```

```cpp
// src/dsp/pocketfft_engine.cpp:39-43
std::unique_ptr<IFftEngine> makeFftEngine(std::size_t n, std::string_view backend) {
    if (n < 2) throw ConfigError("[DP1] FFT size must be >= 2");
    if (backend == "pocketfft") return std::make_unique<PocketFftEngine>(n);
    throw ConfigError("[DP1] unknown FFT back end '" + std::string(backend) + "'");
}
```

- `#pragma once` (non-standard but universally supported) prevents a header from being copied twice into one translation unit. The standard alternative is an include guard with `#ifndef`.
- **One-definition rule (ODR):** a non-`inline` function/variable is defined exactly once in the whole program, otherwise the linker reports `multiple definition`. Headers only declare; `.cpp` files define.
- **Why are some functions `inline` in headers?** For example `bitsPerSymbol` and the `Rng` constructor in `types.hpp:23-30` and `rng.hpp:27-31`. Their bodies live in the header; without `inline`, two `.cpp` files including the header would make the linker see two definitions. `inline` tells the linker these duplicate definitions are the same entity. `constexpr` functions are implicitly `inline`.
- **Common mistake:** putting a non-`inline` function body in a header. The first test/program where two translation units include it fails to link with `multiple definition`.
- **Why this way in this repo?** Small headers (`rng.hpp`, `conventions.hpp`) inline short functions to avoid call overhead for tiny operations, while factories (`loadConfig`, `makeFftEngine`, `samplePdp3gpp`, `derive`) live in `.cpp` to keep headers light.

> **C++ note — `std::unique_ptr`:** owns a heap object exclusively. Created with `std::make_unique<T>(...)`, it is not copyable, only movable, and deletes the object automatically when it goes out of scope. Example: `ex03_unique_ptr.cpp`.

---

## 2. Namespaces, nested namespaces, and the anonymous namespace

```cpp
// include/ofdm/core/conventions.hpp:6-16
namespace ofdm::conv {
inline constexpr int kCrcBits = 16;
...
}
```

```cpp
// src/channel/pdp.cpp:12-36
namespace ofdm {
namespace {
struct ProfileEntry { ... };
const std::vector<ProfileEntry>& profileTable() { ... }
}  // namespace
...
}  // namespace ofdm
```

- `namespace ofdm` keeps library symbols from colliding with system/other-library names. `namespace ofdm::conv` (C++17) is nested; inside it you write `noiseVarianceFromSnrDb`, not `conv::...`.
- An **anonymous namespace** (`namespace { ... }`) means **this file only**. `ProfileEntry` and `profileTable` must not be visible outside `pdp.cpp`; this is preferred over old-style `static`. The same pattern appears in `config.cpp:17-65`, `main.cpp:10-46`, `link_simulator.cpp:9-16`, and `pocketfft_engine.cpp:10-37`.
- **Common mistake:** forgetting `std::` or writing `using namespace std;` in a header. There is no `using namespace std;` anywhere in this repo; only `using json = nlohmann::json;` in a `.cpp` (`config.cpp:19`) or `using cf64 = ...` inside a namespace in a header.
- **Alternative:** putting everything in the global namespace. Names like `order`, `normal`, `bits` are too generic and would collide with `std` or libraries.

---

## 3. `using` type aliases

```cpp
// include/ofdm/core/types.hpp:11-14
using cf64 = std::complex<double>;
using CVec = std::vector<cf64>;
using RVec = std::vector<double>;
using Bits = std::vector<std::uint8_t>;
```

`using X = Y;` creates a shorter/clearer name and **is not a new type** (unlike `struct X`). Why `Bits` with `uint8_t` instead of `bool`? `std::vector<bool>` is an odd bit-packed specialisation whose elements are not addressable; convention C6 also says one bit is one byte (`0`/`1`). In `config.cpp:19`, `using json = nlohmann::json;` is pure convenience.

- **Common mistake:** thinking `using` creates a distinct type with its own constructors or overloads. It does not; the compiler sees `CVec` and `std::vector<cf64>` as the same type.
- **Examples:** all examples use `ofdm::CVec`, e.g. `ex04_fft8.cpp` and `ex06_pdp.cpp`.

---

## 4. `std::complex`, `std::vector`, `std::span`, `std::string` vs `std::string_view`

- `std::complex<double>`: section 1 of chapter `02`; example `ex01_complex.cpp`. Key point: `std::abs(z)` takes a square root, while `std::norm(z)` is squared magnitude and faster (`test_fft.cpp:38-42` sums energy with `std::norm`).
- `std::vector<T>`: dynamic, owning array. In `Workspace`, members of types `CVec`/`Bits`/`RVec` hold all buffers (`workspace.hpp:34-37`).
- `std::span<T>`: non-owning view with length. In `IFftEngine`, inputs/outputs are spans (`ifft_engine.hpp:17-18`) so nothing is copied and the engine is not tied to a particular container; you can pass a `vector`, a C array, or a `std::array`. `ex04_fft8.cpp` passes `CVec` containers directly. Standalone example: `ex02_span.cpp`.

```cpp
// include/ofdm/core/rng.hpp:17
void bits(std::span<std::uint8_t> out);              // uniform 0/1
```

`std::string` vs `std::string_view`:

```cpp
// include/ofdm/dsp/pocketfft_engine.hpp:12
std::unique_ptr<IFftEngine> makeFftEngine(std::size_t n, std::string_view backend = "pocketfft");
```

The `backend` parameter is read-only; `string_view` is a pointer+length to characters and constructs from a string literal without allocating, whereas `const std::string&` would construct a temporary `std::string` from the literal. However, if the underlying string dies, the view dangles. Places that store strings (such as `std::string profile` in `SimConfig`) must use `std::string`. Example: `ex13_string_view.cpp` (real output: all three calls print `1`).

- **Common `span` mistake:** returning a span into local data, or into a vector that is later resized. The comment at `workspace.hpp:13` warns: "Spans stay valid for the Workspace's lifetime" — i.e. until the Workspace is destroyed (moving a `Workspace` moves the vectors without reallocating their buffers). `test_workspace.cpp:28-55` tests this pointer stability.
- **Common `string_view` mistake:** `std::string_view sv = std::string("abc") + "d";` — the view points to a destroyed temporary (undefined behaviour).

---

## 5. `enum class` with explicit values

```cpp
// include/ofdm/core/types.hpp:16-19
enum class Modulation : int { QPSK = 4, QAM16 = 16, QAM64 = 64 };
inline constexpr int kNumModulations = 3;
```

Unlike a traditional `enum`, `enum class` does not implicitly convert to `int`, and its enumerators live in their own scope (`Modulation::QPSK`). The numeric value is deliberately the constellation size $M$, so `order(m)` is just `static_cast<int>(m)` (`types.hpp:21`) and `modulationIndex` comes from `bitsPerSymbol/2 - 1` (`:33`). The number of bits $\log_2 M$ is computed by a `switch` in `bitsPerSymbol` (`:23-30`); since all enum values are covered, the trailing `return 0;` only satisfies the compiler.

- **Why `enum class`?** It prevents accidental conversion between `Modulation::QPSK` and integers and avoids name collisions. The old `enum` alternative would leak `QPSK` into the surrounding namespace.
- **Common mistake:** `Modulation m = 4;` fails to compile; write `static_cast<Modulation>(4)` or `Modulation::QPSK`. In `config.cpp:56-63`, the numeric JSON value is mapped to the enum by `parseFixedModulation` because JSON input is numeric.
- **Example:** `ex14_enum.cpp` (output: `QPSK: order=4 bits/sym=2 index=0 order^2=16`, etc.).

---

## 6. `constexpr` and `noexcept`

```cpp
// include/ofdm/core/types.hpp:21-33
constexpr int order(Modulation m) noexcept { return static_cast<int>(m); }
constexpr int bitsPerSymbol(Modulation m) noexcept { ... }
constexpr int modulationIndex(Modulation m) noexcept { return bitsPerSymbol(m) / 2 - 1; }
```

- `constexpr` means "evaluable at compile time" (when inputs are constant). For example, `kNumModulations` is a compile-time constant and can size a `std::array` (`link_simulator.hpp:23`). `conventions.hpp` is full of `inline constexpr`.
- `noexcept` promises the compiler that the function will not throw. If an exception escapes a `noexcept` function, the program calls `std::terminate`. Why? Optimisation and simpler exception-safety guarantees — for example `Workspace(Workspace&&) noexcept = default` in `workspace.hpp:19` is needed so `std::vector` moves `Workspace` rather than copies it when growing. In `validate`, many functions are not `noexcept` because they throw `ConfigError`; `order` and the `size()` accessors are `noexcept`.
- **Common mistake:** adding `noexcept` to a function that throws → abrupt termination instead of catching `ConfigError` in a test.
- **Example:** `ex14_enum.cpp`.

---

## 7. `const`, `const` member functions, and why `Workspace` accessors do not work on a `const Workspace`

```cpp
// include/ofdm/core/workspace.hpp:22-32
std::span<std::uint8_t> txBits() noexcept { return txBits_; }
...
std::span<double> postSnr() noexcept { return postSnr_; }
```

These functions are not `const`-qualified: they require a non-const `Workspace` and return writable spans (to fill the buffers). If you had `const Workspace ws`, you could not call them; either the function must be `const` (returning `std::span<const T>`) or the object must be non-const. This is recorded as a fix in `docs/archive/phase1/PHASE1_DOCUMENTATION.md`. By contrast, in `FrameLayout`:

```cpp
// include/ofdm/phy/frame_layout.hpp:19-24
const std::vector<int>& logicalIndex() const noexcept { return logical_; }
```

`const` after the parentheses means the function does not modify the object and can be called on a `const FrameLayout`. Returning `const&` avoids a copy.

- **General `const` rule:** `const` before the type (or left of `*`) means the referenced data cannot be modified; `const` after the parameter list means the object itself is not modified. With `ConfigPtr = shared_ptr<const SimConfig>`, the `const` is on `SimConfig`: everyone only reads `cfg->...` (uncommenting `// cfg->ofdm.nFft = 512;` in `ex16_load_config.cpp` produces a compile error).
- **Common mistake:** thinking a `const` `Workspace` means "I cannot fill the buffer". The correct design is to keep the `Workspace` object non-const and pass spans to functions, as `Workspace` is designed.
- **Examples:** `ex15_workspace.cpp` and `ex16_load_config.cpp`.

---

## 8. `struct` with default member initialisers and classes with private members

```cpp
// include/ofdm/core/config.hpp:15-22
struct OfdmParams {
    int nFft = 256;
    int nActiveSubcarriers = 200;
    int nCp = 18;
    int nSymbolsPerFrame = 14;
    int pilotSpacing = 8;
    double subcarrierSpacingHz = 15000.0;
};
```

In C++, `struct` and `class` differ only in default access (`public` for struct, `private` for class). `struct OfdmParams` has all-public data and default member initialisers: `OfdmParams{}` constructs a valid object with the defaults (`ex08_derived.cpp` line `const ofdm::SimConfig cfg;` default-constructs all sections). `FrameLayout`, by contrast, has internal state and keeps it in `private` members (`frame_layout.hpp:31-34`) so users cannot tamper with the vectors and must use getters.

- **Why struct for data and class for entities?** `OfdmParams` is a plain data record; `FrameLayout` is an object with invariants (equal-length vectors, pre-built pilots) and private state.
- **Common mistake:** an `int x;` in a struct without `= ...` is left uninitialised; here every member has a default. `Derived d{};` in `config.cpp:369` also zero-initialises (aggregate initialisation).

---

## 9. Constructors and `explicit`

```cpp
// include/ofdm/phy/frame_layout.hpp:12
explicit FrameLayout(const OfdmParams& p);
// include/ofdm/core/workspace.hpp:16
explicit Workspace(const FrameLayout& layout);
// include/ofdm/link/feedback_channel.hpp:12
explicit FeedbackChannel(int delayFrames) : d_(delayFrames), q_(static_cast<std::size_t>(delayFrames), Modulation::QPSK) {}
```

`explicit` blocks implicit converting constructors. Without it, a function taking a `FrameLayout` could be called with an `OfdmParams` and the compiler would silently construct a `FrameLayout`. In `FeedbackChannel`, members are constructed in the **member initialiser list** (`d_`, `q_`) rather than the body; `q_` has no default constructor, so it must be initialised there.

- **Common mistake:** putting `explicit` on a single-argument constructor where you *want* an implicit conversion → call site error `no matching function`. Conversely, omitting `explicit` lets code compile but silently construct objects.
- **Examples:** `ex03_unique_ptr.cpp` (`explicit Square(double)`) and `ex15_workspace.cpp` (`Workspace{layout}`).

---

## 10. RAII and automatic destruction

**RAII** means "acquire a resource (memory, file, lock) in a constructor and release it in a destructor". In `ex03_unique_ptr.cpp`, `std::vector<std::unique_ptr<Shape>>` deletes both objects at the end of `main`. In this repo: `std::ifstream in(file)` in `loadConfig` (`config.cpp:68`) closes automatically at function exit; `FrameLayout`'s and `Workspace`'s vectors free themselves; `LinkSimulator` owns `Stages` and destroys all stage `unique_ptr`s when it is destroyed.

- **Alternative:** manual `new`/`delete`, which leaks on every early `return` or exception.
- **Common mistake:** writing `new` and forgetting `delete` on an exception path.

---

## 11. Copy vs move, `= delete`, and `= default`

```cpp
// include/ofdm/core/workspace.hpp:16-20
explicit Workspace(const FrameLayout& layout);
Workspace(const Workspace&) = delete;
Workspace& operator=(const Workspace&) = delete;
Workspace(Workspace&&) noexcept = default;
Workspace& operator=(Workspace&&) noexcept = default;
```

- `= delete` means "this operation is forbidden": copying a `Workspace` fails to compile. Why? Copying tens of kilobytes of buffers inside the simulation loop would be disastrous, and every copy would need its own buffer allocation; it is deliberately prevented.
- `= default` means "let the compiler generate it": move transfers the members (takes the `vector` pointers) and, being `noexcept`, enables `std::vector<Workspace>` to grow. `ex15_workspace.cpp` actually executes `Workspace moved = std::move(ws);` and verifies the `txGrid` pointer is unchanged (`pointer kept = yes`).
- `std::move` itself moves nothing; it casts to an rvalue reference so the move constructor is selected. `std::move(cfg)`, `std::move(stages)` in `link_simulator.cpp:18-19` do exactly that.
- **Common mistake:** `std::move` on a `const` object (does nothing; copies instead).
- **Example:** `ex15_workspace.cpp`.

---

## 12. Abstract interfaces: `virtual`, `= 0`, `override`, `final`, and virtual destructors

```cpp
// include/ofdm/dsp/ifft_engine.hpp:13-19
class IFftEngine {
public:
    virtual ~IFftEngine() = default;
    virtual std::size_t size() const noexcept = 0;
    virtual void forward(std::span<const cf64> in, std::span<cf64> out) const = 0;
    virtual void inverse(std::span<const cf64> in, std::span<cf64> out) const = 0;
};
```

```cpp
// src/dsp/pocketfft_engine.cpp:12-20
class PocketFftEngine final : public IFftEngine {
public:
    ...
    std::size_t size() const noexcept override { return n_; }
    void forward(std::span<const cf64> in, std::span<cf64> out) const override { run(in, out, true); }
```

- `virtual` means the call is dispatched according to the object's actual runtime type (dynamic dispatch); `= 0` makes the function pure virtual and the class abstract (you cannot instantiate `IFftEngine`). `override` tells the compiler this function must override a base virtual — a wrong signature (e.g. missing `const`) becomes an error instead of silently creating a new function. `final` forbids deriving from `PocketFftEngine`.
- **Why is a virtual destructor required?** When a derived object is deleted through `unique_ptr<IFftEngine>`, a non-virtual base destructor would run only the base destructor, leaking/undefined behaviour for derived members. `= default` in the base is enough because it is virtual and its call chains to derived destructors.
- **Common mistake:** forgetting `virtual` on the destructor, or writing `override` with a wrong signature. Typical error: `marked 'override', but does not override`.
- **Example:** `ex03_unique_ptr.cpp` has exactly this structure.

---

## 13. `std::unique_ptr` vs `std::shared_ptr<const T>`

```cpp
// include/ofdm/sim/link_simulator.hpp:21-32, 50-53
struct Stages {
    std::array<std::unique_ptr<IModulator>, kNumModulations> modulators;
    std::unique_ptr<IOfdmModulator> ofdmTx;
    ...
};
...
ConfigPtr cfg_;
Stages stages_;
```

```cpp
// include/ofdm/core/config.hpp:75-76
using ConfigPtr = std::shared_ptr<const SimConfig>;
```

- **Exclusive ownership of stages:** each stage (FFT, modulator, channel, ...) has one owner: `LinkSimulator`. So `unique_ptr` suffices, is fast, and has no reference-count overhead. In tests `makeStages()` builds a fresh bundle each time (`test_interfaces.cpp:103-117`).
- **Shared ownership of configuration:** `SimConfig` is small, immutable, and needed by many components (CLI, simulator, channel, policy); `shared_ptr<const SimConfig>` guarantees lifetime until the last consumer and `const` forbids modification. `configFromJson` creates it with `std::make_shared<const SimConfig>(std::move(c))` (`config.cpp:166`).
- **Why `unique_ptr<I...>` for stages rather than `shared_ptr`?** Ownership of a stage should not be shared; when needed, pass a reference or raw pointer (`IEqualizer&`). `shared_ptr` has atomic reference counting and can create ownership cycles (leaks).
- **Common mistake:** copying a `unique_ptr` (does not compile; use `std::move`), or keeping a raw `get()` pointer after the owner dies.
- **Examples:** `ex03_unique_ptr.cpp` and `ex16_load_config.cpp`.

---

## 14. Factory functions

```cpp
// include/ofdm/dsp/pocketfft_engine.hpp:11-12
/// Throws ConfigError if n < 2 or the back end is unknown.
std::unique_ptr<IFftEngine> makeFftEngine(std::size_t n, std::string_view backend = "pocketfft");
```

A factory returns a `unique_ptr` to the interface and hides which concrete type is chosen. `config.hpp:78-80` has configuration factories (`loadConfig`/`configFromJson`, plus `toJson`), and `pdp.hpp:15-16` has PDP factories.

- **Why?** Callers see only `IFftEngine`, so another implementation can be added later without touching callers. Returning `PocketFftEngine` directly would expose private members and the PocketFFT dependency in the header.
- **Alternative:** a public constructor plus a type enum. But then the header would depend on PocketFFT and so would every test.
- **Common mistake:** forgetting to check for `nullptr` (here it never returns null: either an object or an exception), or discarding a `unique_ptr` into a raw pointer.
- **Example:** `ex04_fft8.cpp`.

---

## 15. Dependency injection: `Stages` and `LinkSimulator`

```cpp
// src/sim/link_simulator.cpp:18-34
LinkSimulator::LinkSimulator(ConfigPtr cfg, Stages stages)
    : cfg_(std::move(cfg)), stages_(std::move(stages)) {
    if (!cfg_) throw std::invalid_argument("LinkSimulator: missing stage 'config'");
    for (int i = 0; i < kNumModulations; ++i) {
        if (!stages_.modulators[static_cast<std::size_t>(i)]) {
            throw std::invalid_argument("LinkSimulator: missing stage 'modulator[" + std::to_string(i) + "]'");
        }
    }
    requireStage(stages_.ofdmTx, "ofdmTx");
    ...
```

`LinkSimulator` does not construct any stage itself; it receives them from outside and only checks validity (non-null). `requireStage` is a **function template**:

```cpp
// src/sim/link_simulator.cpp:11-14
template <typename T>
void requireStage(const T& stage, const char* name) {
    if (!stage) throw std::invalid_argument(std::string("LinkSimulator: missing stage '") + name + "'");
}
```

`template <typename T>` instantiates the same body for any smart-pointer type (e.g. `unique_ptr<IChannel>` or `unique_ptr<IEqualizer>`), and `!stage` checks null on the `unique_ptr`. It is not used for `cfg` or the modulator array because those need different error messages.

- **Why DI?** Tests can stub every stage (`test_interfaces.cpp:39-117`) and construct the class without Phase 2/3 implementations; in Phase 2 algorithms can be swapped without touching `LinkSimulator`.
- **Alternative:** constructing components inside `LinkSimulator`, which would make testing impossible and hard-wire dependencies.
- **Common mistake:** forgetting to set a `Stages` member → exception naming that stage (`MissingStageThrows`).
- **Example:** `ex03_unique_ptr.cpp` plus tests `test_interfaces.cpp:119-186`.

---

## 16. Exceptions: `ConfigError` and `std::invalid_argument`

```cpp
// include/ofdm/core/types.hpp:48-52
/// Invalid configuration. Raised at start-up, never inside the frame loop.
struct ConfigError : std::runtime_error {
    using std::runtime_error::runtime_error;
};
```

- `ConfigError` inherits from `std::runtime_error` (which inherits from `std::exception`) and inherits the base constructors via `using`, so `throw ConfigError("...")` works directly.
- **Message convention:** the message must start with a rule ID, e.g. `"[V10] cyclic prefix too short: ..."`, so CLI tests can match `[V10]` by regex (`RunAndCheck`/`cli_reject_bad_cp`).
- **Separation:** a **configuration** error (bad user input) → `ConfigError`, caught in `main.cpp:81-84` and printed with exit code 1. A **programming/precondition** error (misusing the API, e.g. FFT size mismatch or null stage) → `std::invalid_argument`, not caught in `main` (program terminates) and caught by `EXPECT_THROW` in tests. Examples: `pocketfft_engine.cpp:24` (`FFT size mismatch`), `link_simulator.cpp:13,20,23`, `pdp.cpp:46` (`unknown 3GPP PDP`).
- **Why `ConfigError` only at start-up?** Inside the hot loop (thousands of frames), throwing/catching exceptions is slow and must not happen; all rules are checked in `validate` beforehand.
- **Common mistake:** wrapping the FFT loop in `catch (const std::exception&)` and hiding a size bug; or throwing a configuration error as `std::invalid_argument`, which `main` does not catch and which terminates with a signal instead of exit code 1.
- **Example:** `ex11_config_error.cpp` (real output: `rejected: [V10] cyclic prefix too short: N_CP = 18 < L - 1 = 19`, then `accepted with allow_isi: bad`).

---

## 17. `static_cast` and the `-Wconversion` / `-Wsign-conversion` warnings

```cpp
// src/phy/frame_layout.cpp:63-64
const double re = 1.0 - 2.0 * static_cast<double>(c[2 * idx]);
const double im = 1.0 - 2.0 * static_cast<double>(c[2 * idx + 1]);
```

`c[...]` has type `std::uint8_t` (unsigned); multiplying by `2.0` (double) requires converting `uint8_t → double`. `-Wconversion` warns about implicit conversions that might lose information. `static_cast<double>(...)` tells the compiler "I know what I am doing". `-Wsign-conversion` specifically catches signed/unsigned conversions, e.g. `std::uint8_t` to `int` or `size()` (`std::size_t`) to `int`.

Other examples: `static_cast<std::size_t>(layout.dataRePerFrame())` in `workspace.cpp:9`, `config.cpp:380-386` (deliberate `int` to `double`/`size_t`), and `static_cast<int>(std::ceil(...))` in `dataPositionsCount` (`config.cpp:51-54`).

- **Why these warnings?** They prevent classic bugs: turning `-1` into a huge unsigned value, or truncating a 64-bit `size_t` into an `int`. With `-Werror` these become errors (`CMakeLists.txt:21-33`).
- **Common mistake:** using a C-style `(int)x` to silence a warning, or scattering `static_cast` everywhere. `static_cast` makes conversion explicit and grep-able; if a conversion is truly unsafe, fix the logic.
- **Example:** an earlier version of `ex09_rng.cpp` had `same += (a[i] == b[i]) ? 1 : 0;`, which triggered `-Wsign-conversion` (`int` to `std::size_t`); rewriting it as `if (a[i] == b[i]) ++same;` fixed it — a real warning from this repo's own flags. `ex14_enum.cpp` also demonstrates `static_cast<int>`.

---

## 18. `std::lround`

```cpp
// include/ofdm/core/conventions.hpp:24-25
/// C9: round half away from zero.
inline long roundHalfAway(double x) { return std::lround(x); }
// src/channel/pdp.cpp:52
const int d = static_cast<int>(std::lround(tauS * fsHz));
```

`std::lround` returns `long` and rounds halfway cases away from zero (2.5→3, −2.5→−3). `std::round` follows the same rule but returns `double`; `lround` gives an integer. Convention C9 fixes this rule so converting nanosecond delays to sample indices is consistent and reproducible. Consequences for EPA: `30 ns * 3.84 MHz = 0.1152 → 0` and `190 ns → 0.7296 → 1`; for ETU: `200 ns → 0.768 → 1`, `230 ns → 0.8832 → 1`, `500 ns → 1.92 → 2` (full table in `02` section 9).

- **Common mistake:** using `static_cast<int>(x)`, which **truncates toward zero** instead of rounding (0.7296→0, merging taps incorrectly and breaking golden tests). `std::rint` also depends on the hardware rounding mode.
- **Example:** `ex18_map.cpp` uses `std::lround` when merging delays; real output: `d=0 P=0.984974`, `d=1 P=0.0104598`, `d=2 P=0.00456586`.

---

## 19. `<random>`: `mt19937_64`, `normal_distribution`, `seed_seq`, and evaluation order

```cpp
// include/ofdm/core/rng.hpp:13-45
class Rng {
public:
    Rng(std::uint64_t baseSeed, std::uint64_t streamId);
    ...
private:
    std::mt19937_64 eng_;
    std::normal_distribution<double> norm_{0.0, 1.0};
};
inline Rng::Rng(std::uint64_t baseSeed, std::uint64_t streamId) {
    std::seed_seq seq{static_cast<std::uint32_t>(baseSeed), static_cast<std::uint32_t>(baseSeed >> 32),
                      static_cast<std::uint32_t>(streamId), static_cast<std::uint32_t>(streamId >> 32)};
    eng_.seed(seq);
}
inline void Rng::addCawgn(std::span<cf64> x, double variance) {
    const double s = std::sqrt(variance / 2.0);
    for (auto& v : x) {
        const double re = norm_(eng_);
        const double im = norm_(eng_);
        v += cf64{s * re, s * im};
    }
}
```

- `std::mt19937_64`: Mersenne Twister engine with 64-bit output; deterministic, fast, and portable.
- `std::normal_distribution<double>`: normal distribution using an internal transform; the object is stateful (it may cache a number), and sampling advances the engine state.
- `std::seed_seq`: distributes several 32-bit words into the engine's initial state. The 64-bit `baseSeed` is split into two halves so all 64 bits matter. Why not `baseSeed + index`? See `02` section 12 and test `Rng.NoSeedPointCollision`.
- **Evaluation order:** separate statements for `re` and `im` are used because in an expression such as `cf64{norm_(eng_), norm_(eng_)}` the call order is not guaranteed and output would vary across compilers. This keeps RNG output bit-for-bit identical on GCC and Clang.
- **Common mistake:** `std::default_random_engine` (implementation-defined across libraries) or `std::random_device` (nondeterministic) → `Rng.Determinism` breaks. Another: passing `seed` as `int`, truncating the 64 bits.
- **Example:** `ex09_rng.cpp` (real output in `02` section 12).

---

## 20. Lambdas and range-for loops as used in the tests

```cpp
// tests/test_config.cpp:175
    [](const ::testing::TestParamInfo<RejectCase>& tc) { return tc.param.name; });
// tests/test_config.cpp:144-145
    for (const auto& [pointer, value] : GetParam().patches) {
        j[json::json_pointer(pointer)] = value;
    }
```

In `INSTANTIATE_TEST_SUITE_P`, the last argument is a lambda that tells GoogleTest how to name each parameterised test from `tc.param.name` (`V1_nfft`, `V2_odd`, ...). A lambda is an unnamed function defined in place; `[]` is the capture list (here it captures nothing). Range-for loops with `auto` also appear in `tests/test_rng.cpp:45-50` and `test_fft.cpp:38-42`. In `ex12_lambda.cpp`, lambdas with capture and `std::for_each` are practised.

- **Common mistake:** capturing everything by copy `[=]` or by reference `[&]` without thinking; a lambda that outlives its scope must not hold references to local variables (`std::for_each` is synchronous, but `std::thread` or callbacks are not).
- **Example:** `ex12_lambda.cpp` (output: `sorted: EPA ETU EVA EXP` and `names starting with E = 4`).

---

## 21. `std::map` for merging taps

```cpp
// src/channel/pdp.cpp:49-67
    std::map<int, double> merged;
    for (std::size_t i = 0; i < entry->delaysNs.size(); ++i) {
        const double tauS = entry->delaysNs[i] * 1e-9;
        const int d = static_cast<int>(std::lround(tauS * fsHz));
        merged[d] += std::pow(10.0, entry->powersDb[i] / 10.0);
    }
    double total = 0.0;
    for (const auto& [delay, power] : merged) { ... total += power; }
```

`std::map<int,double>` is a balanced search tree with unique, **sorted** keys. Advantage here: `merged[d] += ...` default-constructs zero if the key is absent and accumulates; because the map is sorted, `pdp.delays` comes out ascending without a separate sort. **Structured bindings** (`const auto& [delay, power]`) unpack the pair (C++17).

- **Alternative:** `std::unordered_map` is faster but unordered, so you would need to sort later. A `std::vector` plus sort also works but needs more code.
- **Common mistake:** using `merged[d]` in a separate read-only loop and accidentally inserting a wrong key; or calling `operator[]` on a `const` map (does not compile because `operator[]` may insert).
- **Example:** `ex18_map.cpp` (real output above).

---

## 22. `std::filesystem::path`

```cpp
// include/ofdm/core/config.hpp:78
ConfigPtr loadConfig(const std::filesystem::path& file);   // throws ConfigError
// src/core/config.cpp:67-79
ConfigPtr loadConfig(const std::filesystem::path& file) {
    std::ifstream in(file);
    if (!in) throw ConfigError("cannot open config file '" + file.string() + "'");
    json j;
    try { in >> j; }
    catch (const json::parse_error& e) { throw ConfigError("failed to parse config file '" + file.string() + "': " + e.what()); }
    catch (const json::exception& e) { throw ConfigError("failed to read config file '" + file.string() + "': " + e.what()); }
    return configFromJson(j);
}
```

`std::filesystem::path` stores paths independently of separators (`/` or `\`), constructs implicitly from `const char*` and `std::string`, and is accepted by `ifstream`. `file.string()` is used for error messages. In `main.cpp:73` the path comes from the CLI; in tests, `sourcePath` joins the `OFDM_SOURCE_DIR` string with a filename (`test_config.cpp:22`) because tests run from the build folder and need the absolute source path (provided by `target_compile_definitions` in `CMakeLists.txt:74-76`).

- **Common mistake:** building paths by concatenating strings (`dir + "/" + name`), which breaks on Windows/separators; or forgetting that a relative path is resolved against the **current working directory** (`cwd`), not the code location. That very issue caused the fix to `RunAndCheck.cmake` (errata E7).

---

## 23. nlohmann/json in `config.cpp`

```cpp
// src/core/config.cpp:19
using json = nlohmann::json;
// src/core/config.cpp:70-73
    json j;
    try {
        in >> j;
    } catch (const json::parse_error& e) {
```
```cpp
// src/core/config.cpp:39-42
template <typename T>
void readOpt(const json& obj, const char* key, T& out) {
    if (obj.contains(key)) out = obj.at(key).get<T>();
}
```
```cpp
// src/core/config.cpp:23-36
void checkKeys(const json& obj, const std::string& section, std::initializer_list<const char*> allowed) {
    for (auto it = obj.begin(); it != obj.end(); ++it) { ... if (!known) { ... throw ConfigError("unknown key '" + full + "'"); } }
}
```

- `json::parse`/`in >> j` reads a JSON document; malformed input throws `json::parse_error`, converted to `ConfigError` in `loadConfig`.
- `contains(key)` checks key presence; `at(key)` accesses with bounds checking (unlike `operator[]` on a const object, which does not compile); `get<T>()` converts to the requested type. If the JSON type does not match `T` (e.g. a string for `n_fft`), `json::type_error` is thrown and converted to `ConfigError` in `configFromJson` (`:162-164`; test `Config.TypeError`).
- `checkKeys` takes the allowed keys of each section as `std::initializer_list<const char*>` and rejects unknown keys **with the full section path** (`ofdm.n_cp_len`) — tests `Config.UnknownKey` and CLI `cli_reject_unknown_key`.
- `toJson` (`config.cpp:169-216`) does the reverse and is exercised by `Config.RoundTrip` (JSON → config → JSON).
- **Common mistake:** `obj[key]` on a `const json&` (compile error because it may insert); or calling `get<int>()` on a float/string, which throws a library exception that terminates `main` if uncaught.
- **Example:** `ex10_json.cpp` (real output: `profile = toy`, `n_fft = 64`, `step = 2.5`); and `ex11_config_error.cpp`, which uses `configFromJson`.

---

## 24. CLI11 in `main.cpp`

```cpp
// src/main.cpp:49-57
    CLI::App app{"OFDM adaptive-modulation link-level simulator"};
    std::string configPath;
    bool describe = false;
    bool validateOnly = false;

    app.add_option("--config", configPath, "Configuration file (JSON)")->required()->check(CLI::ExistingFile);
    auto* describeFlag = app.add_flag("--describe", describe, "Print the derived configuration");
    auto* validateFlag = app.add_flag("--validate-only", validateOnly, "Validate the configuration only");
    describeFlag->excludes(validateFlag);
```

```cpp
// src/main.cpp:59-70
    try {
        app.parse(argc, argv);
    } catch (const CLI::CallForHelp&) {
        std::cout << app.help();
        return 0;
    } catch (const CLI::CallForAllHelp&) {
        std::cout << app.help("", CLI::AppFormatMode::All);
        return 0;
    } catch (const CLI::ParseError& e) {
        std::cerr << "usage error: " << e.what() << '\n';
        return 2;
    }
```

- `add_option` adds an option that takes a value; `required()` makes it mandatory, `check(CLI::ExistingFile)` validates that the file exists (error "File does not exist"). `add_flag` adds a boolean switch.
- `->excludes(...)` forbids combining two flags. `--help` is provided automatically by CLI11 and handled via the `CallForHelp` exception. Any usage error (unknown option, missing file, missing required option) derives from `CLI::ParseError` and is printed with exit code 2; `main.cpp` returns exit code 1 for configuration errors after parsing (`:81-84`). CLI tests lock this distinction (exit 1 vs 2).
- **Common mistake:** forgetting `return 0` in the help handlers, or catching `CLI::ParseError` with `catch (...)` and turning exit code 2 into 1, breaking `cli_usage_*` tests.
- **Example:** `ex17_cli11.cpp` (compiled with `-Ibuild/release/_deps/cli11-src/include`); real output: `config=a.json describe=yes` with code 0.

---

## Summary table: concept → example → real source

| Concept | Compiled example | Real source in repo |
|---|---|---|
| `complex` | `ex01_complex.cpp` | `types.hpp:11`, `conventions.hpp` |
| `span` | `ex02_span.cpp` | `rng.hpp:17`, `ifft_engine.hpp:17-18` |
| `unique_ptr`/interface/RAII | `ex03_unique_ptr.cpp` | `ifft_engine.hpp:13-19`, `pocketfft_engine.cpp:12-43` |
| `span` over `vector` and `array` | `ex02_span.cpp` | `workspace.hpp:22-32` |
| `string_view` | `ex13_string_view.cpp` | `pocketfft_engine.hpp:12` |
| `enum class`/`constexpr`/`noexcept`/`static_cast` | `ex14_enum.cpp` | `types.hpp:17-33` |
| `Workspace`/move/const | `ex15_workspace.cpp` | `workspace.hpp:14-38`, `workspace.cpp:8-27` |
| `shared_ptr<const>`/filesystem | `ex16_load_config.cpp` | `config.hpp:76-78`, `config.cpp:67-79` |
| `<random>`/`seed_seq` | `ex09_rng.cpp` | `rng.hpp:13-45` |
| lambda/`sort`/range-for | `ex12_lambda.cpp` | `test_config.cpp:144-145, 174-175` |
| `std::map` + structured binding | `ex18_map.cpp` | `src/channel/pdp.cpp:49-67` |
| `nlohmann::json` | `ex10_json.cpp` | `src/core/config.cpp:19-65, 81-167` |
| `CLI11` | `ex17_cli11.cpp` | `src/main.cpp:48-85` |
| `ConfigError` exception | `ex11_config_error.cpp` | `types.hpp:48-52`, `main.cpp:81-84` |
| `std::lround` | `ex18_map.cpp` | `conventions.hpp:24-25`, `pdp.cpp:52` |
