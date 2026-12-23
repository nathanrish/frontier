#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

namespace frontier {

/// Stable error categories. Values are part of the diagnostic contract: append, never renumber.
enum class ErrorCode : std::uint16_t {
    InvalidArgument = 1,
    InvalidState = 2,
    OutOfMemory = 3,
    StaleHandle = 4,
    Unsupported = 5,
    PlatformFailure = 100,
    GpuUnavailable = 200,
    GpuDeviceRequestFailed = 201,
    GpuDeviceLost = 202,
    GpuValidation = 203,
    GpuResourceCreation = 204,
    ShaderCompilation = 205,
};

[[nodiscard]] std::string_view ToString(ErrorCode code) noexcept;

enum class Recoverability : std::uint8_t { Recoverable, Fatal };

/// Structured error, as required by module contract section 7.
struct Error {
    ErrorCode code{ErrorCode::InvalidState};
    std::string subsystem;
    std::string message;
    Recoverability recoverability{Recoverability::Fatal};
    std::string resource; ///< Relevant resource or entity identifier; may be empty.
    std::string context;  ///< Additional diagnostic detail; may be empty.
};

[[nodiscard]] std::string Describe(const Error& error);

template <typename T>
using Result = std::expected<T, Error>;

} // namespace frontier
