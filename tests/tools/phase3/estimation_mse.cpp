// Mean squared error of the LS channel estimate over complete QPSK transmissions.
// Activity 3.4 (DP3): one row per profile, pilot spacing and SNR.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <iostream>
#include <string>
#include <vector>

#include "ofdm/channel/pdp.hpp"
#include "ofdm/channel/tdl_channel.hpp"
#include "ofdm/core/config.hpp"
#include "ofdm/core/conventions.hpp"
#include "ofdm/core/rng.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/core/workspace.hpp"
#include "ofdm/phy/bit_source.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/phy/ofdm_demodulator.hpp"
#include "ofdm/phy/ofdm_modulator.hpp"
#include "ofdm/phy/qam_modulator.hpp"
#include "ofdm/rx/ls_pilot_estimator.hpp"

int main() {
    try {
        struct Case {
            const char* profile;
            int pilotSpacing;
        };
        constexpr Case kCases[] = {{"EPA", 8}, {"EVA", 8}, {"EVA", 4}};
        constexpr int kSnrDb[] = {0, 10, 20, 30, 40};
        constexpr int kFrames = 5000;
        constexpr double kFsHz = 3.84e6;
        int row = 0;

        std::printf("profile,pilot_spacing,snr_db,frames,mse\n");
        for (const Case& c : kCases) {
            for (const int snrDb : kSnrDb) {
                ofdm::OfdmParams params;
                params.pilotSpacing = c.pilotSpacing;
                const ofdm::FrameLayout layout(params);
                const ofdm::PowerDelayProfile pdp = ofdm::samplePdp3gpp(c.profile, kFsHz);
                ofdm::TdlChannel channel(pdp, 0.0);
                ofdm::Rng rng(20261227, static_cast<std::uint64_t>(row));
                ++row;

                ofdm::PacketParams packet;
                ofdm::BitSource source(packet);
                ofdm::QamModulator modulator(ofdm::Modulation::QPSK);
                ofdm::OfdmModulator ofdmTx(layout);
                ofdm::OfdmDemodulator ofdmRx(layout);
                ofdm::LsPilotEstimator estimator(layout);
                ofdm::Workspace ws(layout);
                const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
                const auto frameBits = dataCount * 2u;
                const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
                const auto nFft = static_cast<std::size_t>(layout.nFft());
                const auto nActive = static_cast<std::size_t>(layout.nActive());
                const auto& activeBins = layout.activeBins();
                const auto& dataPositions = layout.dataPositions();
                std::vector<ofdm::cf64> response(nFft);
                const double noiseVariance =
                    ofdm::conv::noiseVarianceFromSnrDb(static_cast<double>(snrDb));

                double sum = 0.0;
                for (int frame = 0; frame < kFrames; ++frame) {
                    channel.advanceFrame(rng);
                    const std::span<std::uint8_t> txBits = ws.txBits().first(frameBits);
                    const std::span<ofdm::cf64> dataSymbols = ws.dataSymbols().first(dataCount);
                    source.fillFrame(rng, txBits);
                    modulator.map(txBits, dataSymbols);
                    ofdmTx.buildGrid(dataSymbols, ws.txGrid());
                    ofdmTx.modulate(ws.txGrid(), ws.txTime());
                    channel.apply(ws.txTime(), ws.rxTime());
                    rng.addCawgn(ws.rxTime(), noiseVariance);
                    ofdmRx.demodulate(ws.rxTime(), ws.rxGrid());
                    estimator.estimate(ws.rxGrid(), ws.channelEstimate());
                    channel.frequencyResponse(response);

                    const std::span<const ofdm::cf64> hEst = ws.channelEstimate();
                    for (std::size_t m = 0; m < nSymbols; ++m) {
                        const std::size_t hRow = m * nActive;
                        for (const int a : dataPositions) {
                            const std::size_t index = static_cast<std::size_t>(a);
                            const ofdm::cf64 expected =
                                response[static_cast<std::size_t>(activeBins[index])];
                            sum += std::norm(hEst[hRow + index] - expected);
                        }
                    }
                }
                const auto terms = static_cast<double>(kFrames) *
                                   static_cast<double>(nSymbols * dataPositions.size());
                std::printf("%s,%d,%d,%d,%.17g\n", c.profile, c.pilotSpacing, snrDb, kFrames,
                            sum / terms);
            }
        }
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 2;
    }
}
