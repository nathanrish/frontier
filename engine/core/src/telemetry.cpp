#include "frontier/core/telemetry.h"

#include <algorithm>
#include <cmath>

namespace frontier {

void SampleWindow::Add(double value) noexcept {
    samples_[next_] = value;
    next_ = (next_ + 1) % kCapacity;
    count_ = std::min(count_ + 1, kCapacity);
}

Percentiles SampleWindow::Compute() const noexcept {
    if (count_ == 0) {
        return {};
    }
    std::array<double, kCapacity> sorted = samples_;
    const auto end = sorted.begin() + static_cast<std::ptrdiff_t>(count_);
    std::sort(sorted.begin(), end);
    const auto rank = [&](double p) {
        const auto position = static_cast<std::size_t>(std::ceil(p * static_cast<double>(count_)));
        return sorted[std::clamp<std::size_t>(position, 1, count_) - 1];
    };
    return {rank(0.50), rank(0.95), rank(0.99)};
}

} // namespace frontier
