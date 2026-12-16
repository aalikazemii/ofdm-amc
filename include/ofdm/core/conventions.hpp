// Normative numerical conventions. Spec: C2, C3, C4, C7, C9 and [SNR-1].
#pragma once
#include <cmath>
#include <cstddef>

namespace ofdm::conv {

inline constexpr int kCrcBits = 16;              // C7: CRC-16/CCITT-FALSE
inline constexpr unsigned kCrcPoly = 0x1021u;
inline constexpr unsigned kCrcInit = 0xFFFFu;
inline constexpr unsigned kCrcCheck = 0x29B1u;   // CRC of ASCII "123456789"

/// [SNR-1] sigma^2 = 10^(-SNR_dB/10): unit-energy symbols, unitary DFT.
inline double noiseVarianceFromSnrDb(double snrDb) { return std::pow(10.0, -snrDb / 10.0); }
inline double dbToLin(double db) { return std::pow(10.0, db / 10.0); }
inline double linToDb(double x) { return 10.0 * std::log10(x); }

/// C2: 1/sqrt(N), applied in BOTH transform directions.
inline double unitaryScale(std::size_t n) { return 1.0 / std::sqrt(static_cast<double>(n)); }

/// C4: unnormalised square-QAM energy E0 = 2(M-1)/3.
inline double qamEnergy(int M) { return 2.0 * (M - 1) / 3.0; }

/// C9: round half away from zero.
inline long roundHalfAway(double x) { return std::lround(x); }

}  // namespace ofdm::conv
