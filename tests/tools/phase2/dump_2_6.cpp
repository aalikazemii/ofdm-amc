// Print activity 2.6 results and channel statistics for comparison with Python.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "ofdm/channel/pdp.hpp"
#include "ofdm/channel/tdl_channel.hpp"
#include "ofdm/core/config.hpp"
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

void printStat(const std::string& name, double value) {
    std::printf("stat %s ", name.c_str());
    printNumber(value);
    std::printf("\n");
}

PowerDelayProfile profileFor(const std::string& name) {
    if (name == "EXP") return exponentialPdp(5, 1.5);
    return samplePdp3gpp(name, 3.84e6);
}

std::size_t nonNegativeInt(const json& entry, const char* key) {
    const int value = entry.at(key).get<int>();
    if (value < 0) throw std::runtime_error(std::string("negative ") + key + " in input");
    return static_cast<std::size_t>(value);
}

void sampleGains(const TdlChannel& channel, const PowerDelayProfile& pdp, std::span<const cf64> impulse,
                 std::span<cf64> output, std::span<cf64> gains) {
    channel.apply(impulse, output);
    for (std::size_t l = 0; l < pdp.delays.size(); ++l) {
        gains[l] = output[static_cast<std::size_t>(pdp.delays[l])];
    }
}

void divideDataByChannel(const FrameLayout& layout, std::span<cf64> data, std::span<const cf64> H) {
    const auto& active = layout.activeBins();
    const auto& dataPos = layout.dataPositions();
    const auto perSymbol = static_cast<std::size_t>(layout.dataRePerSymbol());
    for (std::size_t j = 0; j < data.size(); ++j) {
        const std::size_t dpos = j % perSymbol;
        const int logical = dataPos[dpos];
        const int bin = active[static_cast<std::size_t>(logical)];
        data[j] /= H[static_cast<std::size_t>(bin)];
    }
}

void printProfiles(const json& input) {
    for (const auto& entry : input.at("profiles")) {
        const std::string name = entry.at("name").get<std::string>();
        const PowerDelayProfile pdp = profileFor(name);
        for (std::size_t l = 0; l < pdp.delays.size(); ++l) {
            std::printf("profile %s %d ", name.c_str(), pdp.delays[l]);
            printNumber(pdp.powers[l]);
            std::printf("\n");
        }
    }
}

void printCorrelations(const json& input) {
    std::size_t index = 0;
    for (const auto& entry : input.at("correlations")) {
        const double dopplerHz = entry.at("doppler_hz").get<double>();
        const double frameTimeS = entry.at("frame_time_s").get<double>();
        const double rho = rhoFromDoppler(dopplerHz, frameTimeS);
        std::printf("rho %zu ", index);
        printNumber(rho);
        std::printf("\n");
        ++index;
    }
}

