#include "frontier/native/headless_platform.h"

#include <chrono>

namespace frontier {

double HeadlessPlatform::NowSeconds() const noexcept {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

} // namespace frontier
