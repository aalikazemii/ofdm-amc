// Configuration schema, validation (V1-V14) and derived quantities.
#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include "ofdm/core/types.hpp"

namespace ofdm {

struct OfdmParams {
    int nFft = 256;
    int nActiveSubcarriers = 200;
    int nCp = 18;
    int nSymbolsPerFrame = 14;
    int pilotSpacing = 8;
    double subcarrierSpacingHz = 15000.0;
};

struct PacketParams {
    int payloadBitsPerPacket = 1024;
    static constexpr int kCrcBits = 16;
    int packetBits() const noexcept { return payloadBitsPerPacket + kCrcBits; }
};

struct ChannelParams {
    std::string type = "tdl";          // awgn | tdl
    std::string pdp = "EPA";           // EPA | EVA | ETU | EXP
    int expTaps = 5;
    double expDecaySamples = 1.0;
    double dopplerHz = 70.0;
    double rho = -1.0;                 // < 0: derive from Doppler; [0, 1]: override
    bool allowIsi = false;             // negative tests only
};

struct ReceiverParams {
    std::string estimator = "ls_linear";      // perfect | ls_linear | lmmse
    std::string equalizer = "zf";             // zf | mmse | mmse_unbiased
    std::string noiseVariance = "null_bins";  // genie | null_bins
    double zfFloor = 1e-12;
};

struct LinkAdaptationParams {
    std::string policy = "threshold";         // fixed | threshold
    Modulation fixedModulation = Modulation::QPSK;
    double targetPer = 0.10;
    double marginDb = 2.0;
    double hysteresisDb = 1.0;
    int feedbackDelayFrames = 1;
};

struct SweepParams {
    std::vector<double> snrDb{0.0, 36.0, 1.0};   // [start, stop, step]
    std::int64_t minPacketErrors = 100;
    std::int64_t minFrames = 200;
    std::int64_t maxFrames = 200000;
};

struct SimConfig {
    std::string profile = "default";
    std::uint64_t seed = 20261215;
    OfdmParams ofdm;
    PacketParams packet;
    ChannelParams channel;
    ReceiverParams receiver;
    LinkAdaptationParams la;
    SweepParams sweep;
    std::string outputDir = "results/default";
};

/// Immutable, shared configuration. Every consumer holds a ConfigPtr.
using ConfigPtr = std::shared_ptr<const SimConfig>;

ConfigPtr loadConfig(const std::filesystem::path& file);   // throws ConfigError
ConfigPtr configFromJson(const nlohmann::json& j);         // parse + validate; throws ConfigError
nlohmann::json toJson(const SimConfig& c);
void validate(const SimConfig& c);                          // V1..V14; throws ConfigError
std::vector<double> snrPoints(const SimConfig& c);

/// Largest tap delay d_max in samples at F_s (0 for AWGN).
int maxDelaySamples(const ChannelParams& ch, double fsHz);

struct Derived {
    double fsHz, tsS, tUsefulS, tCpS, tSymbolS, tFrameS, occupiedBwHz;
    int nPilot, nData, nNull, dataRePerFrame;
    double efficiency;
    double rho;
    int channelMaxDelay;
    struct PerMod {
        Modulation m;
        int bitsPerFrame, packetsPerFrame, paddingBits;
        double peakGoodputBps, peakSe;
    };
    std::vector<PerMod> perMod;   // QPSK, 16-QAM, 64-QAM
};
Derived derive(const SimConfig& c);

}  // namespace ofdm
