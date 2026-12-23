#pragma once

#include "frontier/runtime/engine.h"

#include <vector>

namespace frontier {

/// M0 proof scene: a spinning cube, a ring of orbiting cubes updated by the job system, and a
/// free-flying camera. WASD or arrows move, Q and E change height, Shift is faster, dragging looks
/// around, and the wheel changes the field of view.
class DemoScene final : public IApplication {
public:
    static constexpr std::size_t kOrbiters = 96;

    void OnStart() override;
    void OnFrame(const InputState& input, double deltaSeconds) override;
    void OnFixedUpdate(double stepSeconds, JobSystem& jobs) override;
    void OnExtract(double alpha, RenderScene& scene) override;
    void OnShutdown() noexcept override {}

    [[nodiscard]] const Camera& GetCamera() const noexcept { return camera_; }

private:
    struct Orbiter {
        Vec3 position{0.0F};
        float spin{0.0F};
    };

    [[nodiscard]] static Orbiter Evaluate(std::size_t index, double time);

    Camera camera_;
    double time_{0.0};
    double previousTime_{0.0};
    std::vector<Orbiter> previous_;
    std::vector<Orbiter> current_;
};

} // namespace frontier
