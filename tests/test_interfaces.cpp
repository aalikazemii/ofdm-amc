// Frozen-interface compile and dependency-injection tests. Spec: sections 5, 8, test_interfaces.cpp.
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>

#include "ofdm/channel/ichannel.hpp"
#include "ofdm/channel/pdp.hpp"
#include "ofdm/core/config.hpp"
#include "ofdm/core/conventions.hpp"
#include "ofdm/core/rng.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/core/workspace.hpp"
#include "ofdm/dsp/ifft_engine.hpp"
#include "ofdm/dsp/pocketfft_engine.hpp"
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

std::string sourcePath(const std::string& rel) { return std::string(OFDM_SOURCE_DIR) + "/" + rel; }

class StubFft final : public IFftEngine {
public:
    std::size_t size() const noexcept override { return 0; }
    void forward(std::span<const cf64>, std::span<cf64>) const override {}
    void inverse(std::span<const cf64>, std::span<cf64>) const override {}
};

class StubModulator final : public IModulator {
public:
    explicit StubModulator(Modulation m) : m_(m) {}
    Modulation modulation() const noexcept override { return m_; }
    void map(std::span<const std::uint8_t>, std::span<cf64>) const override {}
    void demapHard(std::span<const cf64>, std::span<std::uint8_t>) const override {}

private:
    Modulation m_;
};

class StubOfdmModulator final : public IOfdmModulator {
public:
    void buildGrid(std::span<const cf64>, std::span<cf64>) const override {}
    void modulate(std::span<const cf64>, std::span<cf64>) const override {}
};

class StubOfdmDemodulator final : public IOfdmDemodulator {
public:
    void demodulate(std::span<const cf64>, std::span<cf64>) const override {}
};

class StubChannel final : public IChannel {
public:
    void advanceFrame(Rng&) override {}
    void apply(std::span<const cf64>, std::span<cf64>) const override {}
    void frequencyResponse(std::span<cf64>) const override {}
    int maxDelay() const noexcept override { return 0; }
};

class StubEstimator final : public IChannelEstimator {
public:
    void estimate(std::span<const cf64>, std::span<cf64>) override {}
};

class StubNoiseEstimator final : public INoiseVarianceEstimator {
public:
    double estimate(std::span<const cf64>) const override { return 0.0; }
};

class StubEqualizer final : public IEqualizer {
public:
    void equalize(std::span<const cf64>, std::span<const cf64>, double, std::span<cf64>,
                  std::span<double>) const override {}
};

class StubCqi final : public ICqiEstimator {
public:
    double effectiveSnrDb(std::span<const double>, Modulation) const override { return 0.0; }
};

class StubPolicy final : public ILinkAdaptationPolicy {
public:
    void reset() override {}
    Modulation select(std::span<const double>) override { return Modulation::QPSK; }
};

Stages makeStages() {
    Stages s;
    s.modulators[0] = std::make_unique<StubModulator>(Modulation::QPSK);
    s.modulators[1] = std::make_unique<StubModulator>(Modulation::QAM16);
    s.modulators[2] = std::make_unique<StubModulator>(Modulation::QAM64);
    s.ofdmTx = std::make_unique<StubOfdmModulator>();
    s.ofdmRx = std::make_unique<StubOfdmDemodulator>();
    s.channel = std::make_unique<StubChannel>();
    s.estimator = std::make_unique<StubEstimator>();
    s.noiseEstimator = std::make_unique<StubNoiseEstimator>();
    s.equalizer = std::make_unique<StubEqualizer>();
    s.cqi = std::make_unique<StubCqi>();
    s.policy = std::make_unique<StubPolicy>();
    return s;
}

TEST(Interfaces, AllStubsConstruct) {
    StubFft fft;
    EXPECT_EQ(fft.size(), 0u);
    EXPECT_EQ(static_cast<int>(modulationIndex(Modulation::QPSK)), 0);
    EXPECT_EQ(order(Modulation::QAM64), 64);
    EXPECT_EQ(bitsPerSymbol(Modulation::QAM16), 4);
    EXPECT_EQ(toString(Modulation::QAM16), "16-QAM");
    EXPECT_EQ(conv::kCrcCheck, 0x29B1u);
    EXPECT_GT(conv::noiseVarianceFromSnrDb(0.0), 0.0);
}

