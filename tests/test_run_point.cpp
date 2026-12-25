// Unit tests for the main SNR-point loop LinkSimulator::runPoint.
// Spec: section 6, activity 2.7; [MC-1], [LA-5].
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#include "../src/sim/phase2_placeholders.hpp"
#include "../src/sim/stage_factory.hpp"
#include "ofdm/core/config.hpp"
#include "ofdm/core/conventions.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/link/feedback_channel.hpp"
#include "ofdm/link/icqi_estimator.hpp"
#include "ofdm/link/ilink_adaptation_policy.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/phy/imodulator.hpp"
#include "ofdm/phy/iofdm.hpp"
#include "ofdm/rx/ichannel_estimator.hpp"
#include "ofdm/rx/iequalizer.hpp"
#include "ofdm/rx/inoise_estimator.hpp"
#include "ofdm/sim/link_simulator.hpp"
#include "ofdm/sim/metrics.hpp"

namespace ofdm {
namespace {

SimConfig baseConfig(Modulation modulation = Modulation::QPSK) {
    SimConfig cfg;
    cfg.profile = "runpoint-test";
    cfg.channel.type = "awgn";
    cfg.receiver.estimator = "perfect";
    cfg.receiver.equalizer = "zf";
    cfg.receiver.noiseVariance = "genie";
    cfg.la.policy = "fixed";
    cfg.la.fixedModulation = modulation;
    cfg.la.feedbackDelayFrames = 1;
    cfg.sweep.minPacketErrors = 1;
    cfg.sweep.minFrames = 1;
    cfg.sweep.maxFrames = 20;
    return cfg;
}

ConfigPtr sharedConfig(const SimConfig& cfg) { return std::make_shared<const SimConfig>(cfg); }

PointResult runClean(const ConfigPtr& cfg, double snrDb, std::uint64_t pointIndex,
                     std::unique_ptr<ILinkAdaptationPolicy> policy = {}) {
    Stages stages = makeStages(*cfg, snrDb);
    if (policy) stages.policy = std::move(policy);
    LinkSimulator simulator(cfg, std::move(stages));
    return simulator.runPoint(snrDb, pointIndex);
}

class CyclingPolicy final : public ILinkAdaptationPolicy {
public:
    void reset() override { next_ = 0; }
    Modulation select(std::span<const double> postSnr) override {
        (void)postSnr;
        constexpr Modulation kSequence[] = {Modulation::QPSK, Modulation::QAM16, Modulation::QAM64};
        const Modulation out = kSequence[next_ % 3u];
        ++next_;
        return out;
    }

private:
    std::size_t next_ = 0;
};

void expectSamePointResult(const PointResult& a, const PointResult& b) {
    EXPECT_DOUBLE_EQ(a.snrDb, b.snrDb);
    EXPECT_EQ(a.metrics.frames, b.metrics.frames);
    EXPECT_EQ(a.metrics.bitErrors, b.metrics.bitErrors);
    EXPECT_EQ(a.metrics.bits, b.metrics.bits);
    EXPECT_EQ(a.metrics.packetErrors, b.metrics.packetErrors);
    EXPECT_EQ(a.metrics.packets, b.metrics.packets);
    EXPECT_EQ(a.metrics.goodPayloadBits, b.metrics.goodPayloadBits);
    EXPECT_EQ(a.metrics.switches, b.metrics.switches);
    for (int i = 0; i < kNumModulations; ++i) {
        EXPECT_EQ(a.usage[static_cast<std::size_t>(i)], b.usage[static_cast<std::size_t>(i)]);
    }
}

TEST(RunPoint, NoNoise) {
    const Modulation modulations[] = {Modulation::QPSK, Modulation::QAM16, Modulation::QAM64};
    for (const Modulation modulation : modulations) {
        SimConfig cfg = baseConfig(modulation);
        cfg.sweep.maxFrames = 20;
        const ConfigPtr ptr = sharedConfig(cfg);
        const PointResult result = runClean(ptr, 300.0, 0);

        const Derived derived = derive(*ptr);
        const auto index = static_cast<std::size_t>(modulationIndex(modulation));
        const auto& peak = derived.perMod[index];
        ASSERT_GT(peak.peakGoodputBps, 0.0);
        ASSERT_GT(peak.peakSe, 0.0);
        EXPECT_EQ(result.metrics.frames, 20);
        EXPECT_EQ(result.metrics.bitErrors, 0);
        EXPECT_EQ(result.usage[index], 20);
        const double goodput = result.metrics.goodputBps(derived.tFrameS);
        const double se = result.metrics.spectralEfficiency(derived.tFrameS, derived.occupiedBwHz);
        EXPECT_LE(std::abs(goodput - peak.peakGoodputBps) / peak.peakGoodputBps, 1e-12);
        EXPECT_LE(std::abs(se - peak.peakSe) / peak.peakSe, 1e-12);
    }
}

TEST(RunPoint, StopsWhenBothMinimaAreReached) {
    SimConfig first = baseConfig();
    first.sweep.minFrames = 7;
    first.sweep.minPacketErrors = 10;
    first.sweep.maxFrames = 100;
    const PointResult a = runClean(sharedConfig(first), 0.0, 0);
    EXPECT_EQ(a.metrics.frames, 7);
    EXPECT_EQ(a.metrics.packets, 28);
    EXPECT_EQ(a.metrics.packetErrors, 28);

    SimConfig second = baseConfig();
    second.sweep.minFrames = 2;
    second.sweep.minPacketErrors = 50;
    second.sweep.maxFrames = 100;
    const PointResult b = runClean(sharedConfig(second), 0.0, 0);
    EXPECT_EQ(b.metrics.frames, 13);
    EXPECT_EQ(b.metrics.packets, 52);
    EXPECT_EQ(b.metrics.packetErrors, 52);
}

TEST(RunPoint, StopsAtMaxFrames) {
    SimConfig cfg = baseConfig();
    cfg.sweep.maxFrames = 9;
    const PointResult result = runClean(sharedConfig(cfg), 300.0, 0);
    EXPECT_EQ(result.metrics.frames, 9);
    EXPECT_EQ(result.metrics.bitErrors, 0);
}

TEST(RunPoint, SameSeedSameResult) {
    SimConfig cfg = baseConfig();
    cfg.sweep.maxFrames = 20;
    cfg.sweep.minPacketErrors = 100000;
    const ConfigPtr ptr = sharedConfig(cfg);
    const PointResult first = runClean(ptr, 10.0, 7);
    const PointResult second = runClean(ptr, 10.0, 7);
    expectSamePointResult(first, second);
}

TEST(RunPoint, EveryPointHasItsOwnStream) {
    SimConfig cfg = baseConfig();
    cfg.sweep.maxFrames = 20;
    cfg.sweep.minPacketErrors = 100000;
    const ConfigPtr ptr = sharedConfig(cfg);
    const PointResult zero = runClean(ptr, 10.0, 0);
    const PointResult one = runClean(ptr, 10.0, 1);
    EXPECT_NE(zero.metrics.bitErrors, one.metrics.bitErrors);
}

TEST(RunPoint, FeedbackDelay) {
    struct Case {
        int delay;
        std::int64_t qpsk;
        std::int64_t qam16;
        std::int64_t qam64;
        std::int64_t switches;
    };
    const Case cases[] = {{1, 4, 3, 2, 8}, {2, 5, 2, 2, 7}, {3, 5, 2, 2, 6}};
    for (const Case& testCase : cases) {
        SimConfig cfg = baseConfig();
        cfg.la.policy = "threshold";
        cfg.la.feedbackDelayFrames = testCase.delay;
        cfg.sweep.maxFrames = 9;
        const PointResult result =
            runClean(sharedConfig(cfg), 300.0, 0, std::make_unique<CyclingPolicy>());
        EXPECT_EQ(result.metrics.frames, 9) << "delay " << testCase.delay;
        EXPECT_EQ(result.usage[0], testCase.qpsk) << "delay " << testCase.delay;
        EXPECT_EQ(result.usage[1], testCase.qam16) << "delay " << testCase.delay;
        EXPECT_EQ(result.usage[2], testCase.qam64) << "delay " << testCase.delay;
        EXPECT_EQ(result.metrics.switches, testCase.switches) << "delay " << testCase.delay;
    }
}

TEST(RunPoint, FixedModulationAllowsDelayZero) {
    SimConfig cfg = baseConfig(Modulation::QAM16);
    cfg.la.feedbackDelayFrames = 0;
    cfg.sweep.maxFrames = 10;
    const PointResult result = runClean(sharedConfig(cfg), 300.0, 0);
    EXPECT_EQ(result.metrics.frames, 10);
    EXPECT_EQ(result.usage[0], 0);
    EXPECT_EQ(result.usage[1], 10);
    EXPECT_EQ(result.usage[2], 0);
    EXPECT_EQ(result.metrics.switches, 0);
}

TEST(RunPoint, GenieDelayThrows) {
    SimConfig cfg = baseConfig();
    cfg.la.policy = "threshold";
    cfg.la.feedbackDelayFrames = 0;
    cfg.sweep.maxFrames = 5;
    const ConfigPtr ptr = sharedConfig(cfg);
    Stages stages = makeStages(*ptr, 300.0);
    LinkSimulator simulator(ptr, std::move(stages));
    EXPECT_THROW(static_cast<void>(simulator.runPoint(300.0, 0)), std::logic_error);
}

class CheckingModulator final : public IModulator {
public:
    CheckingModulator(Modulation modulation, std::size_t dataCount)
        : modulation_(modulation),
          dataCount_(dataCount),
          bitsPerSym_(static_cast<std::size_t>(ofdm::bitsPerSymbol(modulation))) {}

