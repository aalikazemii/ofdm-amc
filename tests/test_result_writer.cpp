// Unit tests for the Wilson interval and result files.
// Spec: section 6, activity 2.7; [MET-1..3], [MC-2].
#include <gtest/gtest.h>

#include <bit>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "ofdm/core/config.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/sim/link_simulator.hpp"
#include "ofdm/sim/metrics.hpp"
#include "ofdm/sim/result_writer.hpp"

namespace ofdm {
namespace {

using json = nlohmann::json;

class TempDir {
public:
    explicit TempDir(const std::string& label) {
        std::random_device device;
        for (int attempt = 0; attempt < 100; ++attempt) {
            const std::filesystem::path candidate =
                std::filesystem::temp_directory_path() /
                ("ofdm_amc_" + label + "_" + std::to_string(device()));
            std::error_code ec;
            if (std::filesystem::create_directories(candidate, ec) && !ec) {
                path_ = candidate;
                return;
            }
        }
        throw std::runtime_error("TempDir: cannot create a temporary folder");
    }

    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }

    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    const std::filesystem::path& path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
};

SimConfig configWithOutput(const std::filesystem::path& outputDir, const std::string& profile) {
    SimConfig cfg;
    cfg.profile = profile;
    cfg.outputDir = outputDir.string();
    return cfg;
}

std::string readFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    EXPECT_TRUE(in.good()) << path;
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::vector<std::string> splitLines(const std::string& content) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (start < content.size()) {
        const std::size_t pos = content.find('\n', start);
        if (pos == std::string::npos) {
            lines.push_back(content.substr(start));
            break;
        }
        lines.push_back(content.substr(start, pos - start));
        start = pos + 1;
    }
    return lines;
}

std::vector<std::string> splitFields(const std::string& line) {
    std::vector<std::string> fields;
    std::size_t start = 0;
    while (true) {
        const std::size_t pos = line.find(',', start);
        if (pos == std::string::npos) {
            fields.push_back(line.substr(start));
            break;
        }
        fields.push_back(line.substr(start, pos - start));
        start = pos + 1;
    }
    return fields;
}

double parseDouble(const std::string& text) {
    double value = 0.0;
    const char* first = text.data();
    const char* last = first + text.size();
    const auto result = std::from_chars(first, last, value);
    EXPECT_EQ(result.ec, std::errc{}) << text;
    EXPECT_EQ(result.ptr, last) << text;
    return value;
}

void expectBitEqual(double actual, double expected) {
    EXPECT_EQ(std::bit_cast<std::uint64_t>(actual), std::bit_cast<std::uint64_t>(expected));
}

PointResult makePoint(double snrDb, std::int64_t frames, std::int64_t bits, std::int64_t bitErrors,
                      std::int64_t packets, std::int64_t packetErrors, std::int64_t goodPayloadBits,
                      std::int64_t switches, std::int64_t qpsk, std::int64_t qam16, std::int64_t qam64) {
    PointResult result;
    result.snrDb = snrDb;
    result.metrics.frames = frames;
    result.metrics.bits = bits;
    result.metrics.bitErrors = bitErrors;
    result.metrics.packets = packets;
    result.metrics.packetErrors = packetErrors;
    result.metrics.goodPayloadBits = goodPayloadBits;
    result.metrics.switches = switches;
    result.usage = {qpsk, qam16, qam64};
    return result;
}

