// Unit tests for the main SNR-point loop LinkSimulator::runPoint.
// Spec: section 6, activity 2.7; [MC-1], [LA-5].
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#include "../src/sim/stage_factory.hpp"
#include "ofdm/core/config.hpp"
#include "ofdm/core/conventions.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/link/effective_snr_estimator.hpp"
#include "ofdm/link/feedback_channel.hpp"
#include "ofdm/link/icqi_estimator.hpp"
#include "ofdm/link/ilink_adaptation_policy.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/phy/imodulator.hpp"
#include "ofdm/phy/iofdm.hpp"
#include "ofdm/rx/ichannel_estimator.hpp"
#include "ofdm/rx/iequalizer.hpp"
#include "ofdm/rx/inoise_estimator.hpp"
#include "ofdm/rx/perfect_csi_estimator.hpp"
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

class AlternatingGainChannel final : public IChannel {
public:
    explicit AlternatingGainChannel(std::size_t sampleCount) : sampleCount_(sampleCount) {}

    void advanceFrame(Rng& rng) override {
        (void)rng;
        ++frame_;
    }

    void apply(std::span<const cf64> x, std::span<cf64> y) const override {
        EXPECT_EQ(x.size(), sampleCount_);
        EXPECT_EQ(y.size(), sampleCount_);
        if (x.size() != sampleCount_ || y.size() != sampleCount_) return;
        const double g = gain();
        for (std::size_t i = 0; i < x.size(); ++i) {
            y[i] = cf64{x[i].real() * g, x[i].imag() * g};
        }
    }

    void frequencyResponse(std::span<cf64> H) const override {
        std::fill(H.begin(), H.end(), cf64{gain(), 0.0});
    }

    int maxDelay() const noexcept override { return 0; }

private:
    double gain() const { return (frame_ % 2 == 1) ? 1.0 : 0.3; }

    std::size_t sampleCount_;
    std::size_t frame_ = 0;
};

PointResult runAlternatingGain(int delay) {
    SimConfig cfg = baseConfig();
    cfg.la.policy = "threshold";
    cfg.la.marginDb = 3.0;
    cfg.la.feedbackDelayFrames = delay;
    cfg.sweep.minFrames = 10;
    cfg.sweep.maxFrames = 10;
    cfg.sweep.minPacketErrors = 1;
    const ConfigPtr ptr = sharedConfig(cfg);
    const FrameLayout layout(cfg.ofdm);
    Stages stages = makeStages(*ptr, 25.0);
    auto testChannel = std::make_unique<AlternatingGainChannel>(
        static_cast<std::size_t>(layout.samplesPerFrame()));
    AlternatingGainChannel& channelRef = *testChannel;
    stages.channel = std::move(testChannel);
    stages.estimator = std::make_unique<PerfectCsiEstimator>(channelRef, layout);
    LinkSimulator simulator(ptr, std::move(stages));
    return simulator.runPoint(25.0, 0);
}

TEST(RunPoint, GenieUsesTheChannelOfTheSameFrame) {
    const PointResult sameFrame = runAlternatingGain(0);
    EXPECT_EQ(sameFrame.metrics.frames, 10);
    EXPECT_EQ(sameFrame.usage[0], 5);
    EXPECT_EQ(sameFrame.usage[1], 5);
    EXPECT_EQ(sameFrame.usage[2], 0);
    EXPECT_EQ(sameFrame.metrics.switches, 9);
    EXPECT_EQ(sameFrame.metrics.bitErrors, 0);

    const PointResult delayed = runAlternatingGain(1);
    EXPECT_EQ(delayed.metrics.frames, 10);
    EXPECT_EQ(delayed.usage[0], 5);
    EXPECT_EQ(delayed.usage[1], 5);
    EXPECT_EQ(delayed.usage[2], 0);
    EXPECT_EQ(delayed.metrics.switches, 10);
    EXPECT_GT(delayed.metrics.bitErrors, 100);
}

class OrderModulator final : public IModulator {
public:
    OrderModulator(std::unique_ptr<IModulator> inner, std::vector<char>* events)
        : inner_(std::move(inner)), events_(events) {}

    Modulation modulation() const noexcept override { return inner_->modulation(); }

    void map(std::span<const std::uint8_t> bits, std::span<cf64> syms) const override {
        events_->push_back('M');
        inner_->map(bits, syms);
    }

    void demapHard(std::span<const cf64> syms, std::span<std::uint8_t> bits) const override {
        inner_->demapHard(syms, bits);
    }

private:
    std::unique_ptr<IModulator> inner_;
    std::vector<char>* events_;
};

class OrderPolicy final : public ILinkAdaptationPolicy {
public:
    explicit OrderPolicy(std::vector<char>* events) : events_(events) {}

    void reset() override {
        calls_ = 0;
        sizes_.clear();
    }

    Modulation select(std::span<const double> postSnr) override {
        events_->push_back('S');
        ++calls_;
        sizes_.push_back(postSnr.size());
        return Modulation::QPSK;
    }

    std::size_t calls() const noexcept { return calls_; }
    const std::vector<std::size_t>& sizes() const noexcept { return sizes_; }

private:
    std::vector<char>* events_;
    std::size_t calls_ = 0;
    std::vector<std::size_t> sizes_;
};