    Modulation modulation() const noexcept override { return modulation_; }

    void map(std::span<const std::uint8_t> bits, std::span<cf64> syms) const override {
        EXPECT_EQ(bits.size(), dataCount_ * bitsPerSym_);
        EXPECT_EQ(syms.size(), dataCount_);
        if (bits.size() != dataCount_ * bitsPerSym_ || syms.size() != dataCount_) return;
        for (std::size_t i = 0; i < dataCount_; ++i) {
            syms[i] = cf64{bits[i * bitsPerSym_] == 0 ? -1.0 : 1.0, 0.25};
        }
    }

    void demapHard(std::span<const cf64> syms, std::span<std::uint8_t> bits) const override {
        EXPECT_EQ(syms.size(), dataCount_);
        EXPECT_EQ(bits.size(), dataCount_ * bitsPerSym_);
        if (syms.size() != dataCount_ || bits.size() != dataCount_ * bitsPerSym_) return;
        for (std::size_t i = 0; i < bits.size(); ++i) {
            bits[i] = static_cast<std::uint8_t>(i & 1u);
        }
    }

private:
    Modulation modulation_;
    std::size_t dataCount_;
    std::size_t bitsPerSym_;
};

class CheckingOfdmModulator final : public IOfdmModulator {
public:
    CheckingOfdmModulator(std::size_t dataCount, std::size_t gridCount, std::size_t timeCount)
        : dataCount_(dataCount), gridCount_(gridCount), timeCount_(timeCount) {}