void printCases(const json& input) {
    for (const auto& entry : input.at("cases")) {
        const std::string name = entry.at("name").get<std::string>();
        const PowerDelayProfile pdp = profileFor(entry.at("profile").get<std::string>());
        const double rho = entry.at("rho").get<double>();

        OfdmParams ofdm;
        ofdm.nFft = entry.at("n_fft").get<int>();
        ofdm.nActiveSubcarriers = entry.at("n_active").get<int>();
        ofdm.nCp = entry.at("n_cp").get<int>();
        ofdm.nSymbolsPerFrame = entry.at("n_symbols").get<int>();
        ofdm.pilotSpacing = entry.at("pilot_spacing").get<int>();
        const FrameLayout layout(ofdm);
        PacketParams packet;
        packet.payloadBitsPerPacket = entry.at("payload_bits").get<int>();
        const Modulation modulation = static_cast<Modulation>(entry.at("modulation").get<int>());
        const auto seed = entry.at("seed").get<std::uint64_t>();
        const auto stream = entry.at("stream").get<std::uint64_t>();
        const auto frameCount = nonNegativeInt(entry, "frame_count");
        if (frameCount == 0) throw std::runtime_error("frame_count must be positive");
        const auto frameBits = nonNegativeInt(entry, "frame_bits");
        const auto derivedFrameBits = static_cast<std::size_t>(layout.dataRePerFrame()) *
                                      static_cast<std::size_t>(bitsPerSymbol(modulation));
        if (frameBits != derivedFrameBits) {
            throw std::runtime_error("frame_bits does not match the layout and modulation");
        }

        const auto nFft = static_cast<std::size_t>(layout.nFft());
        const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
        const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
        const auto gridCount = nSymbols * nFft;
        const auto timeCount = static_cast<std::size_t>(layout.samplesPerFrame());

        TdlChannel channel(pdp, rho);
        const OfdmModulator tx(layout);
        const OfdmDemodulator rx(layout);
        const BitSource source(packet);
        const QamModulator qam(modulation);
        Rng rng(seed, stream);

        Bits sent(frameBits, 0);
        Bits decided(frameBits, 0);
        CVec dataTx(dataCount, cf64{0.0, 0.0});
        CVec dataRx(dataCount, cf64{0.0, 0.0});
        CVec gridTx(gridCount, cf64{0.0, 0.0});
        CVec gridRx(gridCount, cf64{0.0, 0.0});
        CVec time(timeCount, cf64{0.0, 0.0});
        CVec received(timeCount, cf64{0.0, 0.0});
        CVec H(nFft, cf64{0.0, 0.0});
        CVec impulse(static_cast<std::size_t>(channel.maxDelay()) + 1, cf64{0.0, 0.0});
        impulse[0] = cf64{1.0, 0.0};
        CVec impulseOutput(impulse.size(), cf64{0.0, 0.0});
        CVec gains(pdp.delays.size(), cf64{0.0, 0.0});

        for (std::size_t frame = 0; frame < frameCount; ++frame) {
            channel.advanceFrame(rng);
            sampleGains(channel, pdp, impulse, impulseOutput, gains);
            for (std::size_t l = 0; l < gains.size(); ++l) {
                std::printf("gain %s %zu %d ", name.c_str(), frame, pdp.delays[l]);
                printNumber(gains[l].real());
                std::printf(" ");
                printNumber(gains[l].imag());
                std::printf("\n");
            }

            source.fillFrame(rng, sent);
            qam.map(sent, dataTx);
            tx.buildGrid(dataTx, gridTx);
            tx.modulate(gridTx, time);
            channel.apply(time, received);

            if (frame == frameCount - 1) {
                channel.frequencyResponse(H);
                for (std::size_t k = 0; k < nFft; ++k) {
                    printComplexLine("response", name, k, H[k]);
                }
                for (std::size_t i = 0; i < received.size(); ++i) {
                    printComplexLine("output", name, i, received[i]);
                }

                rx.demodulate(received, gridRx);
                extractData(layout, gridRx, dataRx);
                divideDataByChannel(layout, dataRx, H);
                qam.demapHard(dataRx, decided);
                const FrameResult result = source.countErrors(sent, decided, modulation);
                std::printf("count %s bits=%lld bit_errors=%lld packets=%lld packet_errors=%lld "
                            "crc_failures=%lld good_payload_bits=%lld\n",
                            name.c_str(), static_cast<long long>(result.bits),
                            static_cast<long long>(result.bitErrors), static_cast<long long>(result.packets),
                            static_cast<long long>(result.packetErrors),
                            static_cast<long long>(result.crcFailures),
                            static_cast<long long>(result.goodPayloadBits));
            }
        }
    }
}

void printValues(const json& input) {
    printProfiles(input);
    printCorrelations(input);
    printCases(input);
}

double fadingLoopBer(int nCp, std::uint64_t stream) {
    OfdmParams ofdm;
    ofdm.nCp = nCp;
    const FrameLayout layout(ofdm);
    const PacketParams packet;
    const PowerDelayProfile pdp = profileFor("EVA");
    TdlChannel channel(pdp, 0.0);
    const OfdmModulator tx(layout);
    const OfdmDemodulator rx(layout);
    const BitSource source(packet);
    const QamModulator qam(Modulation::QAM64);
    Rng rng(20261215, stream);

    const auto nFft = static_cast<std::size_t>(layout.nFft());
    const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
    const auto dataCount = static_cast<std::size_t>(layout.dataRePerFrame());
    const auto frameBits = dataCount * static_cast<std::size_t>(bitsPerSymbol(Modulation::QAM64));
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
    CVec H(nFft, cf64{0.0, 0.0});

    LinkMetrics metrics;
    constexpr std::size_t kFrames = 1000;
    for (std::size_t frame = 0; frame < kFrames; ++frame) {
        channel.advanceFrame(rng);
        source.fillFrame(rng, sent);
        qam.map(sent, dataTx);
        tx.buildGrid(dataTx, gridTx);
        tx.modulate(gridTx, time);
        channel.apply(time, received);
        rx.demodulate(received, gridRx);
        extractData(layout, gridRx, dataRx);
        channel.frequencyResponse(H);
        divideDataByChannel(layout, dataRx, H);
        qam.demapHard(dataRx, decided);
        metrics.add(source.countErrors(sent, decided, Modulation::QAM64));
    }
    return metrics.ber();
}

