// Configuration parsing, validation V1-V14 and derived quantities. Spec: section 4.
#include "ofdm/core/config.hpp"

#include <cmath>
#include <cstddef>
#include <fstream>
#include <initializer_list>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "ofdm/channel/pdp.hpp"
#include "ofdm/core/conventions.hpp"

namespace ofdm {
namespace {

using json = nlohmann::json;

constexpr int kPacketCrcBits = 16;

void checkKeys(const json& obj, const std::string& section, std::initializer_list<const char*> allowed) {
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        bool known = false;
        for (const char* key : allowed) {
            if (it.key() == key) {
                known = true;
                break;
            }
        }
        if (!known) {
            const std::string full = section.empty() ? it.key() : section + "." + it.key();
            throw ConfigError("unknown key '" + full + "'");
        }
    }
}

template <typename T>
void readOpt(const json& obj, const char* key, T& out) {
    if (obj.contains(key)) out = obj.at(key).get<T>();
}

const json* sectionPtr(const json& root, const char* name) {
    if (!root.contains(name)) return nullptr;
    const json& s = root.at(name);
    if (!s.is_object()) throw ConfigError(std::string("section '") + name + "' must be a JSON object");
    return &s;
}

int dataPositionsCount(int nActive, int pilotSpacing) {
    const int nPilot = static_cast<int>(std::ceil(static_cast<double>(nActive) / static_cast<double>(pilotSpacing)));
    return nActive - nPilot;
}

Modulation parseFixedModulation(int value) {
    switch (value) {
        case 4: return Modulation::QPSK;
        case 16: return Modulation::QAM16;
        case 64: return Modulation::QAM64;
        default: throw ConfigError("[V13] invalid fixed_modulation: " + std::to_string(value));
    }
}

}  // namespace

ConfigPtr loadConfig(const std::filesystem::path& file) {
    std::ifstream in(file);
    if (!in) throw ConfigError("cannot open config file '" + file.string() + "'");
    json j;
    try {
        in >> j;
    } catch (const json::parse_error& e) {
        throw ConfigError("failed to parse config file '" + file.string() + "': " + e.what());
    } catch (const json::exception& e) {
        throw ConfigError("failed to read config file '" + file.string() + "': " + e.what());
    }
    return configFromJson(j);
}

