// Print activity 2.5 results from the input fields of tests/golden/awgn.json for comparison with Python.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "ofdm/channel/awgn_channel.hpp"
#include "ofdm/core/config.hpp"
#include "ofdm/core/conventions.hpp"
#include "ofdm/core/rng.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/phy/bit_source.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/phy/ofdm_demodulator.hpp"
#include "ofdm/phy/ofdm_modulator.hpp"
#include "ofdm/phy/qam_modulator.hpp"
#include "ofdm/sim/metrics.hpp"

namespace {

using namespace ofdm;
using json = nlohmann::json;

void printNumber(double value) { std::printf("%.17g", value); }

void printComplexLine(const char* kind, const std::string& name, std::size_t index, const cf64& value) {
    std::printf("%s %s %zu ", kind, name.c_str(), index);
    printNumber(value.real());
    std::printf(" ");
    printNumber(value.imag());
    std::printf("\n");
}

OfdmParams paramsFromGolden(const json& entry) {
    OfdmParams p;
    p.nFft = entry.at("n_fft").get<int>();
    p.nActiveSubcarriers = entry.at("n_active").get<int>();
    p.nCp = entry.at("n_cp").get<int>();
    p.nSymbolsPerFrame = entry.at("n_symbols").get<int>();
    p.pilotSpacing = entry.at("pilot_spacing").get<int>();
    return p;
}

std::size_t nonNegativeInt(const json& entry, const char* key) {
    const int value = entry.at(key).get<int>();
    if (value < 0) throw std::runtime_error(std::string("negative ") + key + " in input");
    return static_cast<std::size_t>(value);
}

struct RunResult {
    std::vector<FrameResult> frames;
    CVec lastData;
};

RunResult runChain(const FrameLayout& layout, const PacketParams& packet, Modulation modulation,
                   std::size_t frameCount, std::uint64_t seed, std::uint64_t stream, double variance,
                   bool addNoise) {
    const OfdmModulator tx(layout);
    const OfdmDemodulator rx(layout);
    AwgnChannel channel;
    const BitSource source(packet);
    const QamModulator qam(modulation);

    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
    const auto k = static_cast<std::size_t>(qam.bitsPerSymbol());
    const auto frameBits = dataCount * k;
    const auto gridCount = nSymbols * nFft;
    const auto timeCount = static_cast<std::size_t>(layout.samplesPerFrame());

    Bits sent(frameBits, 0);
    Bits decided(frameBits, 0);
    CVec dataTx(dataCount, cf64{0.0, 0.0});
    CVec dataRx(dataCount, cf64{0.0, 0.0});
    CVec gridTx(gridCount, cf64{0.0, 0.0});
    CVec gridRx(gridCount, cf64{0.0, 0.0});
    CVec time(timeCount, cf64{0.0, 0.0});
    CVec received(timeCount, cf64{0.0, 0.0});
    Rng rng(seed, stream);

    RunResult out;
    out.frames.reserve(frameCount);
    for (std::size_t frame = 0; frame < frameCount; ++frame) {
        channel.advanceFrame(rng);
        source.fillFrame(rng, sent);
        qam.map(sent, dataTx);
        tx.buildGrid(dataTx, gridTx);
        tx.modulate(gridTx, time);
        channel.apply(time, received);
        if (addNoise) rng.addCawgn(received, variance);
        rx.demodulate(received, gridRx);
        extractData(layout, gridRx, dataRx);
        qam.demapHard(dataRx, decided);
        out.frames.push_back(source.countErrors(sent, decided, modulation));
        out.lastData = dataRx;
    }
    return out;
}

void printVariances(const json& input) {
    std::size_t index = 0;
    for (const auto& entry : input.at("variances")) {
        const double value = conv::noiseVarianceFromSnrDb(entry.at("snr_db").get<double>());
        std::printf("variance %zu ", index);
        printNumber(value);
        std::printf("\n");
        ++index;
    }
}

void printNoise(const json& input) {
    for (const auto& entry : input.at("noise")) {
        const std::string name = entry.at("name").get<std::string>();
        const auto seed = entry.at("seed").get<std::uint64_t>();
        const auto stream = entry.at("stream").get<std::uint64_t>();
        const auto skipBits = nonNegativeInt(entry, "skip_bits");
        const auto count = nonNegativeInt(entry, "count");
        Bits skip(skipBits, 0);
        Rng rng(seed, stream);
        rng.bits(skip);
        CVec noise(count, cf64{0.0, 0.0});
        rng.addCawgn(noise, entry.at("variance").get<double>());
        for (std::size_t i = 0; i < noise.size(); ++i) {
            printComplexLine("noise", name, i, noise[i]);
        }
    }
}

void printOverhead(const json& input) {
    for (const auto& entry : input.at("overhead")) {
        const std::string name = entry.at("name").get<std::string>();
        SimConfig cfg;
        cfg.ofdm = paramsFromGolden(entry);
        cfg.ofdm.subcarrierSpacingHz = entry.at("spacing_hz").get<double>();
        cfg.packet.payloadBitsPerPacket = entry.at("payload_bits").get<int>();
        const Derived derived = derive(cfg);
        const FrameLayout layout(cfg.ofdm);

        std::vector<Modulation> modulations;
        std::vector<std::pair<double, double>> metrics;
        for (const auto& resultEntry : entry.at("results")) {
            const Modulation modulation = static_cast<Modulation>(resultEntry.at("modulation").get<int>());
            modulations.push_back(modulation);
            const RunResult run =
                runChain(layout, cfg.packet, modulation, 10, 20261215, 500, 0.0, false);
            LinkMetrics lm;
            for (const FrameResult& frame : run.frames) lm.add(frame);
            metrics.emplace_back(lm.goodputBps(derived.tFrameS),
                                 lm.spectralEfficiency(derived.tFrameS, derived.occupiedBwHz));
        }

        std::printf("efficiency %s ", name.c_str());
        printNumber(derived.efficiency);
        std::printf("\n");
        for (std::size_t i = 0; i < modulations.size(); ++i) {
            std::printf("goodput %s %d ", name.c_str(), order(modulations[i]));
            printNumber(metrics[i].first);
            std::printf("\n");
        }
        for (std::size_t i = 0; i < modulations.size(); ++i) {
            std::printf("spectral %s %d ", name.c_str(), order(modulations[i]));
            printNumber(metrics[i].second);
            std::printf("\n");
        }
    }
}

void printFrames(const json& input) {
    for (const auto& entry : input.at("frames")) {
        const std::string name = entry.at("name").get<std::string>();
        const OfdmParams params = paramsFromGolden(entry);
        const FrameLayout layout(params);
        PacketParams packet;
        packet.payloadBitsPerPacket = entry.at("payload_bits").get<int>();
        const Modulation modulation = static_cast<Modulation>(entry.at("modulation").get<int>());
        const auto frameBits = nonNegativeInt(entry, "frame_bits");
        const auto derivedFrameBits = static_cast<std::size_t>(layout.dataRePerFrame()) *
                                      static_cast<std::size_t>(bitsPerSymbol(modulation));
        if (frameBits != derivedFrameBits) {
            throw std::runtime_error("frame_bits does not match the layout and modulation");
        }
        const auto frameCount = nonNegativeInt(entry, "frame_count");
        const double variance = conv::noiseVarianceFromSnrDb(entry.at("snr_db").get<double>());
        const RunResult run =
            runChain(layout, packet, modulation, frameCount,
                     entry.at("seed").get<std::uint64_t>(), entry.at("stream").get<std::uint64_t>(), variance,
                     true);

        for (std::size_t i = 0; i < run.lastData.size(); ++i) {
            printComplexLine("received", name, i, run.lastData[i]);
        }
        for (std::size_t i = 0; i < run.frames.size(); ++i) {
            const FrameResult& r = run.frames[i];
            std::printf("count %s %zu bits=%lld bit_errors=%lld packets=%lld packet_errors=%lld "
                        "crc_failures=%lld good_payload_bits=%lld\n",
                        name.c_str(), i, static_cast<long long>(r.bits),
                        static_cast<long long>(r.bitErrors), static_cast<long long>(r.packets),
                        static_cast<long long>(r.packetErrors), static_cast<long long>(r.crcFailures),
                        static_cast<long long>(r.goodPayloadBits));
        }
    }
}

void printBer(const json& input) {
    SimConfig cfg;
    cfg.packet.payloadBitsPerPacket = 1024;
    const FrameLayout layout(cfg.ofdm);
    for (const auto& entry : input.at("ber_points")) {
        const Modulation modulation = static_cast<Modulation>(entry.at("modulation").get<int>());
        const double snrDb = entry.at("snr_db").get<double>();
        const auto frameCount = nonNegativeInt(entry, "frame_count");
        const double variance = conv::noiseVarianceFromSnrDb(snrDb);
        const RunResult run =
            runChain(layout, cfg.packet, modulation, frameCount,
                     entry.at("seed").get<std::uint64_t>(), entry.at("stream").get<std::uint64_t>(), variance,
                     true);
        LinkMetrics lm;
        for (const FrameResult& frame : run.frames) lm.add(frame);
        std::printf("ber %d ", order(modulation));
        printNumber(snrDb);
        std::printf(" %lld %lld\n", static_cast<long long>(lm.bits), static_cast<long long>(lm.bitErrors));
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 3) {
            std::fprintf(stderr, "usage: dump_2_5 values|ber <golden.json>\n");
            return 2;
        }
        const std::string mode = argv[1];
        if (mode != "values" && mode != "ber") {
            std::fprintf(stderr, "error: unknown mode '%s'\n", mode.c_str());
            return 2;
        }
        std::ifstream in(argv[2]);
        if (!in) {
            std::fprintf(stderr, "cannot open input file '%s'\n", argv[2]);
            return 2;
        }
        json input;
        in >> input;

        if (mode == "values") {
            printVariances(input);
            printNoise(input);
            printOverhead(input);
            printFrames(input);
        } else {
            printBer(input);
        }
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 2;
    }
}