void printStats() {
    constexpr std::size_t kFrames = 100000;
    constexpr std::size_t kN = 256;
    const char* profileNames[] = {"EPA", "EVA"};
    const std::uint64_t profileStreams[] = {200, 201};
    for (std::size_t p = 0; p < 2; ++p) {
        const std::string profileName = profileNames[p];
        const PowerDelayProfile pdp = profileFor(profileName);
        TdlChannel channel(pdp, 0.0);
        Rng rng(20261215, profileStreams[p]);
        CVec H(kN, cf64{0.0, 0.0});
        CVec impulse(static_cast<std::size_t>(channel.maxDelay()) + 1, cf64{0.0, 0.0});
        impulse[0] = cf64{1.0, 0.0};
        CVec impulseOutput(impulse.size(), cf64{0.0, 0.0});
        CVec gains(pdp.delays.size(), cf64{0.0, 0.0});
        std::vector<double> binSum(kN, 0.0);
        std::vector<double> pathSum(pdp.delays.size(), 0.0);

        for (std::size_t frame = 0; frame < kFrames; ++frame) {
            channel.advanceFrame(rng);
            sampleGains(channel, pdp, impulse, impulseOutput, gains);
            channel.frequencyResponse(H);
            for (std::size_t k = 0; k < kN; ++k) binSum[k] += std::norm(H[k]);
            for (std::size_t l = 0; l < gains.size(); ++l) pathSum[l] += std::norm(gains[l]);
        }

        double gainLow = binSum[0] / static_cast<double>(kFrames);
        double gainHigh = gainLow;
        for (std::size_t k = 1; k < kN; ++k) {
            const double average = binSum[k] / static_cast<double>(kFrames);
            gainLow = std::min(gainLow, average);
            gainHigh = std::max(gainHigh, average);
        }
        printStat(profileName + "_gain_low", gainLow);
        printStat(profileName + "_gain_high", gainHigh);
        for (std::size_t l = 0; l < gains.size(); ++l) {
            printStat(profileName + "_power_" + std::to_string(pdp.delays[l]),
                      pathSum[l] / static_cast<double>(kFrames));
        }
    }

    const SimConfig defaults;
    const Derived derived = derive(defaults);
    const double dopplers[] = {5.0, 70.0, 300.0};
    const char* rhoNames[] = {"rho_5Hz", "rho_70Hz", "rho_300Hz"};
    const std::uint64_t rhoStreams[] = {210, 211, 212};
    const PowerDelayProfile epa = profileFor("EPA");
    for (std::size_t d = 0; d < 3; ++d) {
        const double rho = rhoFromDoppler(dopplers[d], derived.tFrameS);
        TdlChannel channel(epa, rho);
        Rng rng(20261215, rhoStreams[d]);
        CVec impulse(static_cast<std::size_t>(channel.maxDelay()) + 1, cf64{0.0, 0.0});
        impulse[0] = cf64{1.0, 0.0};
        CVec impulseOutput(impulse.size(), cf64{0.0, 0.0});
        CVec previous(epa.delays.size(), cf64{0.0, 0.0});
        CVec previous2(epa.delays.size(), cf64{0.0, 0.0});
        CVec current(epa.delays.size(), cf64{0.0, 0.0});

        channel.advanceFrame(rng);
        sampleGains(channel, epa, impulse, impulseOutput, previous);
        double numerator1 = 0.0;
        double denominator1 = 0.0;
        double numerator2 = 0.0;
        double denominator2 = 0.0;
        for (std::size_t frame = 1; frame < kFrames; ++frame) {
            channel.advanceFrame(rng);
            sampleGains(channel, epa, impulse, impulseOutput, current);
            for (std::size_t l = 0; l < current.size(); ++l) {
                numerator1 += std::real(current[l] * std::conj(previous[l]));
                denominator1 += std::norm(previous[l]);
                if (d == 1 && frame >= 2) {
                    numerator2 += std::real(current[l] * std::conj(previous2[l]));
                    denominator2 += std::norm(previous2[l]);
                }
            }
            for (std::size_t l = 0; l < current.size(); ++l) {
                previous2[l] = previous[l];
                previous[l] = current[l];
            }
        }
        printStat(rhoNames[d], numerator1 / denominator1);
        if (d == 1) printStat("rho2_70Hz", numerator2 / denominator2);
    }

    const char* berNames[] = {"ber_cp18", "ber_cp10", "ber_cp4"};
    const int cpLengths[] = {18, 10, 4};
    const std::uint64_t berStreams[] = {220, 221, 222};
    for (std::size_t i = 0; i < 3; ++i) {
        printStat(berNames[i], fadingLoopBer(cpLengths[i], berStreams[i]));
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 3) {
            std::fprintf(stderr, "usage: dump_2_6 values|stats <golden.json>\n");
            return 2;
        }
        const std::string mode = argv[1];
        if (mode != "values" && mode != "stats") {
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
            printValues(input);
        } else {
            printStats();
        }
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 2;
    }
}