ConfigPtr configFromJson(const json& j) {
    SimConfig c;
    try {
        if (!j.is_object()) throw ConfigError("configuration root must be a JSON object");
        checkKeys(j, "", {"profile", "seed", "ofdm", "packet", "channel", "receiver", "link_adaptation", "sweep",
                          "output"});

        readOpt(j, "profile", c.profile);
        readOpt(j, "seed", c.seed);

        if (const json* s = sectionPtr(j, "ofdm")) {
            checkKeys(*s, "ofdm",
                      {"n_fft", "n_active_subcarriers", "n_cp", "n_symbols_per_frame", "pilot_spacing",
                       "subcarrier_spacing_hz"});
            readOpt(*s, "n_fft", c.ofdm.nFft);
            readOpt(*s, "n_active_subcarriers", c.ofdm.nActiveSubcarriers);
            readOpt(*s, "n_cp", c.ofdm.nCp);
            readOpt(*s, "n_symbols_per_frame", c.ofdm.nSymbolsPerFrame);
            readOpt(*s, "pilot_spacing", c.ofdm.pilotSpacing);
            readOpt(*s, "subcarrier_spacing_hz", c.ofdm.subcarrierSpacingHz);
        }

        if (const json* s = sectionPtr(j, "packet")) {
            checkKeys(*s, "packet", {"payload_bits_per_packet", "crc"});
            readOpt(*s, "payload_bits_per_packet", c.packet.payloadBitsPerPacket);
            if (s->contains("crc")) {
                const std::string crc = s->at("crc").get<std::string>();
                if (crc != "crc16_ccitt") {
                    throw ConfigError("[V7] unsupported crc '" + crc + "', expected 'crc16_ccitt'");
                }
            }
        }

        if (const json* s = sectionPtr(j, "channel")) {
            checkKeys(*s, "channel",
                      {"type", "pdp", "exp_taps", "exp_decay_samples", "doppler_hz", "rho", "allow_isi"});
            readOpt(*s, "type", c.channel.type);
            readOpt(*s, "pdp", c.channel.pdp);
            readOpt(*s, "exp_taps", c.channel.expTaps);
            readOpt(*s, "exp_decay_samples", c.channel.expDecaySamples);
            readOpt(*s, "doppler_hz", c.channel.dopplerHz);
            readOpt(*s, "rho", c.channel.rho);
            readOpt(*s, "allow_isi", c.channel.allowIsi);
        }

        if (const json* s = sectionPtr(j, "receiver")) {
            checkKeys(*s, "receiver", {"estimator", "equalizer", "noise_variance", "zf_floor"});
            readOpt(*s, "estimator", c.receiver.estimator);
            readOpt(*s, "equalizer", c.receiver.equalizer);
            readOpt(*s, "noise_variance", c.receiver.noiseVariance);
            readOpt(*s, "zf_floor", c.receiver.zfFloor);
        }

        if (const json* s = sectionPtr(j, "link_adaptation")) {
            checkKeys(*s, "link_adaptation",
                      {"policy", "fixed_modulation", "target_per", "margin_db", "hysteresis_db",
                       "feedback_delay_frames"});
            readOpt(*s, "policy", c.la.policy);
            int fixedModulation = static_cast<int>(c.la.fixedModulation);
            readOpt(*s, "fixed_modulation", fixedModulation);
            c.la.fixedModulation = parseFixedModulation(fixedModulation);
            readOpt(*s, "target_per", c.la.targetPer);
            readOpt(*s, "margin_db", c.la.marginDb);
            readOpt(*s, "hysteresis_db", c.la.hysteresisDb);
            readOpt(*s, "feedback_delay_frames", c.la.feedbackDelayFrames);
        }

        if (const json* s = sectionPtr(j, "sweep")) {
            checkKeys(*s, "sweep", {"snr_db", "min_packet_errors", "min_frames", "max_frames"});
            readOpt(*s, "snr_db", c.sweep.snrDb);
            readOpt(*s, "min_packet_errors", c.sweep.minPacketErrors);
            readOpt(*s, "min_frames", c.sweep.minFrames);
            readOpt(*s, "max_frames", c.sweep.maxFrames);
        }

        if (const json* s = sectionPtr(j, "output")) {
            checkKeys(*s, "output", {"dir"});
            readOpt(*s, "dir", c.outputDir);
        }

        validate(c);
    } catch (const json::exception& e) {
        throw ConfigError(std::string("invalid configuration: ") + e.what());
    }

    return std::make_shared<const SimConfig>(std::move(c));
}

