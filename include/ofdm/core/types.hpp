// Basic types shared by every module. Spec: conventions C1, C6.
#pragma once
#include <complex>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace ofdm {

using cf64 = std::complex<double>;
using CVec = std::vector<cf64>;
using RVec = std::vector<double>;
using Bits = std::vector<std::uint8_t>;  // one bit per byte, values 0/1

/// Constellations of the MVP. The enumerator value is the constellation size M.
enum class Modulation : int { QPSK = 4, QAM16 = 16, QAM64 = 64 };

inline constexpr int kNumModulations = 3;

constexpr int order(Modulation m) noexcept { return static_cast<int>(m); }

constexpr int bitsPerSymbol(Modulation m) noexcept {
    switch (m) {
        case Modulation::QPSK: return 2;
        case Modulation::QAM16: return 4;
        case Modulation::QAM64: return 6;
    }
    return 0;
}

/// 0, 1, 2 for QPSK, 16-QAM, 64-QAM (index into per-modulation arrays).
constexpr int modulationIndex(Modulation m) noexcept { return bitsPerSymbol(m) / 2 - 1; }

constexpr Modulation modulationFromIndex(int i) noexcept {
    return i <= 0 ? Modulation::QPSK : (i == 1 ? Modulation::QAM16 : Modulation::QAM64);
}

inline std::string toString(Modulation m) {
    switch (m) {
        case Modulation::QPSK: return "QPSK";
        case Modulation::QAM16: return "16-QAM";
        case Modulation::QAM64: return "64-QAM";
    }
    return "?";
}

/// Invalid configuration. Raised at start-up, never inside the frame loop.
/// The message starts with the rule ID, e.g. "[V10] ...".
struct ConfigError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

}  // namespace ofdm
