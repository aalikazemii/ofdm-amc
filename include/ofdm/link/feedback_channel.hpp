// link/feedback_channel.hpp -- Delayed, error-free decision feedback. Spec: [LA-5]. Implemented in Phase 1.
#pragma once
#include <deque>

#include "ofdm/core/types.hpp"

namespace ofdm {

/// The decision taken after frame f is applied to frame f + d. Frames f < d use QPSK.
class FeedbackChannel {
public:
    explicit FeedbackChannel(int delayFrames)
        : d_(delayFrames), q_(static_cast<std::size_t>(delayFrames), Modulation::QPSK) {}

    Modulation pushAndPop(Modulation decision) {
        if (d_ == 0) return decision;
        q_.push_back(decision);
        const Modulation out = q_.front();
        q_.pop_front();
        return out;
    }

private:
    int d_;
    std::deque<Modulation> q_;
};

}  // namespace ofdm
