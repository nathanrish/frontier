#include "frontier/gameplay/fly_camera.h"

#include <algorithm>

namespace frontier {

void UpdateFlyCamera(Camera& camera, const InputState& input, float deltaSeconds,
                     float groundHeight) {
    constexpr float kMaxPitch = 1.5F;
    constexpr float kSpeed = 14.0F;
    constexpr float kFastMultiplier = 8.0F;
    camera.yaw -= input.pointerDeltaX * kLookRadiansPerPixel;
    camera.pitch = std::clamp(camera.pitch - (input.pointerDeltaY * kLookRadiansPerPixel),
                              -kMaxPitch, kMaxPitch);
    const auto axis = [&](Key positive, Key negative) {
        return (input.IsDown(positive) ? 1.0F : 0.0F) - (input.IsDown(negative) ? 1.0F : 0.0F);
    };
    const float forward = std::clamp(axis(Key::W, Key::S) + axis(Key::Up, Key::Down), -1.0F, 1.0F);
    const float right = std::clamp(axis(Key::D, Key::A) + axis(Key::Right, Key::Left), -1.0F, 1.0F);
    const Vec3 motion = (camera.Forward() * forward) + (camera.Right() * right) +
                        (Vec3{0.0F, 1.0F, 0.0F} * axis(Key::E, Key::Q));
    if (glm::length(motion) > 0.0F) {
        const float speed = input.IsDown(Key::Shift) ? kSpeed * kFastMultiplier : kSpeed;
        camera.position += glm::normalize(motion) * speed * deltaSeconds;
    }
    camera.position.y = std::max(camera.position.y, groundHeight + 1.2F);
}

} // namespace frontier