    void buildGrid(std::span<const cf64> dataSyms, std::span<cf64> grid) const override {
        EXPECT_EQ(dataSyms.size(), dataCount_);
        EXPECT_EQ(grid.size(), gridCount_);
        if (dataSyms.size() != dataCount_ || grid.size() != gridCount_) return;
        std::fill(grid.begin(), grid.end(), cf64{0.0, 0.0});
    }

    void modulate(std::span<const cf64> grid, std::span<cf64> timeSignal) const override {
        EXPECT_EQ(grid.size(), gridCount_);
        EXPECT_EQ(timeSignal.size(), timeCount_);
        if (grid.size() != gridCount_ || timeSignal.size() != timeCount_) return;
        std::fill(timeSignal.begin(), timeSignal.end(), cf64{0.0, 0.0});
    }

private:
    std::size_t dataCount_;
    std::size_t gridCount_;
    std::size_t timeCount_;
};

class CheckingChannel final : public IChannel {
public:
    explicit CheckingChannel(std::size_t sampleCount) : sampleCount_(sampleCount) {}

    void advanceFrame(Rng& rng) override { (void)rng; }

    void apply(std::span<const cf64> x, std::span<cf64> y) const override {
        EXPECT_EQ(x.size(), sampleCount_);
        EXPECT_EQ(y.size(), sampleCount_);
        if (x.size() != sampleCount_ || y.size() != sampleCount_) return;
        std::copy(x.begin(), x.end(), y.begin());
    }

    void frequencyResponse(std::span<cf64> H) const override {
        std::fill(H.begin(), H.end(), cf64{1.0, 0.0});
    }

    int maxDelay() const noexcept override { return 0; }

private:
    std::size_t sampleCount_;
};

class CheckingOfdmDemodulator final : public IOfdmDemodulator {
public:
    CheckingOfdmDemodulator(std::size_t nFft, std::size_t nSymbols, std::size_t gridCount,
                            std::size_t timeCount)
        : nFft_(nFft), nSymbols_(nSymbols), gridCount_(gridCount), timeCount_(timeCount) {}