nlohmann::json toJson(const SimConfig& c) {
    json j;
    j["profile"] = c.profile;
    j["seed"] = c.seed;
    j["ofdm"] = {
        {"n_fft", c.ofdm.nFft},
        {"n_active_subcarriers", c.ofdm.nActiveSubcarriers},
        {"n_cp", c.ofdm.nCp},
        {"n_symbols_per_frame", c.ofdm.nSymbolsPerFrame},
        {"pilot_spacing", c.ofdm.pilotSpacing},
        {"subcarrier_spacing_hz", c.ofdm.subcarrierSpacingHz},
    };
    j["packet"] = {
        {"payload_bits_per_packet", c.packet.payloadBitsPerPacket},
        {"crc", "crc16_ccitt"},
    };
    j["channel"] = {
        {"type", c.channel.type},
        {"pdp", c.channel.pdp},
        {"exp_taps", c.channel.expTaps},
        {"exp_decay_samples", c.channel.expDecaySamples},
        {"doppler_hz", c.channel.dopplerHz},
        {"rho", c.channel.rho},
        {"allow_isi", c.channel.allowIsi},
    };
    j["receiver"] = {
        {"estimator", c.receiver.estimator},
        {"equalizer", c.receiver.equalizer},
        {"noise_variance", c.receiver.noiseVariance},
        {"zf_floor", c.receiver.zfFloor},
    };
    j["link_adaptation"] = {
        {"policy", c.la.policy},
        {"fixed_modulation", static_cast<int>(c.la.fixedModulation)},
        {"target_per", c.la.targetPer},
        {"margin_db", c.la.marginDb},
        {"hysteresis_db", c.la.hysteresisDb},
        {"feedback_delay_frames", c.la.feedbackDelayFrames},
    };
    j["sweep"] = {
        {"snr_db", c.sweep.snrDb},
        {"min_packet_errors", c.sweep.minPacketErrors},
        {"min_frames", c.sweep.minFrames},
        {"max_frames", c.sweep.maxFrames},
    };
    j["output"] = {{"dir", c.outputDir}};
    return j;
}

