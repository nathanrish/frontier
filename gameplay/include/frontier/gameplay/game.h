#pragma once

#include "frontier/gameplay/sky.h"
#include "frontier/gameplay/terrain_field.h"
#include "frontier/gameplay/world_view.h"
#include "frontier/runtime/engine.h"

#include <memory>
#include <string>

namespace frontier {

/// The FRONTIER game: owns the world and turns it into what the engine draws.
class Game final : public IApplication {
public:
    Game(const RuntimeConfig& config, Logger& logger);

    void OnStart() override;
    void OnFrame(const InputState& input, double deltaSeconds) override;
    void OnFixedUpdate(double stepSeconds, JobSystem& jobs) override;
    void OnExtract(double alpha, RenderScene& scene) override;
    void OnShutdown() noexcept override {}
    Result<void> OnGraphicsReady(Renderer& renderer) override;
    void OnGraphicsLost() noexcept override;
    void OnStream(Renderer& renderer, JobSystem& jobs, const QualitySettings& quality) override;
    [[nodiscard]] std::string StatusJson() const override;

    /// Diagnostic: moves the free camera to a height above the ground.
    void PlaceCamera(Vec3 position, float yaw, float pitch);
    [[nodiscard]] const Camera& GetCamera() const noexcept { return camera_; }

private:
    RuntimeConfig config_;
    Logger& logger_;
    std::shared_ptr<const TerrainField> field_;
    WorldView view_;
    Camera camera_;
    Weather weather_;
    double hour_{8.5};
    double seconds_{0.0};
};

} // namespace frontier