    void demodulate(std::span<const cf64> timeSignal, std::span<cf64> grid) const override {
        EXPECT_EQ(timeSignal.size(), timeCount_);
        EXPECT_EQ(grid.size(), gridCount_);
        if (timeSignal.size() != timeCount_ || grid.size() != gridCount_) return;
        for (std::size_t m = 0; m < nSymbols_; ++m) {
            for (std::size_t k = 0; k < nFft_; ++k) {
                grid[m * nFft_ + k] =
                    cf64{1000.0 * static_cast<double>(m) + static_cast<double>(k),
                         -(100.0 * static_cast<double>(m) + static_cast<double>(k))};
            }
        }
    }

private:
    std::size_t nFft_;
    std::size_t nSymbols_;
    std::size_t gridCount_;
    std::size_t timeCount_;
};

class CheckingEstimator final : public IChannelEstimator {
public:
    CheckingEstimator(std::size_t gridCount, std::size_t estimateCount)
        : gridCount_(gridCount), estimateCount_(estimateCount) {}

    void estimate(std::span<const cf64> rxGrid, std::span<cf64> hEst) override {
        EXPECT_EQ(rxGrid.size(), gridCount_);
        EXPECT_EQ(hEst.size(), estimateCount_);
        if (rxGrid.size() != gridCount_ || hEst.size() != estimateCount_) return;
        for (std::size_t i = 0; i < hEst.size(); ++i) {
            const auto index = static_cast<double>(i);
            hEst[i] = cf64{1000.0 + index, -2000.0 - index};
        }
    }

private:
    std::size_t gridCount_;
    std::size_t estimateCount_;
};

class CheckingNoiseEstimator final : public INoiseVarianceEstimator {
public:
    CheckingNoiseEstimator(std::size_t gridCount, double variance)
        : gridCount_(gridCount), variance_(variance) {}

    double estimate(std::span<const cf64> rxGrid) const override {
        EXPECT_EQ(rxGrid.size(), gridCount_);
        return variance_;
    }

private:
    std::size_t gridCount_;
    double variance_;
};

class CheckingEqualizer final : public IEqualizer {
public:
    CheckingEqualizer(const FrameLayout& layout, double expectedNoiseVariance)
        : layout_(layout), expectedNoiseVariance_(expectedNoiseVariance) {}

    void equalize(std::span<const cf64> Y, std::span<const cf64> H, double noiseVar,
                  std::span<cf64> xHat, std::span<double> postSnr) const override {
        EXPECT_EQ(Y.size(), static_cast<std::size_t>(layout_.dataRePerFrame()));
        EXPECT_EQ(H.size(), Y.size());
        EXPECT_EQ(xHat.size(), Y.size());
        EXPECT_EQ(postSnr.size(), Y.size());
        EXPECT_DOUBLE_EQ(noiseVar, expectedNoiseVariance_);
        if (Y.size() != H.size() || Y.size() != xHat.size() || Y.size() != postSnr.size()) return;

        const auto nFft = static_cast<std::size_t>(layout_.nFft());
        const auto nActive = static_cast<std::size_t>(layout_.nActive());
        const auto dataPerSymbol = static_cast<std::size_t>(layout_.dataRePerSymbol());
        const auto& active = layout_.activeBins();
        const auto& dataPos = layout_.dataPositions();
        for (std::size_t j = 0; j < Y.size(); ++j) {
            const std::size_t m = j / dataPerSymbol;
            const std::size_t d = j % dataPerSymbol;
            const auto bin = static_cast<std::size_t>(active[static_cast<std::size_t>(dataPos[d])]);
            const cf64 expectedY{1000.0 * static_cast<double>(m) + static_cast<double>(bin),
                                 -(100.0 * static_cast<double>(m) + static_cast<double>(bin))};
            const auto estIndex = m * nActive + static_cast<std::size_t>(dataPos[d]);
            const auto indexValue = static_cast<double>(estIndex);
            const cf64 expectedH{1000.0 + indexValue, -2000.0 - indexValue};
            EXPECT_EQ(Y[j], expectedY) << "data RE " << j;
            EXPECT_EQ(H[j], expectedH) << "data RE " << j;
            xHat[j] = Y[j];
            postSnr[j] = 1.0;
        }
        (void)nFft;
    }

private:
    FrameLayout layout_;
    double expectedNoiseVariance_;
};

class CheckingPolicy final : public ILinkAdaptationPolicy {
public:
    explicit CheckingPolicy(std::size_t dataCount) : dataCount_(dataCount) {}

