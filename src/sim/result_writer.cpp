// Wilson interval and CSV/JSON result files. Spec: [MET-1..3], [MC-2].
#include "ofdm/sim/result_writer.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <system_error>

#include <nlohmann/json.hpp>

#include "ofdm/core/config.hpp"
#include "ofdm/core/types.hpp"
#include "ofdm/sim/link_simulator.hpp"
#include "ofdm/sim/metrics.hpp"

#ifndef OFDM_PROGRAM_VERSION
#define OFDM_PROGRAM_VERSION "unknown"
#endif
#ifndef OFDM_COMPILER
#define OFDM_COMPILER "unknown"
#endif

namespace ofdm {
namespace {

constexpr double kWilsonZ = 1.96;
constexpr const char* kCsvHeader =
    "snr_db,frames,bits,bit_errors,ber,packets,packet_errors,per,per_ci_low,per_ci_high,"
    "goodput_bps,spectral_efficiency,frames_qpsk,frames_16qam,frames_64qam,modulation_changes";

bool validProfileName(const std::string& profile) {
    if (profile.empty() || profile.front() == '.') return false;
    for (const char c : profile) {
        const bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        const bool digit = c >= '0' && c <= '9';
        const bool allowedPunctuation = c == '_' || c == '-' || c == '.';
        if (!letter && !digit && !allowedPunctuation) return false;
    }
    return true;
}

void appendInteger(std::string& out, std::int64_t value) {
    char buffer[32];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    if (result.ec != std::errc{}) {
        throw std::runtime_error("ResultWriter: cannot format integer counter");
    }
    out.append(buffer, static_cast<std::size_t>(result.ptr - buffer));
}

void appendDecimal(std::string& out, double value) {
    char buffer[64];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    if (result.ec != std::errc{}) {
        throw std::runtime_error("ResultWriter: cannot format decimal value");
    }
    out.append(buffer, static_cast<std::size_t>(result.ptr - buffer));
}

void appendField(std::string& out, bool& first) {
    if (!first) out.push_back(',');
    first = false;
}

}  // namespace

Interval wilsonInterval(std::int64_t errors, std::int64_t trials) {
    if (errors < 0 || trials < 0 || errors > trials) {
        throw std::invalid_argument("wilsonInterval: require 0 <= errors <= trials");
    }
    if (trials == 0) return Interval{0.0, 1.0};

    const double n = static_cast<double>(trials);
    const double p = static_cast<double>(errors) / n;
    const double z2 = kWilsonZ * kWilsonZ;
    const double denominator = 1.0 + z2 / n;
    const double centre = (p + z2 / (2.0 * n)) / denominator;
    const double half = kWilsonZ * std::sqrt(p * (1.0 - p) / n + z2 / (4.0 * n * n)) / denominator;
    const double low = errors == 0 ? 0.0 : std::clamp(centre - half, 0.0, 1.0);
    const double high = errors == trials ? 1.0 : std::clamp(centre + half, 0.0, 1.0);
    return Interval{low, high};
}

ResultWriter::ResultWriter(const SimConfig& cfg) : cfg_(cfg) {
    if (!validProfileName(cfg_.profile)) {
        throw ConfigError("invalid profile name '" + cfg_.profile +
                          "': use only letters, digits, '_', '-' and '.', not starting with '.'");
    }

    const std::filesystem::path outputDir(cfg_.outputDir);
    std::error_code ec;
    std::filesystem::create_directories(outputDir, ec);
    if (ec || !std::filesystem::is_directory(outputDir)) {
        const std::string reason = ec ? ec.message() : "not a directory";
        throw std::runtime_error("ResultWriter: cannot create output folder '" + outputDir.string() +
                                 "': " + reason);
    }

    csvPath_ = outputDir / (cfg_.profile + ".csv");
    csv_.open(csvPath_, std::ios::out | std::ios::trunc);
    if (!csv_.is_open()) {
        throw std::runtime_error("ResultWriter: cannot open CSV file '" + csvPath_.string() + "'");
    }
    csv_ << kCsvHeader << '\n';
    csv_.flush();
    if (!csv_) {
        throw std::runtime_error("ResultWriter: cannot write CSV file '" + csvPath_.string() + "'");
    }
}

void ResultWriter::addPoint(const PointResult& result) {
    const Derived derived = derive(cfg_);
    const Interval interval = wilsonInterval(result.metrics.packetErrors, result.metrics.packets);

    std::string line;
    line.reserve(256);
    bool first = true;
    const auto addDecimal = [&](double value) {
        appendField(line, first);
        appendDecimal(line, value);
    };
    const auto addInteger = [&](std::int64_t value) {
        appendField(line, first);
        appendInteger(line, value);
    };

    addDecimal(result.snrDb);
    addInteger(result.metrics.frames);
    addInteger(result.metrics.bits);
    addInteger(result.metrics.bitErrors);
    addDecimal(result.metrics.ber());
    addInteger(result.metrics.packets);
    addInteger(result.metrics.packetErrors);
    addDecimal(result.metrics.per());
    addDecimal(interval.low);
    addDecimal(interval.high);
    addDecimal(result.metrics.goodputBps(derived.tFrameS));
    addDecimal(result.metrics.spectralEfficiency(derived.tFrameS, derived.occupiedBwHz));
    addInteger(result.usage[0]);
    addInteger(result.usage[1]);
    addInteger(result.usage[2]);
    addInteger(result.metrics.switches);
    line.push_back('\n');

    csv_ << line;
    csv_.flush();
    if (!csv_) {
        throw std::runtime_error("ResultWriter: cannot write CSV file '" + csvPath_.string() + "'");
    }
    totalFrames_ += result.metrics.frames;
}

void ResultWriter::writeRunInfo(double durationSeconds, const std::string& startTimeUtc) {
    nlohmann::json info;
    info["config"] = toJson(cfg_);
    info["program_version"] = OFDM_PROGRAM_VERSION;
    info["compiler"] = OFDM_COMPILER;
    info["start_time"] = startTimeUtc;
    info["duration_s"] = durationSeconds;
    info["frames"] = totalFrames_;
    info["frames_per_second"] =
        durationSeconds > 0.0 ? static_cast<double>(totalFrames_) / durationSeconds : 0.0;

    const std::filesystem::path path = csvPath_.parent_path() / (cfg_.profile + "_run.json");
    std::ofstream out(path, std::ios::out | std::ios::trunc);
    if (!out.is_open()) {
        throw std::runtime_error("ResultWriter: cannot open run info file '" + path.string() + "'");
    }
    out << info.dump(2) << '\n';
    out.flush();
    if (!out) {
        throw std::runtime_error("ResultWriter: cannot write run info file '" + path.string() + "'");
    }
}

const std::filesystem::path& ResultWriter::csvPath() const noexcept { return csvPath_; }

}  // namespace ofdm
