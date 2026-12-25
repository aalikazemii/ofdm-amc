// Stage factory for one SNR point. Spec: Phase 3 (WBS 3.1-3.3).
#pragma once

#include "ofdm/core/config.hpp"
#include "ofdm/sim/link_simulator.hpp"

namespace ofdm {

/// Raises ConfigError if the configuration needs a block that does not exist yet.
void requireAvailable(const SimConfig& cfg);

/// All processing blocks for one SNR point.
Stages makeStages(const SimConfig& cfg, double snrDb);

}  // namespace ofdm
