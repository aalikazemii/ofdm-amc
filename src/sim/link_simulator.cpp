// LinkSimulator dependency-injection constructor and main SNR-point loop. Spec: section 6.7, [MC-1], [LA-5].
#include "ofdm/sim/link_simulator.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "ofdm/core/conventions.hpp"
#include "ofdm/core/workspace.hpp"
#include "ofdm/link/feedback_channel.hpp"
#include "ofdm/phy/bit_source.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/phy/ofdm_demodulator.hpp"

namespace ofdm {
namespace {

template <typename T>
void requireStage(const T& stage, const char* name) {
    if (!stage) throw std::invalid_argument(std::string("LinkSimulator: missing stage '") + name + "'");
}

}  // namespace

LinkSimulator::LinkSimulator(ConfigPtr cfg, Stages stages)
    : cfg_(std::move(cfg)), stages_(std::move(stages)) {
    if (!cfg_) throw std::invalid_argument("LinkSimulator: missing stage 'config'");
    for (int i = 0; i < kNumModulations; ++i) {
        if (!stages_.modulators[static_cast<std::size_t>(i)]) {
            throw std::invalid_argument("LinkSimulator: missing stage 'modulator[" + std::to_string(i) + "]'");
        }
    }
    requireStage(stages_.ofdmTx, "ofdmTx");
    requireStage(stages_.ofdmRx, "ofdmRx");
    requireStage(stages_.channel, "channel");
    requireStage(stages_.estimator, "estimator");
    requireStage(stages_.noiseEstimator, "noiseEstimator");
    requireStage(stages_.equalizer, "equalizer");
    requireStage(stages_.cqi, "cqi");
    requireStage(stages_.policy, "policy");
}

PointResult LinkSimulator::runPoint(double snrDb, std::uint64_t pointIndex) {
    const SimConfig& cfg = *cfg_;
    const bool fixedPolicy = cfg.la.policy == "fixed";
    const bool genie = !fixedPolicy && cfg.la.feedbackDelayFrames == 0;

    const double sigma2 = conv::noiseVarianceFromSnrDb(snrDb);
    const FrameLayout layout(cfg.ofdm);
    Workspace ws(layout);
    const BitSource source(cfg.packet);
    const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
    const auto& dataPositions = layout.dataPositions();
    const auto& activeBins = layout.activeBins();
    CVec yData(dataCount, cf64{0.0, 0.0});
    CVec hData(dataCount, cf64{0.0, 0.0});
    CVec channelResponse(static_cast<std::size_t>(layout.nFft()), cf64{0.0, 0.0});
    std::vector<double> geniePostSnr(dataPositions.size(), 0.0);
    Rng rng(cfg.seed, pointIndex);

    stages_.policy->reset();
    std::unique_ptr<FeedbackChannel> feedback;
    if (!fixedPolicy && !genie) {
        feedback = std::make_unique<FeedbackChannel>(cfg.la.feedbackDelayFrames - 1);
    }

    Modulation currentModulation = fixedPolicy ? cfg.la.fixedModulation : Modulation::QPSK;
    const auto nActive = static_cast<std::size_t>(layout.nActive());
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());

    PointResult result;
    result.snrDb = snrDb;
    while (result.metrics.frames < cfg.sweep.maxFrames) {
        // 1. Channel evolves once per frame.
        stages_.channel->advanceFrame(rng);

        // With zero delay the genie selects the modulation of this frame from the true channel.
        if (genie) {
            stages_.channel->frequencyResponse(channelResponse);
            for (std::size_t i = 0; i < dataPositions.size(); ++i) {
                const auto position = static_cast<std::size_t>(dataPositions[i]);
                const std::size_t bin = static_cast<std::size_t>(activeBins[position]);
                const cf64 h = channelResponse[bin];
                geniePostSnr[i] =
                    (h.real() * h.real() + h.imag() * h.imag()) / sigma2;
            }
            const Modulation selected = stages_.policy->select(geniePostSnr);
            if (result.metrics.frames > 0 && selected != currentModulation) {
                ++result.metrics.switches;
            }
            currentModulation = selected;
        }

        // 2. Draw the frame bits for the current modulation and attach CRCs.
        const auto bitsPerSym = static_cast<std::size_t>(bitsPerSymbol(currentModulation));
        const auto frameBits = dataCount * bitsPerSym;
        const std::span<std::uint8_t> txBits = ws.txBits().first(frameBits);
        source.fillFrame(rng, txBits);

        // 3. Map, build grid, modulate and pass through the channel.
        IModulator& modulator =
            *stages_.modulators[static_cast<std::size_t>(modulationIndex(currentModulation))];
        modulator.map(txBits, ws.dataSymbols());
        stages_.ofdmTx->buildGrid(ws.dataSymbols(), ws.txGrid());
        stages_.ofdmTx->modulate(ws.txGrid(), ws.txTime());
        stages_.channel->apply(ws.txTime(), ws.rxTime());

        // 4. Add complex AWGN in the time domain.
        rng.addCawgn(ws.rxTime(), sigma2);

        // 5. Demodulate, estimate the channel and estimate the noise variance.
        stages_.ofdmRx->demodulate(ws.rxTime(), ws.rxGrid());
        stages_.estimator->estimate(ws.rxGrid(), ws.channelEstimate());
        const double noiseVariance = stages_.noiseEstimator->estimate(ws.rxGrid());

        // 6. Copy received data REs and the matching channel estimates in data order.
        extractData(layout, ws.rxGrid(), yData);
        const std::span<const cf64> hEst = ws.channelEstimate();
        std::size_t dataIndex = 0;
        for (std::size_t m = 0; m < nSymbols; ++m) {
            const std::size_t row = m * nActive;
            for (const int a : dataPositions) {
                hData[dataIndex] = hEst[row + static_cast<std::size_t>(a)];
                ++dataIndex;
            }
        }

        // 7. Equalise and make hard decisions.
        stages_.equalizer->equalize(yData, hData, noiseVariance, ws.equalized(), ws.postSnr());
        const std::span<std::uint8_t> rxBits = ws.rxBits().first(frameBits);
        modulator.demapHard(ws.equalized(), rxBits);

        // 8. Count errors and accumulate metrics and modulation usage.
        const FrameResult frameResult = source.countErrors(txBits, rxBits, currentModulation);
        result.metrics.add(frameResult);
        result.usage[static_cast<std::size_t>(modulationIndex(currentModulation))] += 1;

        // 9. Select the next modulation; fixed policy ignores feedback and stays fixed.
        if (!genie) {
            const Modulation decision = stages_.policy->select(ws.postSnr());
            const Modulation nextModulation =
                fixedPolicy ? currentModulation : feedback->pushAndPop(decision);
            if (nextModulation != currentModulation) ++result.metrics.switches;
            currentModulation = nextModulation;
        }

        // 10. Stop once both minima are reached; max_frames is enforced by the loop condition.
        if (result.metrics.frames >= cfg.sweep.minFrames &&
            result.metrics.packetErrors >= cfg.sweep.minPacketErrors) {
            break;
        }
    }
    return result;
}

}  // namespace ofdm