void validate(const SimConfig& c) {
    const OfdmParams& o = c.ofdm;

    // V1
    if (o.nFft < 16) {
        throw ConfigError("[V1] n_fft too small: N = " + std::to_string(o.nFft) + " < 16");
    }
    // V2
    if (o.nActiveSubcarriers % 2 != 0 || o.nActiveSubcarriers < 2 || o.nActiveSubcarriers > o.nFft - 2) {
        throw ConfigError("[V2] n_active_subcarriers must be even and 2 <= K <= N - 2: K = " +
                          std::to_string(o.nActiveSubcarriers) + ", N = " + std::to_string(o.nFft));
    }
    // V3
    if (o.nCp < 0 || o.nCp > o.nFft) {
        throw ConfigError("[V3] n_cp out of range: N_CP = " + std::to_string(o.nCp) + ", N = " +
                          std::to_string(o.nFft));
    }
    // V4
    if (o.nSymbolsPerFrame < 1) {
        throw ConfigError("[V4] n_symbols_per_frame must be >= 1: N_sym = " + std::to_string(o.nSymbolsPerFrame));
    }
    // V5
    if (o.pilotSpacing < 1) {
        throw ConfigError("[V5] pilot_spacing must be >= 1: D_f = " + std::to_string(o.pilotSpacing));
    }
    if (static_cast<int>(std::ceil(static_cast<double>(o.nActiveSubcarriers) /
                                   static_cast<double>(o.pilotSpacing))) < 2) {
        throw ConfigError("[V5] pilot_spacing too large: ceil(K / D_f) < 2");
    }
    // V6
    if (!(o.subcarrierSpacingHz > 0.0)) {
        throw ConfigError("[V6] subcarrier_spacing_hz must be > 0");
    }
    // V7
    if (c.packet.payloadBitsPerPacket <= 0 || c.packet.payloadBitsPerPacket % 8 != 0) {
        throw ConfigError("[V7] payload_bits_per_packet must be a positive multiple of 8: " +
                          std::to_string(c.packet.payloadBitsPerPacket));
    }
    // V8
    const int nData = dataPositionsCount(o.nActiveSubcarriers, o.pilotSpacing);
    const long long availableBits = 2LL * static_cast<long long>(o.nSymbolsPerFrame) * nData;
    if (availableBits < static_cast<long long>(c.packet.payloadBitsPerPacket) + kPacketCrcBits) {
        throw ConfigError("[V8] not enough data bits for one QPSK packet per frame: " +
                          std::to_string(availableBits) + " < " +
                          std::to_string(c.packet.payloadBitsPerPacket + kPacketCrcBits));
    }
    // V9
    if (c.channel.type != "awgn" && c.channel.type != "tdl") {
        throw ConfigError("[V9] unknown channel type '" + c.channel.type + "'");
    }
    if (c.channel.pdp != "EPA" && c.channel.pdp != "EVA" && c.channel.pdp != "ETU" && c.channel.pdp != "EXP") {
        throw ConfigError("[V9] unknown pdp '" + c.channel.pdp + "'");
    }
    if (c.channel.expTaps < 1) {
        throw ConfigError("[V9] exp_taps must be >= 1");
    }
    if (!(c.channel.expDecaySamples > 0.0)) {
        throw ConfigError("[V9] exp_decay_samples must be > 0");
    }
    if (!(c.channel.dopplerHz >= 0.0)) {
        throw ConfigError("[V9] doppler_hz must be >= 0");
    }
    if (c.channel.rho > 1.0) {
        throw ConfigError("[V9] rho must be <= 1");
    }
    // V10
    const double fsHz = static_cast<double>(o.nFft) * o.subcarrierSpacingHz;
    const int dMax = maxDelaySamples(c.channel, fsHz);
    if (!c.channel.allowIsi && o.nCp < dMax) {
        throw ConfigError("[V10] cyclic prefix too short: N_CP = " + std::to_string(o.nCp) + " < L - 1 = " +
                          std::to_string(dMax));
    }
    // V11
    if (c.receiver.estimator != "perfect" && o.pilotSpacing * (dMax + 1) > o.nFft) {
        throw ConfigError("[V11] pilot spacing violates the sampling theorem: D_f * (d_max + 1) = " +
                          std::to_string(o.pilotSpacing * (dMax + 1)) + " > N = " + std::to_string(o.nFft));
    }
    // V12
    if (c.receiver.estimator != "perfect" && c.receiver.estimator != "ls_linear" &&
        c.receiver.estimator != "lmmse") {
        throw ConfigError("[V12] unknown estimator '" + c.receiver.estimator + "'");
    }
    if (c.receiver.equalizer != "zf" && c.receiver.equalizer != "mmse" &&
        c.receiver.equalizer != "mmse_unbiased") {
        throw ConfigError("[V12] unknown equalizer '" + c.receiver.equalizer + "'");
    }
    if (c.receiver.noiseVariance != "genie" && c.receiver.noiseVariance != "null_bins") {
        throw ConfigError("[V12] unknown noise_variance '" + c.receiver.noiseVariance + "'");
    }
    if (!(c.receiver.zfFloor > 0.0)) {
        throw ConfigError("[V12] zf_floor must be > 0");
    }
    // V13
    if (c.la.policy != "fixed" && c.la.policy != "threshold") {
        throw ConfigError("[V13] unknown policy '" + c.la.policy + "'");
    }
    if (!(c.la.targetPer > 0.0 && c.la.targetPer < 1.0)) {
        throw ConfigError("[V13] target_per must be in (0, 1)");
    }
    if (!(c.la.hysteresisDb >= 0.0)) {
        throw ConfigError("[V13] hysteresis_db must be >= 0");
    }
    if (!std::isfinite(c.la.marginDb)) {
        throw ConfigError("[V13] margin_db must be finite");
    }
    if (c.la.feedbackDelayFrames < 0 || c.la.feedbackDelayFrames > 10) {
        throw ConfigError("[V13] feedback_delay_frames must be in [0, 10]");
    }
    // V14
    if (c.sweep.snrDb.size() != 3) {
        throw ConfigError("[V14] snr_db must be [start, stop, step]");
    }
    if (!(c.sweep.snrDb[2] > 0.0) || c.sweep.snrDb[1] < c.sweep.snrDb[0]) {
        throw ConfigError("[V14] snr_db requires step > 0 and stop >= start");
    }
    if (c.sweep.minPacketErrors < 1) {
        throw ConfigError("[V14] min_packet_errors must be >= 1");
    }
    if (c.sweep.minFrames < 1) {
        throw ConfigError("[V14] min_frames must be >= 1");
    }
    if (c.sweep.maxFrames < c.sweep.minFrames) {
        throw ConfigError("[V14] max_frames must be >= min_frames");
    }
}

