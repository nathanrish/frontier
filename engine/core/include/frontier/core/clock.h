#pragma once

#include <cstdint>

namespace frontier {

/// Converts absolute platform time into per-frame deltas. The delta is clamped so that a resumed
/// tab or a debugger pause never advances the simulation by an unbounded step.
class FrameClock {
public:
    explicit FrameClock(double maxDeltaSeconds = 0.1) : maxDelta_(maxDeltaSeconds) {}

    /// Returns the clamped delta. The first call after construction or Reset() returns zero.
    double Tick(double nowSeconds) noexcept;

    /// Forgets the previous timestamp. Call when resuming from suspension.
    void Reset() noexcept { started_ = false; }

    [[nodiscard]] double RawDelta() const noexcept { return rawDelta_; }

private:
    double maxDelta_;
    double last_{0.0};
    double rawDelta_{0.0};
    bool started_{false};
};

/// Accumulates variable frame time and pays it out as whole fixed steps.
class FixedStepClock {
public:
    explicit FixedStepClock(double stepSeconds = 1.0 / 60.0, std::uint32_t maxStepsPerFrame = 8);

    /// Adds frame time and returns how many fixed steps to run. Time beyond maxStepsPerFrame is
    /// dropped, which prevents a spiral of death on slow frames.
    std::uint32_t Advance(double deltaSeconds) noexcept;

    /// Fraction in [0, 1) of a step left over, used to interpolate rendering.
    [[nodiscard]] double Alpha() const noexcept { return accumulator_ / step_; }
    [[nodiscard]] double StepSeconds() const noexcept { return step_; }
    [[nodiscard]] std::uint64_t TotalSteps() const noexcept { return totalSteps_; }

private:
    double step_;
    std::uint32_t maxSteps_;
    double accumulator_{0.0};
    std::uint64_t totalSteps_{0};
};

} // namespace frontier