TEST(ResultWriter, Wilson) {
    const Interval middle = wilsonInterval(30, 1000);
    EXPECT_NEAR(middle.low, 0.021094, 1e-6);
    EXPECT_NEAR(middle.high, 0.042504, 1e-6);

    const Interval none = wilsonInterval(0, 1000);
    EXPECT_DOUBLE_EQ(none.low, 0.0);
    EXPECT_NEAR(none.high, 0.003827, 1e-6);

    const Interval all = wilsonInterval(1000, 1000);
    EXPECT_DOUBLE_EQ(all.high, 1.0);
    EXPECT_GE(all.low, 0.0);
    EXPECT_LE(all.low, 1.0);

    const Interval empty = wilsonInterval(0, 0);
    EXPECT_DOUBLE_EQ(empty.low, 0.0);
    EXPECT_DOUBLE_EQ(empty.high, 1.0);

    EXPECT_THROW(static_cast<void>(wilsonInterval(-1, 10)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(wilsonInterval(0, -1)), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(wilsonInterval(2, 1)), std::invalid_argument);
}

TEST(ResultWriter, HeaderAndRows) {
    const TempDir temp("header");
    const SimConfig cfg = configWithOutput(temp.path() / "out", "header_profile");
    ResultWriter writer(cfg);
    writer.addPoint(makePoint(4.0, 5, 5200, 289, 5, 5, 0, 0, 5, 0, 0));
    writer.addPoint(makePoint(13.0, 12, 12480, 0, 12, 0, 12288, 1, 4, 5, 3));

    const std::string content = readFile(writer.csvPath());
    EXPECT_EQ(content.find('\r'), std::string::npos);
    const std::vector<std::string> lines = splitLines(content);
    ASSERT_EQ(lines.size(), 3u);
    const std::string header =
        "snr_db,frames,bits,bit_errors,ber,packets,packet_errors,per,per_ci_low,per_ci_high,"
        "goodput_bps,spectral_efficiency,frames_qpsk,frames_16qam,frames_64qam,modulation_changes";
    EXPECT_EQ(lines[0], header);
    for (const std::string& line : lines) {
        EXPECT_EQ(splitFields(line).size(), 16u);
    }
    EXPECT_EQ(content.back(), '\n');
}

TEST(ResultWriter, NumbersReadBackExactly) {
    const TempDir temp("roundtrip");
    const SimConfig cfg = configWithOutput(temp.path() / "out", "roundtrip");
    const std::vector<PointResult> points = {
        makePoint(4.0 / 3.0, 7, 12345, 67, 11, 3, 2222, 2, 3, 2, 2),
        makePoint(0.1 + 0.2, 1, 5, 5, 1, 1, 0, 0, 1, 0, 0),
    };

    ResultWriter writer(cfg);
    for (const PointResult& point : points) writer.addPoint(point);

    const Derived derived = derive(cfg);
    const std::vector<std::string> lines = splitLines(readFile(writer.csvPath()));
    ASSERT_EQ(lines.size(), points.size() + 1);

    for (std::size_t i = 0; i < points.size(); ++i) {
        const PointResult& point = points[i];
        const Interval interval = wilsonInterval(point.metrics.packetErrors, point.metrics.packets);
        const std::vector<std::string> fields = splitFields(lines[i + 1]);
        ASSERT_EQ(fields.size(), 16u) << "point " << i;
        const double expected[] = {
            point.snrDb,
            point.metrics.ber(),
            point.metrics.per(),
            interval.low,
            interval.high,
            point.metrics.goodputBps(derived.tFrameS),
            point.metrics.spectralEfficiency(derived.tFrameS, derived.occupiedBwHz),
        };
        const std::size_t columns[] = {0, 4, 7, 8, 9, 10, 11};
        for (std::size_t d = 0; d < 7; ++d) {
            const double actual = parseDouble(fields[columns[d]]);
            expectBitEqual(actual, expected[d]);
        }
    }
}

TEST(ResultWriter, SameResultsSameBytes) {
    const TempDir temp("samebytes");
    const std::vector<PointResult> points = {
        makePoint(4.0, 5, 5200, 289, 5, 5, 0, 0, 5, 0, 0),
        makePoint(10.0, 9, 9360, 6, 9, 5, 4096, 2, 4, 3, 2),
        makePoint(13.0, 12, 12480, 0, 12, 0, 12288, 0, 12, 0, 0),
    };

    const SimConfig cfg1 = configWithOutput(temp.path() / "one", "same_profile");
    ResultWriter writer1(cfg1);
    for (const PointResult& point : points) writer1.addPoint(point);

    const SimConfig cfg2 = configWithOutput(temp.path() / "two", "same_profile");
    ResultWriter writer2(cfg2);
    for (const PointResult& point : points) writer2.addPoint(point);

    EXPECT_EQ(readFile(writer1.csvPath()), readFile(writer2.csvPath()));
}

TEST(ResultWriter, RunInfo) {
    const TempDir temp("runinfo");
    const SimConfig cfg = configWithOutput(temp.path() / "out", "run_info_profile");
    ResultWriter writer(cfg);
    writer.addPoint(makePoint(4.0, 7, 7000, 10, 7, 2, 5000, 1, 7, 0, 0));
    writer.addPoint(makePoint(7.0, 5, 5000, 4, 5, 1, 4000, 0, 5, 0, 0));
    const std::string start = "2026-12-23T09:15:00Z";
    writer.writeRunInfo(2.0, start);

    const std::filesystem::path infoPath = temp.path() / "out" / "run_info_profile_run.json";
    ASSERT_TRUE(std::filesystem::is_regular_file(infoPath));
    json info;
    {
        std::ifstream in(infoPath);
        ASSERT_TRUE(in.good());
        in >> info;
    }
    for (const char* key : {"config", "program_version", "compiler", "start_time", "duration_s", "frames",
                            "frames_per_second"}) {
        EXPECT_TRUE(info.contains(key)) << key;
    }
    EXPECT_EQ(info.at("start_time").get<std::string>(), start);
    EXPECT_DOUBLE_EQ(info.at("duration_s").get<double>(), 2.0);
    EXPECT_EQ(info.at("frames").get<std::int64_t>(), 12);
    EXPECT_DOUBLE_EQ(info.at("frames_per_second").get<double>(), 6.0);
    EXPECT_FALSE(info.at("program_version").get<std::string>().empty());
    EXPECT_FALSE(info.at("compiler").get<std::string>().empty());

    const ConfigPtr parsed = configFromJson(info.at("config"));
    ASSERT_NE(parsed, nullptr);
    EXPECT_EQ(parsed->profile, cfg.profile);
    EXPECT_EQ(toJson(*parsed), info.at("config"));
}

TEST(ResultWriter, CreatesTheFolder) {
    const TempDir temp("createfolder");
    const std::filesystem::path outputDir = temp.path() / "nested" / "deeper";
    ASSERT_FALSE(std::filesystem::exists(outputDir));
    const SimConfig cfg = configWithOutput(outputDir, "nested");
    ResultWriter writer(cfg);
    EXPECT_TRUE(std::filesystem::is_directory(outputDir));
    EXPECT_EQ(writer.csvPath(), outputDir / "nested.csv");
    EXPECT_TRUE(std::filesystem::is_regular_file(writer.csvPath()));
}

TEST(ResultWriter, UnwritableFolderThrows) {
    const SimConfig cfg = configWithOutput("/dev/null/x", "unwritable");
    try {
        ResultWriter writer(cfg);
        FAIL() << "unwritable folder must throw";
    } catch (const std::runtime_error& e) {
        const std::string message = e.what();
        EXPECT_NE(message.find("/dev/null/x"), std::string::npos) << message;
    }
}

TEST(ResultWriter, BadProfileNameThrows) {
    const TempDir temp("badprofile");
    const std::filesystem::path outputDir = temp.path() / "never_created";
    const std::string profiles[] = {"a/b", "", "..", ".hidden", "bad name"};
    for (const std::string& profile : profiles) {
        const SimConfig cfg = configWithOutput(outputDir, profile);
        EXPECT_THROW(ResultWriter writer(cfg), ConfigError) << "profile='" << profile << "'";
    }
    EXPECT_FALSE(std::filesystem::exists(outputDir));
}

}  // namespace
}  // namespace ofdm