TEST(Interfaces, LinkSimulatorConstructionSucceeds) {
    const ConfigPtr cfg = loadConfig(sourcePath("configs/default.json"));
    EXPECT_NO_THROW(LinkSimulator sim(cfg, makeStages()); (void)sim;);
}

TEST(Interfaces, NullConfigThrows) {
    EXPECT_THROW(LinkSimulator(nullptr, makeStages()), std::invalid_argument);
}

TEST(Interfaces, MissingStageThrows) {
    const ConfigPtr cfg = loadConfig(sourcePath("configs/default.json"));

    for (int i = 0; i < kNumModulations; ++i) {
        Stages s = makeStages();
        s.modulators[static_cast<std::size_t>(i)].reset();
        EXPECT_THROW(LinkSimulator(cfg, std::move(s)), std::invalid_argument) << "modulator " << i;
    }
    {
        Stages s = makeStages();
        s.ofdmTx.reset();
        EXPECT_THROW(LinkSimulator(cfg, std::move(s)), std::invalid_argument);
    }
    {
        Stages s = makeStages();
        s.ofdmRx.reset();
        EXPECT_THROW(LinkSimulator(cfg, std::move(s)), std::invalid_argument);
    }
    {
        Stages s = makeStages();
        s.channel.reset();
        EXPECT_THROW(LinkSimulator(cfg, std::move(s)), std::invalid_argument);
    }
    {
        Stages s = makeStages();
        s.estimator.reset();
        EXPECT_THROW(LinkSimulator(cfg, std::move(s)), std::invalid_argument);
    }
    {
        Stages s = makeStages();
        s.noiseEstimator.reset();
        EXPECT_THROW(LinkSimulator(cfg, std::move(s)), std::invalid_argument);
    }
    {
        Stages s = makeStages();
        s.equalizer.reset();
        EXPECT_THROW(LinkSimulator(cfg, std::move(s)), std::invalid_argument);
    }
    {
        Stages s = makeStages();
        s.cqi.reset();
        EXPECT_THROW(LinkSimulator(cfg, std::move(s)), std::invalid_argument);
    }
    {
        Stages s = makeStages();
        s.policy.reset();
        EXPECT_THROW(LinkSimulator(cfg, std::move(s)), std::invalid_argument);
    }
}

TEST(Interfaces, FeedbackChannelDelayTwo) {
    FeedbackChannel fb(2);
    EXPECT_EQ(fb.pushAndPop(Modulation::QAM64), Modulation::QPSK);
    EXPECT_EQ(fb.pushAndPop(Modulation::QAM16), Modulation::QPSK);
    EXPECT_EQ(fb.pushAndPop(Modulation::QPSK), Modulation::QAM64);
    EXPECT_EQ(fb.pushAndPop(Modulation::QPSK), Modulation::QAM16);
}

TEST(Interfaces, FeedbackChannelDelayZero) {
    FeedbackChannel fb(0);
    EXPECT_EQ(fb.pushAndPop(Modulation::QAM64), Modulation::QAM64);
    EXPECT_EQ(fb.pushAndPop(Modulation::QAM16), Modulation::QAM16);
    EXPECT_EQ(fb.pushAndPop(Modulation::QPSK), Modulation::QPSK);
}

TEST(Interfaces, LinkMetricsAccumulation) {
    LinkMetrics m;
    FrameResult r;
    r.bits = 4160;
    r.bitErrors = 4;
    r.packets = 4;
    r.packetErrors = 1;
    r.goodPayloadBits = 3072;
    m.add(r);
    m.add(r);
    EXPECT_EQ(m.frames, 2);
    EXPECT_DOUBLE_EQ(m.per(), 0.25);
    EXPECT_DOUBLE_EQ(m.ber(), 8.0 / 8320.0);
    EXPECT_DOUBLE_EQ(m.goodputBps(1e-3), 3.072e6);
}

TEST(Interfaces, ModulationIndexRoundTrip) {
    const std::array<Modulation, kNumModulations> mods = {Modulation::QPSK, Modulation::QAM16, Modulation::QAM64};
    for (int i = 0; i < kNumModulations; ++i) {
        const auto idx = static_cast<std::size_t>(i);
        EXPECT_EQ(modulationIndex(mods[idx]), i);
        EXPECT_EQ(modulationFromIndex(i), mods[idx]);
    }
}

}  // namespace
}  // namespace ofdm
