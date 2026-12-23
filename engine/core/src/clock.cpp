#include "frontier/core/clock.h"

#include <algorithm>
#include <cmath>

namespace frontier {

double FrameClock::Tick(double nowSeconds) noexcept {
    if (!started_) {
        started_ = true;
        last_ = nowSeconds;
        rawDelta_ = 0.0;
        return 0.0;
    }
    rawDelta_ = std::max(0.0, nowSeconds - last_);
    last_ = nowSeconds;
    return std::min(rawDelta_, maxDelta_);
}

FixedStepClock::FixedStepClock(double stepSeconds, std::uint32_t maxStepsPerFrame)
    : step_(stepSeconds > 0.0 ? stepSeconds : 1.0 / 60.0),
      maxSteps_(std::max(1U, maxStepsPerFrame)) {}

std::uint32_t FixedStepClock::Advance(double deltaSeconds) noexcept {
    accumulator_ += std::max(0.0, deltaSeconds);
    std::uint32_t steps = 0;
    while (accumulator_ >= step_ && steps < maxSteps_) {
        accumulator_ -= step_;
        ++steps;
    }
    if (accumulator_ >= step_) {
        accumulator_ = std::fmod(accumulator_, step_);
    }
    totalSteps_ += steps;
    return steps;
}

} // namespace frontier
