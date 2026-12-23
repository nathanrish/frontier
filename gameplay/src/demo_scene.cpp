#include "frontier/gameplay/demo_scene.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace frontier {

namespace {

constexpr float kLookRadiansPerPixel = 0.0035F;
constexpr float kMaxPitch = 1.5F;
constexpr float kMoveSpeed = 6.0F;
constexpr float kFastMultiplier = 4.0F;
constexpr std::size_t kJobGrain = 24;

Mat4 Place(const Vec3& position, float spin, const Vec3& scale) {
    Mat4 transform = glm::translate(Mat4(1.0F), position);
    transform = glm::rotate(transform, spin, glm::normalize(Vec3{0.35F, 1.0F, 0.2F}));
    return glm::scale(transform, scale);
}

} // namespace

DemoScene::Orbiter DemoScene::Evaluate(std::size_t index, double time) {
    const double fraction = static_cast<double>(index) / static_cast<double>(kOrbiters);
    const double band = static_cast<double>(index % 3);
    const double angle = (fraction * 2.0 * std::numbers::pi) + (time * (0.25 + (0.08 * band)));
    const double radius = 5.0 + (1.6 * band);
    const double height = 1.8 + (0.5 * std::sin((time * 1.3) + (fraction * 24.0)));
    return {{static_cast<float>(std::cos(angle) * radius), static_cast<float>(height),
             static_cast<float>(std::sin(angle) * radius)},
            static_cast<float>((time * 1.5) + (fraction * 12.0))};
}

void DemoScene::OnStart() {
    camera_.position = {0.0F, 4.5F, 14.0F};
    camera_.pitch = -0.18F;
    current_.resize(kOrbiters);
    for (std::size_t i = 0; i < kOrbiters; ++i) {
        current_[i] = Evaluate(i, 0.0);
    }
    previous_ = current_;
}

void DemoScene::OnFrame(const InputState& input, double deltaSeconds) {
    camera_.yaw -= input.pointerDeltaX * kLookRadiansPerPixel;
    camera_.pitch = std::clamp(camera_.pitch - (input.pointerDeltaY * kLookRadiansPerPixel),
                               -kMaxPitch, kMaxPitch);
    camera_.verticalFov = std::clamp(camera_.verticalFov + (input.wheelDelta * 0.05F),
                                     glm::radians(20.0F), glm::radians(100.0F));

    const auto axis = [&](Key positive, Key negative) {
        return (input.IsDown(positive) ? 1.0F : 0.0F) - (input.IsDown(negative) ? 1.0F : 0.0F);
    };
    const float forward = std::clamp(axis(Key::W, Key::S) + axis(Key::Up, Key::Down), -1.0F, 1.0F);
    const float right = std::clamp(axis(Key::D, Key::A) + axis(Key::Right, Key::Left), -1.0F, 1.0F);
    const Vec3 motion = (camera_.Forward() * forward) + (camera_.Right() * right) +
                        (Vec3{0.0F, 1.0F, 0.0F} * axis(Key::E, Key::Q));
    if (glm::length(motion) > 0.0F) {
        const float speed = input.IsDown(Key::Shift) ? kMoveSpeed * kFastMultiplier : kMoveSpeed;
        camera_.position += glm::normalize(motion) * speed * static_cast<float>(deltaSeconds);
        camera_.position.y = std::max(camera_.position.y, 0.3F);
    }
}

void DemoScene::OnFixedUpdate(double stepSeconds, JobSystem& jobs) {
    previousTime_ = time_;
    time_ += stepSeconds;
    std::swap(previous_, current_);
    jobs.ParallelFor(kOrbiters, kJobGrain, [this](std::size_t begin, std::size_t end) {
        for (std::size_t i = begin; i < end; ++i) {
            current_[i] = Evaluate(i, time_);
        }
    });
}

void DemoScene::OnExtract(double alpha, RenderScene& scene) {
    const auto blend = static_cast<float>(alpha);
    const auto spin = static_cast<float>(std::lerp(previousTime_, time_, alpha));
    scene.camera = camera_;
    scene.objects.clear();
    scene.objects.push_back(
        {Place({0.0F, -0.5F, 0.0F}, 0.0F, {60.0F, 1.0F, 60.0F}), {0.62F, 0.52F, 0.38F}});
    scene.objects.push_back(
        {Place({0.0F, 2.6F, 0.0F}, spin * 0.7F, Vec3{2.4F}), {0.80F, 0.33F, 0.20F}});
    for (std::size_t i = 0; i < current_.size(); ++i) {
        const float tint = static_cast<float>(i % 3) * 0.12F;
        scene.objects.push_back(
            {Place(glm::mix(previous_[i].position, current_[i].position, blend),
                   std::lerp(previous_[i].spin, current_[i].spin, blend), Vec3{0.38F}),
             {0.30F + tint, 0.46F, 0.52F - tint}});
    }
}

} // namespace frontier