std::vector<double> snrPoints(const SimConfig& c) {
    const std::vector<double>& v = c.sweep.snrDb;
    std::vector<double> out;
    if (v.size() != 3) return out;
    const double start = v[0];
    const double stop = v[1];
    const double step = v[2];
    if (!(step > 0.0) || stop < start) return out;
    const int count = static_cast<int>(std::floor((stop - start) / step + 1e-9)) + 1;
    out.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        out.push_back(start + static_cast<double>(i) * step);
    }
    return out;
}

int maxDelaySamples(const ChannelParams& ch, double fsHz) {
    if (ch.type == "awgn") return 0;
    if (ch.type != "tdl") throw ConfigError("[V9] unknown channel type '" + ch.type + "'");
    if (ch.pdp == "EXP") return exponentialPdp(ch.expTaps, ch.expDecaySamples).maxDelay();
    if (ch.pdp == "EPA" || ch.pdp == "EVA" || ch.pdp == "ETU") return samplePdp3gpp(ch.pdp, fsHz).maxDelay();
    throw ConfigError("[V9] unknown pdp '" + ch.pdp + "'");
}

Derived derive(const SimConfig& c) {
    Derived d{};
    const OfdmParams& o = c.ofdm;

    d.fsHz = static_cast<double>(o.nFft) * o.subcarrierSpacingHz;
    d.tsS = 1.0 / d.fsHz;
    d.tUsefulS = static_cast<double>(o.nFft) * d.tsS;
    d.tCpS = static_cast<double>(o.nCp) * d.tsS;
    d.tSymbolS = static_cast<double>(o.nFft + o.nCp) * d.tsS;
    d.tFrameS = static_cast<double>(o.nSymbolsPerFrame) * d.tSymbolS;
    d.occupiedBwHz = static_cast<double>(o.nActiveSubcarriers) * o.subcarrierSpacingHz;

    d.nPilot = static_cast<int>(std::ceil(static_cast<double>(o.nActiveSubcarriers) /
                                          static_cast<double>(o.pilotSpacing)));
    d.nData = o.nActiveSubcarriers - d.nPilot;
    d.nNull = o.nFft - o.nActiveSubcarriers;
    d.dataRePerFrame = o.nSymbolsPerFrame * d.nData;
    d.efficiency = (static_cast<double>(d.nData) / static_cast<double>(o.nActiveSubcarriers)) *
                   (static_cast<double>(o.nFft) / static_cast<double>(o.nFft + o.nCp));

    d.rho = c.channel.rho >= 0.0 ? c.channel.rho : rhoFromDoppler(c.channel.dopplerHz, d.tFrameS);
    d.channelMaxDelay = maxDelaySamples(c.channel, d.fsHz);

    const int packetBits = c.packet.packetBits();
    const Modulation mods[kNumModulations] = {Modulation::QPSK, Modulation::QAM16, Modulation::QAM64};
    d.perMod.reserve(kNumModulations);
    for (const Modulation m : mods) {
        Derived::PerMod pm{};
        pm.m = m;
        pm.bitsPerFrame = d.dataRePerFrame * bitsPerSymbol(m);
        pm.packetsPerFrame = pm.bitsPerFrame / packetBits;
        pm.paddingBits = pm.bitsPerFrame - packetBits * pm.packetsPerFrame;
        pm.peakGoodputBps =
            static_cast<double>(pm.packetsPerFrame) * static_cast<double>(c.packet.payloadBitsPerPacket) / d.tFrameS;
        pm.peakSe = pm.peakGoodputBps / d.occupiedBwHz;
        d.perMod.push_back(pm);
    }
    return d;
}

}  // namespace ofdm
