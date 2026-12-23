#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace frontier {

struct Percentiles {
    double p50{0.0};
    double p95{0.0};
    double p99{0.0};
};

/// Fixed-size window of the most recent samples. Never allocates.
class SampleWindow {
public:
    static constexpr std::size_t kCapacity = 256;

    void Add(double value) noexcept;
    [[nodiscard]] std::size_t Count() const noexcept { return count_; }
    /// Nearest-rank percentiles over the window; zeros when empty.
    [[nodiscard]] Percentiles Compute() const noexcept;

private:
    std::array<double, kCapacity> samples_{};
    std::size_t next_{0};
    std::size_t count_{0};
};

} // namespace frontier
