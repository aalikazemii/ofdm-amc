// Print activity 2.4 results from the input fields of tests/golden/ofdm_rx.json for comparison with Python.
#include <algorithm>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "ofdm/core/config.hpp"
#include "ofdm/core/rng.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/phy/bit_source.hpp"
#include "ofdm/phy/frame_layout.hpp"
#include "ofdm/phy/ofdm_demodulator.hpp"
#include "ofdm/phy/ofdm_modulator.hpp"
#include "ofdm/phy/qam_modulator.hpp"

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

CVec parseComplexList(const json& list) {
    CVec values;
    values.reserve(list.size());
    for (const auto& pair : list) {
        values.emplace_back(pair.at(0).get<double>(), pair.at(1).get<double>());
    }
    return values;
}

void addDisturbance(CVec& time, double strength) {
    for (std::size_t i = 0; i < time.size(); ++i) {
        const auto n = static_cast<std::uint64_t>(i);
        const std::uint64_t n2 = n * n;
        const std::uint64_t n3 = n2 * n;
        const auto reInt = static_cast<std::int64_t>(n2 % 101u) - 50;
        const auto imInt = static_cast<std::int64_t>(n3 % 103u) - 51;
        const double re = strength * static_cast<double>(reInt) / 50.0;
        const double im = strength * static_cast<double>(imInt) / 50.0;
        time[i] += cf64{re, im};
    }
}

void printBits(const std::string& name, std::size_t first, const Bits& bits) {
    std::printf("bits %s %zu ", name.c_str(), first);
    for (std::size_t i = first; i < bits.size() && i < first + 64; ++i) {
        std::putchar(bits[i] != 0 ? '1' : '0');
    }
    std::putchar('\n');
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 2) {
            std::fprintf(stderr, "usage: dump_2_4 <golden.json>\n");
            return 2;
        }
        std::ifstream in(argv[1]);
        if (!in) {
            std::fprintf(stderr, "cannot open input file '%s'\n", argv[1]);
            return 2;
        }
        json input;
        in >> input;

        for (const auto& entry : input.at("raw")) {
            const std::string name = entry.at("name").get<std::string>();
            const OfdmParams params = paramsFromGolden(entry);
            FrameLayout layout(params);
            const OfdmDemodulator rx(layout);
            const CVec received = parseComplexList(entry.at("received"));
            const auto gridCount = static_cast<std::size_t>(layout.nSymbols()) *
                                   static_cast<std::size_t>(layout.nFft());
            if (received.size() != static_cast<std::size_t>(layout.samplesPerFrame())) {
                throw std::runtime_error("raw received length does not match samplesPerFrame()");
            }
            CVec grid(gridCount, cf64{0.0, 0.0});
            rx.demodulate(received, grid);
            for (std::size_t i = 0; i < grid.size(); ++i) {
                printComplexLine("raw", name, i, grid[i]);
            }
        }

        for (const auto& entry : input.at("frames")) {
            const std::string name = entry.at("name").get<std::string>();
            const OfdmParams params = paramsFromGolden(entry);
            FrameLayout layout(params);
            const OfdmModulator tx(layout);
            const OfdmDemodulator rx(layout);

            PacketParams packet;
            packet.payloadBitsPerPacket = entry.at("payload_bits").get<int>();
            const BitSource source(packet);
            const auto seed = entry.at("seed").get<std::uint64_t>();
            const auto stream = entry.at("stream").get<std::uint64_t>();
            const int frameBitsInt = entry.at("frame_bits").get<int>();
            if (frameBitsInt < 0) throw std::runtime_error("negative frame_bits in input");
            const auto frameBits = static_cast<std::size_t>(frameBitsInt);
            Bits sent(frameBits, 0);
            Rng rng(seed, stream);
            source.fillFrame(rng, sent);

            const QamModulator qam(static_cast<Modulation>(entry.at("modulation").get<int>()));
            const auto k = static_cast<std::size_t>(qam.bitsPerSymbol());
            if (sent.size() % k != 0) {
                throw std::runtime_error("frame_bits is not a multiple of the modulation order");
            }
            const auto dataCount = sent.size() / k;
            if (dataCount != static_cast<std::size_t>(layout.dataRePerFrame())) {
                throw std::runtime_error("frame_bits does not match dataRePerFrame()");
            }
            CVec dataTx(dataCount, cf64{0.0, 0.0});
            qam.map(sent, dataTx);

            const auto nFft = static_cast<std::size_t>(layout.nFft());
            const auto nSymbols = static_cast<std::size_t>(layout.nSymbols());
            CVec gridTx(nSymbols * nFft, cf64{0.0, 0.0});
            tx.buildGrid(dataTx, gridTx);
            CVec time(static_cast<std::size_t>(layout.samplesPerFrame()), cf64{0.0, 0.0});
            tx.modulate(gridTx, time);
            addDisturbance(time, entry.at("strength").get<double>());

            CVec gridRx(nSymbols * nFft, cf64{0.0, 0.0});
            rx.demodulate(time, gridRx);
            CVec dataRx(dataCount, cf64{0.0, 0.0});
            extractData(layout, gridRx, dataRx);
            Bits decided(sent.size(), 0);
            qam.demapHard(dataRx, decided);
            const FrameResult result = source.countErrors(sent, decided, qam.modulation());

            for (std::size_t i = 0; i < gridRx.size(); ++i) {
                printComplexLine("grid", name, i, gridRx[i]);
            }
            for (std::size_t i = 0; i < dataRx.size(); ++i) {
                printComplexLine("data", name, i, dataRx[i]);
            }
            for (std::size_t pos = 0; pos < decided.size(); pos += 64) {
                printBits(name, pos, decided);
            }
            std::printf("count %s bits=%lld bit_errors=%lld packets=%lld packet_errors=%lld crc_failures=%lld "
                        "good_payload_bits=%lld\n",
                        name.c_str(), static_cast<long long>(result.bits),
                        static_cast<long long>(result.bitErrors), static_cast<long long>(result.packets),
                        static_cast<long long>(result.packetErrors), static_cast<long long>(result.crcFailures),
                        static_cast<long long>(result.goodPayloadBits));
        }
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 2;
    }
}
