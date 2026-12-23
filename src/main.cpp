// ofdm_sim command-line interface (--describe / --validate-only / simulation run). Spec: section 6.8, 9.3.
#include <chrono>
#include <cstddef>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include <CLI/CLI.hpp>

#include "ofdm/core/config.hpp"
#include "ofdm/sim/monte_carlo_runner.hpp"
#include "ofdm/sim/result_writer.hpp"

namespace {

void printDescribe(const ofdm::SimConfig& cfg) {
    const ofdm::Derived d = ofdm::derive(cfg);

    std::cout << std::left << std::setw(19) << "profile" << cfg.profile << '\n';
    std::cout << std::left << std::setw(19) << "N / K / N_CP / D_f" << cfg.ofdm.nFft << " / "
              << cfg.ofdm.nActiveSubcarriers << " / " << cfg.ofdm.nCp << " / " << cfg.ofdm.pilotSpacing << '\n';

    std::cout << std::left << std::setw(19) << "F_s" << std::fixed << std::setprecision(3) << d.fsHz / 1e6
              << " MHz   T_s " << std::setprecision(2) << d.tsS * 1e9 << " ns\n";
    std::cout << std::left << std::setw(19) << "T_u / T_CP / T_sym" << std::fixed << std::setprecision(2)
              << d.tUsefulS * 1e6 << " / " << d.tCpS * 1e6 << " / " << d.tSymbolS * 1e6 << " us\n";
    std::cout << std::left << std::setw(19) << "T_frame" << std::fixed << std::setprecision(4) << d.tFrameS * 1e3
              << " ms (" << cfg.ofdm.nSymbolsPerFrame << " symbols)\n";

    std::cout << "pilots / data / null per symbol  " << d.nPilot << " / " << d.nData << " / " << d.nNull
              << "   data RE per frame " << d.dataRePerFrame << '\n';

    std::cout << std::left << std::setw(19) << "efficiency eta" << std::fixed << std::setprecision(4)
              << d.efficiency << '\n';
    std::cout << std::left << std::setw(19) << "channel" << cfg.channel.type << " " << cfg.channel.pdp
              << ", L-1 = " << d.channelMaxDelay << " samples, rho = " << std::fixed << std::setprecision(4)
              << d.rho << '\n';

    std::cout << std::left << std::setw(9) << "mod" << std::right << std::setw(10) << "bits/frm" << std::setw(9)
              << "pkts" << std::setw(9) << "pad" << std::setw(15) << "peak Mb/s" << std::setw(11) << "peak SE"
              << '\n';
    for (const ofdm::Derived::PerMod& pm : d.perMod) {
        std::cout << std::left << std::setw(9) << ofdm::toString(pm.m) << std::right << std::setw(10)
                  << pm.bitsPerFrame << std::setw(9) << pm.packetsPerFrame << std::setw(9) << pm.paddingBits
                  << std::setw(15) << std::fixed << std::setprecision(3) << pm.peakGoodputBps / 1e6 << std::setw(11)
                  << pm.peakSe << '\n';
    }
}

std::string utcNow() {
    const std::time_t now = std::time(nullptr);
    std::tm utc{};
    gmtime_r(&now, &utc);
    std::ostringstream out;
    out << std::put_time(&utc, "%Y-%m-%dT%H:%M:%SZ");
    return out.str();
}

}  // namespace

int main(int argc, char** argv) {
    CLI::App app{"OFDM adaptive-modulation link-level simulator"};
    std::string configPath;
    bool describe = false;
    bool validateOnly = false;

    app.add_option("--config", configPath, "Configuration file (JSON)")->required()->check(CLI::ExistingFile);
    auto* describeFlag = app.add_flag("--describe", describe, "Print the derived configuration");
    auto* validateFlag = app.add_flag("--validate-only", validateOnly, "Validate the configuration only");
    describeFlag->excludes(validateFlag);

    try {
        app.parse(argc, argv);
    } catch (const CLI::CallForHelp&) {
        std::cout << app.help();
        return 0;
    } catch (const CLI::CallForAllHelp&) {
        std::cout << app.help("", CLI::AppFormatMode::All);
        return 0;
    } catch (const CLI::ParseError& e) {
        std::cerr << "usage error: " << e.what() << '\n';
        return 2;
    }

    try {
        const ofdm::ConfigPtr cfg = ofdm::loadConfig(configPath);
        if (validateOnly) {
            std::cout << "OK: " << cfg->profile << '\n';
            return 0;
        }
        if (describe) {
            printDescribe(*cfg);
            return 0;
        }

        // Check the supported blocks and open the output files before simulating.
        const ofdm::MonteCarloRunner runner(cfg);
        ofdm::ResultWriter writer(*cfg);

        const std::string startTimeUtc = utcNow();
        const auto started = std::chrono::steady_clock::now();
        std::size_t pointNumber = 0;
        const std::vector<ofdm::PointResult> results = runner.run([&](const ofdm::PointResult& point) {
            writer.addPoint(point);
            ++pointNumber;
            std::ostringstream line;
            line << '[' << pointNumber << '/' << runner.pointCount() << "] SNR " << point.snrDb
                 << " dB: " << point.metrics.frames << " frames, BER " << std::scientific
                 << std::setprecision(2) << point.metrics.ber() << ", PER " << point.metrics.per();
            std::cerr << line.str() << '\n';
        });
        (void)results;
        const double durationSeconds =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        writer.writeRunInfo(durationSeconds, startTimeUtc);
        std::cout << writer.csvPath().string() << '\n';
        return 0;
    } catch (const ofdm::ConfigError& e) {
        std::cerr << "configuration error: " << e.what() << '\n';
        return 1;
    } catch (const std::runtime_error& e) {
        std::cerr << "output error: " << e.what() << '\n';
        return 1;
    }
}