    void reset() override { selects_ = 0; }

    Modulation select(std::span<const double> postSnr) override {
        EXPECT_EQ(postSnr.size(), dataCount_);
        for (const double value : postSnr) EXPECT_EQ(value, 1.0);
        ++selects_;
        return Modulation::QPSK;
    }

private:
    std::size_t dataCount_;
    std::size_t selects_ = 0;
};

TEST(RunPoint, ReceiverBlocksGetTheRightData) {
    SimConfig cfg = baseConfig(Modulation::QPSK);
    cfg.sweep.maxFrames = 1;
    const FrameLayout layout(cfg.ofdm);
    const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
    const auto gridCount = static_cast<std::size_t>(layout.nSymbols()) *
                           static_cast<std::size_t>(layout.nFft());
    const auto estimateCount = static_cast<std::size_t>(layout.nSymbols()) *
                               static_cast<std::size_t>(layout.nActive());
    const auto timeCount = static_cast<std::size_t>(layout.samplesPerFrame());

    Stages stages;
    for (int i = 0; i < kNumModulations; ++i) {
        stages.modulators[static_cast<std::size_t>(i)] = std::make_unique<CheckingModulator>(
            modulationFromIndex(i), dataCount);
    }
    stages.ofdmTx = std::make_unique<CheckingOfdmModulator>(dataCount, gridCount, timeCount);
    stages.ofdmRx = std::make_unique<CheckingOfdmDemodulator>(
        static_cast<std::size_t>(layout.nFft()), static_cast<std::size_t>(layout.nSymbols()),
        gridCount, timeCount);
    stages.channel = std::make_unique<CheckingChannel>(timeCount);
    stages.estimator = std::make_unique<CheckingEstimator>(gridCount, estimateCount);
    stages.noiseEstimator = std::make_unique<CheckingNoiseEstimator>(gridCount, 0.75);
    stages.equalizer = std::make_unique<CheckingEqualizer>(layout, 0.75);
    stages.cqi = std::make_unique<phase2::ThrowingCqiEstimator>();
    stages.policy = std::make_unique<CheckingPolicy>(dataCount);

    const ConfigPtr ptr = sharedConfig(cfg);
    LinkSimulator simulator(ptr, std::move(stages));
    const PointResult result = simulator.runPoint(0.0, 0);
    EXPECT_EQ(result.metrics.frames, 1);
    EXPECT_EQ(result.usage[0], 1);
}

TEST(RunPoint, Placeholders) {
    constexpr std::size_t kCount = 8;
    std::vector<cf64> rxGrid(kCount, cf64{7.0, -3.0});
    std::vector<cf64> hEst(kCount, cf64{0.0, 0.0});
    phase2::IdealChannelEstimator estimator;
    estimator.estimate(rxGrid, hEst);
    for (std::size_t i = 0; i < kCount; ++i) {
        EXPECT_EQ(hEst[i], cf64(1.0, 0.0));
        EXPECT_EQ(rxGrid[i], cf64(7.0, -3.0));
    }

    phase2::GenieNoiseVarianceEstimator noise(0.125);
    EXPECT_DOUBLE_EQ(noise.estimate(rxGrid), 0.125);

    std::vector<cf64> Y(kCount);
    std::vector<cf64> H(kCount, cf64{1.0, 0.0});
    std::vector<cf64> xHat(kCount, cf64{0.0, 0.0});
    std::vector<double> postSnr(kCount, 0.0);
    for (std::size_t i = 0; i < kCount; ++i) Y[i] = cf64{static_cast<double>(i) + 1.0, -0.5};
    phase2::IdentityEqualizer equalizer;
    equalizer.equalize(Y, H, 0.25, xHat, postSnr);
    for (std::size_t i = 0; i < kCount; ++i) {
        EXPECT_EQ(xHat[i], Y[i]);
        EXPECT_DOUBLE_EQ(postSnr[i], 4.0);
    }

    phase2::ThrowingCqiEstimator cqi;
    EXPECT_THROW(static_cast<void>(cqi.effectiveSnrDb(postSnr, Modulation::QPSK)), std::logic_error);

    phase2::FixedModulationPolicy policy(Modulation::QAM16);
    policy.reset();
    EXPECT_EQ(policy.select(postSnr), Modulation::QAM16);
}

}  // namespace
}  // namespace ofdm
