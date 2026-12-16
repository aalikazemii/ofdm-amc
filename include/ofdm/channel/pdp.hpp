// Power-delay profiles and Doppler correlation. Spec: [CH-1], [CH-2].
#pragma once
#include <string>
#include <vector>

namespace ofdm {

/// Sample-spaced PDP: ascending integer delays d_l, powers P_l with sum 1.
struct PowerDelayProfile {
    std::vector<int> delays;
    std::vector<double> powers;
    int maxDelay() const { return delays.empty() ? 0 : delays.back(); }
};

PowerDelayProfile samplePdp3gpp(const std::string& name, double fsHz);   // EPA | EVA | ETU
PowerDelayProfile exponentialPdp(int nTaps, double decaySamples);
double besselJ0(double x);                                               // portable J0
double rhoFromDoppler(double dopplerHz, double tFrameS);                 // J0(2 pi fD T)

}  // namespace ofdm
