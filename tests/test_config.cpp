// Unit tests for configuration parsing, validation and derived quantities (DP2). Spec: sections 4, 8, 9.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "ofdm/core/config.hpp"

namespace ofdm {
namespace {

using json = nlohmann::json;

std::string sourcePath(const std::string& rel) { return std::string(OFDM_SOURCE_DIR) + "/" + rel; }

json loadJsonFile(const std::string& rel) {
    std::ifstream in(sourcePath(rel));
    EXPECT_TRUE(in.good()) << rel;
    json j;
    in >> j;
    return j;
}

void expectRel(double actual, double expected, double relTol = 1e-12) {
    EXPECT_LE(std::abs(actual - expected), relTol * std::abs(expected)) << "actual=" << actual << " expected=" << expected;
}

void expectDerivedDefault(const Derived& d) {
    const double fs = 3.84e6;
    const double tFrame = 14.0 * 274.0 / fs;
    expectRel(d.fsHz, fs);
    expectRel(d.tsS, 1.0 / fs);
    expectRel(d.tUsefulS, 256.0 / fs);
    expectRel(d.tCpS, 18.0 / fs);
    expectRel(d.tSymbolS, 274.0 / fs);
    expectRel(d.tFrameS, tFrame);
    expectRel(d.occupiedBwHz, 3.0e6);
    EXPECT_EQ(d.nPilot, 25);
    EXPECT_EQ(d.nData, 175);
    EXPECT_EQ(d.nNull, 56);
    EXPECT_EQ(d.dataRePerFrame, 2450);
    expectRel(d.efficiency, (175.0 / 200.0) * (256.0 / 274.0));
    expectRel(d.rho, 0.9523187909404301);
    EXPECT_EQ(d.channelMaxDelay, 2);

    ASSERT_EQ(d.perMod.size(), 3u);
    const int bits[3] = {4900, 9800, 14700};
    const int packets[3] = {4, 9, 14};
    const int padding[3] = {740, 440, 140};
    const Modulation mods[3] = {Modulation::QPSK, Modulation::QAM16, Modulation::QAM64};
    for (std::size_t i = 0; i < 3; ++i) {
        EXPECT_EQ(d.perMod[i].m, mods[i]);
        EXPECT_EQ(d.perMod[i].bitsPerFrame, bits[i]);
        EXPECT_EQ(d.perMod[i].packetsPerFrame, packets[i]);
        EXPECT_EQ(d.perMod[i].paddingBits, padding[i]);
        const double goodput = static_cast<double>(packets[i]) * 1024.0 / tFrame;
        expectRel(d.perMod[i].peakGoodputBps, goodput);
        expectRel(d.perMod[i].peakSe, goodput / 3.0e6);
    }
}

TEST(Config, ShippedConfigsValid) {
    EXPECT_NO_THROW(static_cast<void>(loadConfig(sourcePath("configs/default.json"))));
    EXPECT_NO_THROW(static_cast<void>(loadConfig(sourcePath("configs/demo.json"))));
}

TEST(Config, Phase3ConfigsValid) {
    const std::filesystem::path dir = sourcePath("configs/phase3");
    std::vector<std::string> names;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        if (entry.is_regular_file() && entry.path().extension() == ".json") {
            names.push_back(entry.path().stem().string());
        }
    }
    std::sort(names.begin(), names.end());
    ASSERT_EQ(names.size(), 17u) << "configs/phase3/*.json";
    for (const std::string& name : names) {
        const ConfigPtr cfg = loadConfig(dir / (name + ".json"));
        EXPECT_EQ(cfg->profile, name) << name;
    }
}

TEST(Config, Phase4ConfigsValid) {
    const std::filesystem::path dir = sourcePath("configs/phase4");
    std::vector<std::string> names;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        if (entry.is_regular_file() && entry.path().extension() == ".json") {
            names.push_back(entry.path().stem().string());
        }
    }
    std::sort(names.begin(), names.end());
    ASSERT_EQ(names.size(), 10u) << "configs/phase4/*.json";
    for (const std::string& name : names) {
        const ConfigPtr cfg = loadConfig(dir / (name + ".json"));
        EXPECT_EQ(cfg->profile, name) << name;
    }
}

TEST(Config, Immutability) {
    static_assert(std::is_same_v<decltype(loadConfig(std::filesystem::path{})), std::shared_ptr<const SimConfig>>);
    SUCCEED();
}

TEST(Config, RoundTrip) {
    const ConfigPtr cfg = loadConfig(sourcePath("configs/default.json"));
    const json first = toJson(*cfg);
    const ConfigPtr again = configFromJson(first);
    EXPECT_EQ(toJson(*again), first);

    const ConfigPtr demo = loadConfig(sourcePath("configs/demo.json"));
    const json demoJson = toJson(*demo);
    EXPECT_EQ(toJson(*configFromJson(demoJson)), demoJson);
}

TEST(Config, DerivedDefault) {
    const ConfigPtr cfg = loadConfig(sourcePath("configs/default.json"));
    expectDerivedDefault(derive(*cfg));
}

