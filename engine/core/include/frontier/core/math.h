#pragma once

// The engine's common maths types. GLM is configured here and nowhere else: depth range is
// zero-to-one, as WebGPU requires, and the coordinate system is right-handed with +Y up.
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cstdint>

namespace frontier {

using Vec2 = glm::vec2;
using Vec3 = glm::vec3;
using Vec4 = glm::vec4;
using Mat4 = glm::mat4;
using Quat = glm::quat;

/// Axis-aligned bounding box.
struct Bounds {
    Vec3 min{0.0F};
    Vec3 max{0.0F};

    [[nodiscard]] Vec3 Center() const { return (min + max) * 0.5F; }
    [[nodiscard]] Vec3 HalfSize() const { return (max - min) * 0.5F; }
    void Grow(const Vec3& point) {
        min = glm::min(min, point);
        max = glm::max(max, point);
    }
};

[[nodiscard]] inline float Smoothstep(float low, float high, float value) {
    const float t = std::clamp((value - low) / (high - low), 0.0F, 1.0F);
    return t * t * (3.0F - (2.0F * t));
}

/// Rotation about +Y. Yaw 0 faces -Z.
[[nodiscard]] inline Quat YawRotation(float yaw) {
    return glm::angleAxis(yaw, Vec3{0.0F, 1.0F, 0.0F});
}

/// Small, fast, seedable generator (splitmix64). Same sequence on every platform.
class Random {
public:
    explicit Random(std::uint64_t seed) : state_(seed) {}

    std::uint64_t Next() {
        state_ += 0x9E3779B97F4A7C15ULL;
        std::uint64_t z = state_;
        z = (z ^ (z >> 30U)) * 0xBF58476D1CE4E5B9ULL;
        z = (z ^ (z >> 27U)) * 0x94D049BB133111EBULL;
        return z ^ (z >> 31U);
    }
    /// Uniform in [0, 1).
    float Unit() { return static_cast<float>(Next() >> 40U) / 16777216.0F; }
    float Range(float low, float high) { return low + ((high - low) * Unit()); }

private:
    std::uint64_t state_;
};

} // namespace frontier
