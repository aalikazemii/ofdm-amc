// Power-delay profiles, portable J0 and Doppler correlation. Spec: [CH-1], [CH-2].
#include "ofdm/channel/pdp.hpp"

#include <cmath>
#include <cstddef>
#include <map>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace ofdm {
namespace {

struct ProfileEntry {
    const char* name;
    std::vector<double> delaysNs;
    std::vector<double> powersDb;
};

const std::vector<ProfileEntry>& profileTable() {
    static const std::vector<ProfileEntry> table = {
        {"EPA",
         {0.0, 30.0, 70.0, 90.0, 110.0, 190.0, 410.0},
         {0.0, -1.0, -2.0, -3.0, -8.0, -17.2, -20.8}},
        {"EVA",
         {0.0, 30.0, 150.0, 310.0, 370.0, 710.0, 1090.0, 1730.0, 2510.0},
         {0.0, -1.5, -1.4, -3.6, -0.6, -9.1, -7.0, -12.0, -16.9}},
        {"ETU",
         {0.0, 50.0, 120.0, 200.0, 230.0, 500.0, 1600.0, 2300.0, 5000.0},
         {-1.0, -1.0, -1.0, 0.0, 0.0, 0.0, -3.0, -5.0, -7.0}},
    };
    return table;
}

}  // namespace

PowerDelayProfile samplePdp3gpp(const std::string& name, double fsHz) {
    const ProfileEntry* entry = nullptr;
    for (const auto& candidate : profileTable()) {
        if (name == candidate.name) {
            entry = &candidate;
            break;
        }
    }
    if (entry == nullptr) throw std::invalid_argument("unknown 3GPP PDP '" + name + "'");

    // [CH-1] d = lround(tau * F_s), merge co-located taps, normalise to sum 1.
    std::map<int, double> merged;
    for (std::size_t i = 0; i < entry->delaysNs.size(); ++i) {
        const double tauS = entry->delaysNs[i] * 1e-9;
        const int d = static_cast<int>(std::lround(tauS * fsHz));
        merged[d] += std::pow(10.0, entry->powersDb[i] / 10.0);
    }

    double total = 0.0;
    for (const auto& [delay, power] : merged) {
        (void)delay;
        total += power;
    }

    PowerDelayProfile pdp;
    pdp.delays.reserve(merged.size());
    pdp.powers.reserve(merged.size());
    for (const auto& [delay, power] : merged) {
        pdp.delays.push_back(delay);
        pdp.powers.push_back(power / total);
    }
    return pdp;
}

PowerDelayProfile exponentialPdp(int nTaps, double decaySamples) {
    PowerDelayProfile pdp;
    if (nTaps < 1) return pdp;
    double total = 0.0;
    for (int l = 0; l < nTaps; ++l) {
        const double power = std::exp(-static_cast<double>(l) / decaySamples);
        pdp.delays.push_back(l);
        pdp.powers.push_back(power);
        total += power;
    }
    for (auto& power : pdp.powers) power /= total;
    return pdp;
}

double besselJ0(double x) {
    // J0(x) = (1/pi) * integral_0^pi cos(x sin th) d th, midpoint rule.
    // The integrand is 2*pi-periodic and smooth, so the rule converges spectrally.
    const int n = 32 + static_cast<int>(std::ceil(std::abs(x)));
    double acc = 0.0;
    for (int i = 0; i < n; ++i) {
        const double th = (static_cast<double>(i) + 0.5) * std::numbers::pi / static_cast<double>(n);
        acc += std::cos(x * std::sin(th));
    }
    return acc / static_cast<double>(n);
}

double rhoFromDoppler(double dopplerHz, double tFrameS) {
    return besselJ0(2.0 * std::numbers::pi * dopplerHz * tFrameS);
}

}  // namespace ofdm
