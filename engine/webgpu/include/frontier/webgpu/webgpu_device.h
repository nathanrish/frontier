#pragma once

#include "frontier/core/log.h"
#include "frontier/graphics/rhi.h"

#include <memory>
#include <string>

namespace frontier::rhi {

/// Starts an asynchronous adapter and device request against the browser's WebGPU implementation,
/// presenting to the canvas matched by the CSS selector. The logger must outlive the device.
/// Presentation is implicit: the browser shows the frame when the animation callback returns.
[[nodiscard]] std::unique_ptr<IDevice> CreateWebGpuDevice(Logger& logger,
                                                          std::string canvasSelector);

} // namespace frontier::rhi
