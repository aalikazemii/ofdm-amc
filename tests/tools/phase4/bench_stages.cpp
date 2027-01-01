// Measure the time of each part of one SNR point (activity 4.3).
#include <array>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <sstream>
#include <span>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "ofdm/core/config.hpp"
#include "ofdm/core/conventions.hpp"
#include "ofdm/core/rng.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/core/workspace.hpp"
#include "ofdm/link/feedback_channel.hpp"
#include "ofdm/phy/bit_source.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/phy/ofdm_demodulator.hpp"
#include "ofdm/sim/link_simulator.hpp"
#include "ofdm/sim/metrics.hpp"
#include "../../../src/sim/stage_factory.hpp"

namespace {

using namespace ofdm;
using Clock = std::chrono::steady_clock;

enum class Part : std::size_t {
    Bits,
    Mapping,
    Transmitter,
    Channel,
    Noise,
    Receiver,
    Estimation,
    Equaliser,
    Decision,
    ErrorCount,
    Select,
    Count,
};

constexpr std::size_t kNumParts = static_cast<std::size_t>(Part::Count);

constexpr const char* kPartNames[kNumParts] = {
    "bits",       "mapping", "transmitter", "channel",    "noise",   "receiver",
    "estimation", "equaliser", "decision",  "error_count", "select",
};

struct Row {
    std::uint64_t repetition;
    const char* part;
    std::int64_t frames;
    double seconds;
};

void checkValue(double snrDb, const char* name, std::int64_t whole, std::int64_t parts) {
    if (whole != parts) {
        std::ostringstream message;
        message << "SNR " << snrDb << " dB: " << name << " differs (whole=" << whole
                << ", parts=" << parts << ")";
        throw std::runtime_error(message.str());
    }
}

void compareResults(double snrDb, const PointResult& whole, const PointResult& parts) {
    checkValue(snrDb, "frames", whole.metrics.frames, parts.metrics.frames);
    checkValue(snrDb, "bits", whole.metrics.bits, parts.metrics.bits);
    checkValue(snrDb, "bitErrors", whole.metrics.bitErrors, parts.metrics.bitErrors);
    checkValue(snrDb, "packets", whole.metrics.packets, parts.metrics.packets);
    checkValue(snrDb, "packetErrors", whole.metrics.packetErrors, parts.metrics.packetErrors);
    checkValue(snrDb, "goodPayloadBits", whole.metrics.goodPayloadBits, parts.metrics.goodPayloadBits);
    checkValue(snrDb, "switches", whole.metrics.switches, parts.metrics.switches);
    static constexpr const char* kUsageNames[kNumModulations] = {
        "usage_qpsk", "usage_16qam", "usage_64qam"};
    for (std::size_t i = 0; i < static_cast<std::size_t>(kNumModulations); ++i) {
        checkValue(snrDb, kUsageNames[i], whole.usage[i], parts.usage[i]);
    }
}

PointResult runPartsPoint(const ConfigPtr& cfgPtr, double snrDb, std::uint64_t pointIndex,
                          std::array<double, kNumParts>& seconds) {
    const SimConfig& cfg = *cfgPtr;
    const bool fixedPolicy = cfg.la.policy == "fixed";
    Stages stages = makeStages(cfg, snrDb);

    const double sigma2 = conv::noiseVarianceFromSnrDb(snrDb);
    const FrameLayout layout(cfg.ofdm);
    Workspace ws(layout);
    const BitSource source(cfg.packet);
    const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
    const auto& dataPositions = layout.dataPositions();
    CVec yData(dataCount, cf64{0.0, 0.0});
    CVec hData(dataCount, cf64{0.0, 0.0});
    Rng rng(cfg.seed, pointIndex);

    stages.policy->reset();
    std::unique_ptr<FeedbackChannel> feedback;
    if (!fixedPolicy) {
        feedback = std::make_unique<FeedbackChannel>(cfg.la.feedbackDelayFrames - 1);
    }

    Modulation currentModulation = fixedPolicy ? cfg.la.fixedModulation : Modulation::QPSK;
    const auto nActive = static_cast<std::size_t>(layout.nActive());
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());

    PointResult result;
    result.snrDb = snrDb;
    auto last = Clock::now();
    auto mark = [&](Part part) {
        const auto now = Clock::now();
        seconds[static_cast<std::size_t>(part)] +=
            std::chrono::duration<double>(now - last).count();
        last = now;
    };

