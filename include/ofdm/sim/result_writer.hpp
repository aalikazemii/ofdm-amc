// Result files of a simulation. Spec: [MET-1..3], [MC-2].
#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

#include "ofdm/core/config.hpp"
#include "ofdm/sim/link_simulator.hpp"

namespace ofdm {

struct Interval {
    double low, high;
};

/// 95 % Wilson interval of errors / trials.
Interval wilsonInterval(std::int64_t errors, std::int64_t trials);

class ResultWriter {
public:
    /// Creates the folder cfg.outputDir and the CSV file with its header line.
    /// Raises std::runtime_error with the path if this is not possible.
    explicit ResultWriter(const SimConfig& cfg);

    /// Appends one line and flushes it.
    void addPoint(const PointResult& result);
    /// Writes <profile>_run.json.
    void writeRunInfo(double durationSeconds, const std::string& startTimeUtc);

    const std::filesystem::path& csvPath() const noexcept;

private:
    SimConfig cfg_;
    std::filesystem::path csvPath_;
    std::ofstream csv_;
    std::int64_t totalFrames_ = 0;
};

}  // namespace ofdm