TEST(Config, DerivedDemo) {
    const ConfigPtr cfg = loadConfig(sourcePath("configs/demo.json"));
    const Derived d = derive(*cfg);
    const double fs = 0.96e6;
    const double tFrame = 14.0 * 80.0 / fs;
    expectRel(d.fsHz, fs);
    expectRel(d.tFrameS, tFrame);
    EXPECT_EQ(d.nPilot, 13);
    EXPECT_EQ(d.nData, 39);
    EXPECT_EQ(d.nNull, 12);
    EXPECT_EQ(d.dataRePerFrame, 546);
    expectRel(d.efficiency, 0.6);
    EXPECT_EQ(d.channelMaxDelay, 1);
    expectRel(d.rho, 0.9352505570608636);

    ASSERT_EQ(d.perMod.size(), 3u);
    const int bits[3] = {1092, 2184, 3276};
    const int packets[3] = {1, 2, 3};
    const int padding[3] = {52, 104, 156};
    for (std::size_t i = 0; i < 3; ++i) {
        EXPECT_EQ(d.perMod[i].bitsPerFrame, bits[i]);
        EXPECT_EQ(d.perMod[i].packetsPerFrame, packets[i]);
        EXPECT_EQ(d.perMod[i].paddingBits, padding[i]);
        const double goodput = static_cast<double>(packets[i]) * 1024.0 / tFrame;
        expectRel(d.perMod[i].peakGoodputBps, goodput);
        expectRel(d.perMod[i].peakSe, goodput / 0.78e6);
    }
}

TEST(Config, SnrPoints) {
    const ConfigPtr demo = loadConfig(sourcePath("configs/demo.json"));
    const std::vector<double> pts = snrPoints(*demo);
    ASSERT_EQ(pts.size(), 11u);
    EXPECT_DOUBLE_EQ(pts.front(), 0.0);
    EXPECT_DOUBLE_EQ(pts.back(), 30.0);
    EXPECT_DOUBLE_EQ(pts[1], 3.0);
}

struct RejectCase {
    std::string name;
    std::vector<std::pair<std::string, json>> patches;
    std::string rule;
};

class ConfigReject : public ::testing::TestWithParam<RejectCase> {};

TEST_P(ConfigReject, ThrowsWithRuleId) {
    json j = loadJsonFile("configs/default.json");
    for (const auto& [pointer, value] : GetParam().patches) {
        j[json::json_pointer(pointer)] = value;
    }
    try {
        const ConfigPtr cfg = configFromJson(j);
        FAIL() << "expected ConfigError (" << GetParam().rule << ") for " << GetParam().name;
    } catch (const ConfigError& e) {
        const std::string msg = e.what();
        const std::string tag = "[" + GetParam().rule + "]";
        EXPECT_NE(msg.find(tag), std::string::npos) << msg;
    }
}

INSTANTIATE_TEST_SUITE_P(
    Rules, ConfigReject,
    ::testing::Values(
        RejectCase{"V1_nfft", {{"/ofdm/n_fft", 8}}, "V1"},
        RejectCase{"V2_odd", {{"/ofdm/n_active_subcarriers", 201}}, "V2"},
        RejectCase{"V2_large", {{"/ofdm/n_active_subcarriers", 256}}, "V2"},
        RejectCase{"V3_neg_cp", {{"/ofdm/n_cp", -1}}, "V3"},
        RejectCase{"V4_zero_symbols", {{"/ofdm/n_symbols_per_frame", 0}}, "V4"},
        RejectCase{"V5_pilot_spacing", {{"/ofdm/pilot_spacing", 200}}, "V5"},
        RejectCase{"V6_zero_spacing", {{"/ofdm/subcarrier_spacing_hz", 0.0}}, "V6"},
        RejectCase{"V7_payload", {{"/packet/payload_bits_per_packet", 1001}}, "V7"},
        RejectCase{"V8_too_big_payload", {{"/packet/payload_bits_per_packet", 8000}}, "V8"},
        RejectCase{"V9_pdp", {{"/channel/pdp", "XYZ"}}, "V9"},
        RejectCase{"V10_etu_cp", {{"/channel/pdp", "ETU"}}, "V10"},
        RejectCase{"V11_sampling", {{"/channel/pdp", "EVA"}, {"/ofdm/pilot_spacing", 32}}, "V11"},
        RejectCase{"V12_equalizer", {{"/receiver/equalizer", "magic"}}, "V12"},
        RejectCase{"V13_target_per", {{"/link_adaptation/target_per", 1.5}}, "V13"},
        RejectCase{"V14_snr_order", {{"/sweep/snr_db", json::array({10.0, 0.0, 1.0})}}, "V14"}),
    [](const ::testing::TestParamInfo<RejectCase>& tc) { return tc.param.name; });

TEST(Config, UnknownKey) {
    json j = loadJsonFile("configs/default.json");
    j["ofdm"]["n_cp_len"] = 18;
    try {
        const ConfigPtr cfg = configFromJson(j);
        FAIL() << "expected ConfigError";
    } catch (const ConfigError& e) {
        EXPECT_NE(std::string(e.what()).find("unknown key 'ofdm.n_cp_len'"), std::string::npos) << e.what();
    }
}

TEST(Config, TypeError) {
    json j = loadJsonFile("configs/default.json");
    j["ofdm"]["n_fft"] = "256";
    EXPECT_THROW(static_cast<void>(configFromJson(j)), ConfigError);
}

TEST(Config, MissingFileAndMalformedJson) {
    EXPECT_THROW(static_cast<void>(loadConfig(sourcePath("tests/data/does_not_exist.json"))), ConfigError);
    EXPECT_THROW(static_cast<void>(loadConfig(sourcePath("tests/data/not_json.json"))), ConfigError);
    EXPECT_THROW(static_cast<void>(loadConfig(sourcePath("tests/data/unknown_key.json"))), ConfigError);
}

TEST(Config, AllowIsi) {
    json j = loadJsonFile("configs/default.json");
    j["channel"]["pdp"] = "ETU";
    j["channel"]["allow_isi"] = true;
    EXPECT_NO_THROW(static_cast<void>(configFromJson(j)));
}

}  // namespace
}  // namespace ofdm
