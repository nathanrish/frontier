#include "frontier/core/error.h"

namespace frontier {

std::string_view ToString(ErrorCode code) noexcept {
    switch (code) {
    case ErrorCode::InvalidArgument: return "invalid-argument";
    case ErrorCode::InvalidState: return "invalid-state";
    case ErrorCode::OutOfMemory: return "out-of-memory";
    case ErrorCode::StaleHandle: return "stale-handle";
    case ErrorCode::Unsupported: return "unsupported";
    case ErrorCode::PlatformFailure: return "platform-failure";
    case ErrorCode::GpuUnavailable: return "gpu-unavailable";
    case ErrorCode::GpuDeviceRequestFailed: return "gpu-device-request-failed";
    case ErrorCode::GpuDeviceLost: return "gpu-device-lost";
    case ErrorCode::GpuValidation: return "gpu-validation";
    case ErrorCode::GpuResourceCreation: return "gpu-resource-creation";
    case ErrorCode::ShaderCompilation: return "shader-compilation";
    }
    return "unknown";
}

std::string Describe(const Error& error) {
    std::string text;
    text.append(error.subsystem).append(": ").append(error.message);
    text.append(" [").append(ToString(error.code)).append("]");
    if (!error.resource.empty()) {
        text.append(" resource=").append(error.resource);
    }
    if (!error.context.empty()) {
        text.append(" context=").append(error.context);
    }
    return text;
}

} // namespace frontier