TEST(RunPoint, GenieSelectsOncePerFrame) {
    SimConfig cfg = baseConfig();
    cfg.la.policy = "threshold";
    cfg.la.feedbackDelayFrames = 0;
    cfg.sweep.minFrames = 3;
    cfg.sweep.maxFrames = 3;
    cfg.sweep.minPacketErrors = 1;
    const ConfigPtr ptr = sharedConfig(cfg);
    Stages stages = makeStages(*ptr, 10.0);

    std::vector<char> events;
    auto orderPolicy = std::make_unique<OrderPolicy>(&events);
    OrderPolicy& policyRef = *orderPolicy;
    stages.policy = std::move(orderPolicy);
    for (int i = 0; i < kNumModulations; ++i) {
        stages.modulators[static_cast<std::size_t>(i)] =
            std::make_unique<OrderModulator>(std::move(stages.modulators[static_cast<std::size_t>(i)]),
                                             &events);
    }

    LinkSimulator simulator(ptr, std::move(stages));
    const PointResult result = simulator.runPoint(10.0, 0);
    EXPECT_EQ(result.metrics.frames, 3);
    EXPECT_EQ(policyRef.calls(), 3u);
    ASSERT_EQ(policyRef.sizes().size(), 3u);
    for (const std::size_t size : policyRef.sizes()) {
        EXPECT_EQ(size, 175u);
    }
    ASSERT_EQ(events.size(), 6u);
    for (std::size_t frame = 0; frame < 3; ++frame) {
        EXPECT_EQ(events[2 * frame], 'S') << "frame " << frame;
        EXPECT_EQ(events[2 * frame + 1], 'M') << "frame " << frame;
    }
}

TEST(RunPoint, FirstFramesUseQpskWithDelayTen) {
    SimConfig cfg = baseConfig();
    cfg.la.policy = "threshold";
    cfg.la.feedbackDelayFrames = 10;
    cfg.sweep.maxFrames = 15;
    cfg.sweep.minFrames = 1;
    cfg.sweep.minPacketErrors = 1;
    const PointResult result = runClean(sharedConfig(cfg), 300.0, 0);
    EXPECT_EQ(result.metrics.frames, 15);
    EXPECT_EQ(result.usage[0], 10);
    EXPECT_EQ(result.usage[1], 0);
    EXPECT_EQ(result.usage[2], 5);
}

class TransmissionRecorder final : public IModulator {
public:
    TransmissionRecorder(std::unique_ptr<IModulator> inner, std::vector<Modulation>* sent)
        : inner_(std::move(inner)), sent_(sent) {}

    Modulation modulation() const noexcept override { return inner_->modulation(); }

    void map(std::span<const std::uint8_t> bits, std::span<cf64> syms) const override {
        sent_->push_back(modulation());
        inner_->map(bits, syms);
    }

    void demapHard(std::span<const cf64> syms, std::span<std::uint8_t> bits) const override {
        inner_->demapHard(syms, bits);
    }

private:
    std::unique_ptr<IModulator> inner_;
    std::vector<Modulation>* sent_;
};

TEST(RunPoint, NewPointStartsWithQpsk) {
    SimConfig cfg = baseConfig();
    cfg.la.policy = "threshold";
    cfg.la.feedbackDelayFrames = 1;
    cfg.sweep.minFrames = 3;
    cfg.sweep.maxFrames = 3;
    cfg.sweep.minPacketErrors = 1;
    const ConfigPtr ptr = sharedConfig(cfg);
    Stages stages = makeStages(*ptr, 300.0);

    std::vector<Modulation> sent;
    for (int i = 0; i < kNumModulations; ++i) {
        stages.modulators[static_cast<std::size_t>(i)] = std::make_unique<TransmissionRecorder>(
            std::move(stages.modulators[static_cast<std::size_t>(i)]), &sent);
    }
    LinkSimulator simulator(ptr, std::move(stages));
    const PointResult first = simulator.runPoint(300.0, 0);
    EXPECT_EQ(first.metrics.frames, 3);
    ASSERT_EQ(sent.size(), 3u);
    EXPECT_EQ(sent[0], Modulation::QPSK);

    const PointResult second = simulator.runPoint(300.0, 0);
    EXPECT_EQ(second.metrics.frames, 3);
    ASSERT_EQ(sent.size(), 6u);
    EXPECT_EQ(sent[3], Modulation::QPSK);
}

TEST(RunPoint, NewPointResetsThePolicy) {
    SimConfig cfg = baseConfig();
    cfg.la.policy = "threshold";
    cfg.la.marginDb = 3.0;
    cfg.la.hysteresisDb = 1.0;
    cfg.la.feedbackDelayFrames = 0;
    cfg.sweep.minFrames = 3;
    cfg.sweep.maxFrames = 3;
    cfg.sweep.minPacketErrors = 1;
    const ConfigPtr ptr = sharedConfig(cfg);
    LinkSimulator simulator(ptr, makeStages(*ptr, 40.0));
    EXPECT_EQ(simulator.runPoint(40.0, 0).usage[2], 3);

    // 27.8 dB is between T = 27.29 and T + hysteresis = 28.29 of 64-QAM: a policy that still
    // remembers the first point would stay at 64-QAM, a new policy moves up to 16-QAM only.
    const PointResult second = simulator.runPoint(27.8, 1);
    EXPECT_EQ(second.usage[1], 3);
    EXPECT_EQ(second.usage[2], 0);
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
    stages.cqi = std::make_unique<EffectiveSnrEstimator>();
    stages.policy = std::make_unique<CheckingPolicy>(dataCount);

    const ConfigPtr ptr = sharedConfig(cfg);
    LinkSimulator simulator(ptr, std::move(stages));
    const PointResult result = simulator.runPoint(0.0, 0);
    EXPECT_EQ(result.metrics.frames, 1);
    EXPECT_EQ(result.usage[0], 1);
}

}  // namespace
}  // namespace ofdm