    while (result.metrics.frames < cfg.sweep.maxFrames) {
        stages.channel->advanceFrame(rng);
        mark(Part::Channel);

        const auto bitsPerSym = static_cast<std::size_t>(bitsPerSymbol(currentModulation));
        const auto frameBits = dataCount * bitsPerSym;
        const std::span<std::uint8_t> txBits = ws.txBits().first(frameBits);
        source.fillFrame(rng, txBits);
        mark(Part::Bits);

        IModulator& modulator =
            *stages.modulators[static_cast<std::size_t>(modulationIndex(currentModulation))];
        modulator.map(txBits, ws.dataSymbols());
        mark(Part::Mapping);

        stages.ofdmTx->buildGrid(ws.dataSymbols(), ws.txGrid());
        stages.ofdmTx->modulate(ws.txGrid(), ws.txTime());
        mark(Part::Transmitter);

        stages.channel->apply(ws.txTime(), ws.rxTime());
        mark(Part::Channel);

        rng.addCawgn(ws.rxTime(), sigma2);
        mark(Part::Noise);

        stages.ofdmRx->demodulate(ws.rxTime(), ws.rxGrid());
        mark(Part::Receiver);

        stages.estimator->estimate(ws.rxGrid(), ws.channelEstimate());
        const double noiseVariance = stages.noiseEstimator->estimate(ws.rxGrid());
        mark(Part::Estimation);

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
        stages.equalizer->equalize(yData, hData, noiseVariance, ws.equalized(), ws.postSnr());
        mark(Part::Equaliser);

        const std::span<std::uint8_t> rxBits = ws.rxBits().first(frameBits);
        modulator.demapHard(ws.equalized(), rxBits);
        mark(Part::Decision);

        const FrameResult frameResult = source.countErrors(txBits, rxBits, currentModulation);
        result.metrics.add(frameResult);
        result.usage[static_cast<std::size_t>(modulationIndex(currentModulation))] += 1;
        mark(Part::ErrorCount);

        const Modulation decision = stages.policy->select(ws.postSnr());
        const Modulation nextModulation =
            fixedPolicy ? currentModulation : feedback->pushAndPop(decision);
        if (nextModulation != currentModulation) ++result.metrics.switches;
        currentModulation = nextModulation;
        mark(Part::Select);

        if (result.metrics.frames >= cfg.sweep.minFrames &&
            result.metrics.packetErrors >= cfg.sweep.minPacketErrors) {
            break;
        }
    }
    return result;
}

std::vector<PointResult> runWhole(const ConfigPtr& cfg, const std::vector<double>& points,
                                  double& wholeSeconds) {
    std::vector<PointResult> results;
    results.reserve(points.size());
    for (std::size_t p = 0; p < points.size(); ++p) {
        Stages stages = makeStages(*cfg, points[p]);
        LinkSimulator simulator(cfg, std::move(stages));
        const auto start = Clock::now();
        PointResult result = simulator.runPoint(points[p], static_cast<std::uint64_t>(p));
        const auto stop = Clock::now();
        wholeSeconds += std::chrono::duration<double>(stop - start).count();
        results.push_back(std::move(result));
    }
    return results;
}

std::vector<PointResult> runParts(const ConfigPtr& cfg, const std::vector<double>& points,
                                  std::array<double, kNumParts>& seconds) {
    std::vector<PointResult> results;
    results.reserve(points.size());
    for (std::size_t p = 0; p < points.size(); ++p) {
        results.push_back(runPartsPoint(cfg, points[p], static_cast<std::uint64_t>(p), seconds));
    }
    return results;
}

bool parseRepetitions(const char* text, std::uint64_t& repetitions) {
    const std::string value(text);
    if (value.empty()) return false;
    for (const char ch : value) {
        if (ch < '0' || ch > '9') return false;
    }
    std::uint64_t parsed = 0;
    const char* begin = value.data();
    const char* end = begin + value.size();
    const auto result = std::from_chars(begin, end, parsed);
    if (result.ec != std::errc{} || result.ptr != end || parsed == 0) return false;
    repetitions = parsed;
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 3) {
            std::fprintf(stderr, "usage: bench_stages CONFIG.json REPETITIONS\n");
            return 2;
        }
        std::uint64_t repetitions = 0;
        if (!parseRepetitions(argv[2], repetitions)) {
            std::fprintf(stderr, "error: invalid number of repetitions '%s'\n", argv[2]);
            return 2;
        }
        const ConfigPtr cfg = loadConfig(argv[1]);
        if (cfg->la.policy == "threshold" && cfg->la.feedbackDelayFrames == 0) {
            std::fprintf(stderr,
                         "error: policy 'threshold' with feedback_delay_frames = 0 is not supported\n");
            return 2;
        }

        const std::vector<double> points = snrPoints(*cfg);
        std::vector<Row> rows;
        for (std::uint64_t repetition = 1; repetition <= repetitions; ++repetition) {
            double wholeSeconds = 0.0;
            std::array<double, kNumParts> partSeconds{};
            std::vector<PointResult> whole;
            std::vector<PointResult> parts;
            if (repetition % 2 == 1) {
                whole = runWhole(cfg, points, wholeSeconds);
                parts = runParts(cfg, points, partSeconds);
            } else {
                parts = runParts(cfg, points, partSeconds);
                whole = runWhole(cfg, points, wholeSeconds);
            }
            if (whole.size() != parts.size()) {
                throw std::logic_error("the two runs have different numbers of SNR points");
            }
            std::int64_t totalFrames = 0;
            for (std::size_t p = 0; p < points.size(); ++p) {
                compareResults(points[p], whole[p], parts[p]);
                totalFrames += parts[p].metrics.frames;
            }
            rows.push_back(Row{repetition, "whole", totalFrames, wholeSeconds});
            for (std::size_t part = 0; part < kNumParts; ++part) {
                rows.push_back(Row{repetition, kPartNames[part], totalFrames, partSeconds[part]});
            }
        }

        std::printf("repetition,part,frames,seconds\n");
        for (const Row& row : rows) {
            std::printf("%llu,%s,%lld,%.9f\n", static_cast<unsigned long long>(row.repetition),
                        row.part, static_cast<long long>(row.frames), row.seconds);
        }
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "error: %s\n", error.what());
        return 2;
    }
}
