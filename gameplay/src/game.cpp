#include "frontier/gameplay/game.h"

#include "frontier/core/json.h"
#include "frontier/gameplay/fly_camera.h"

#include <cmath>

namespace frontier {

Game::Game(const RuntimeConfig& config, Logger& logger)
    : config_(config), logger_(logger), field_(std::make_shared<const TerrainField>()),
      view_(field_), hour_(config.startHour) {
    for (const WeatherPreset& preset : WeatherPresets()) {
        if (preset.name == config_.weather) {
            weather_ = preset.weather;
        }
    }
}

void Game::OnStart() {
    camera_.nearPlane = 0.2F;
    camera_.farPlane = 6000.0F;
    camera_.position = field_->Ground(-20.0F, 190.0F) + Vec3{0.0F, 6.0F, 0.0F};
}

void Game::OnFrame(const InputState& input, double deltaSeconds) {
    UpdateFlyCamera(camera_, input, static_cast<float>(deltaSeconds),
                    field_->Height(camera_.position.x, camera_.position.z));
}

void Game::PlaceCamera(Vec3 position, float yaw, float pitch) {
    position.y += std::max(0.0F, field_->Height(position.x, position.z));
    camera_.position = position;
    camera_.yaw = yaw;
    camera_.pitch = pitch;
}

void Game::OnFixedUpdate(double stepSeconds, JobSystem& /*jobs*/) {
    seconds_ += stepSeconds;
    if (config_.dayMinutes > 0.0) {
        hour_ = std::fmod(hour_ + (stepSeconds * 24.0 / (config_.dayMinutes * 60.0)), 24.0);
    }
}

Result<void> Game::OnGraphicsReady(Renderer& renderer) {
    return view_.OnGraphicsReady(renderer);
}

void Game::OnGraphicsLost() noexcept {
    view_.OnGraphicsLost();
}

void Game::OnStream(Renderer& renderer, JobSystem& jobs, const QualitySettings& quality) {
    if (auto streamed = view_.Stream(camera_.position, renderer, jobs, quality); !streamed) {
        logger_.Write(LogLevel::Warn, "world", "cell upload failed, will retry",
                      {{"reason", Describe(streamed.error())}});
    }
}

void Game::OnExtract(double /*alpha*/, RenderScene& scene) {
    scene.camera = camera_;
    scene.environment = EvaluateEnvironment(hour_, weather_, seconds_, weather_.rain);
    view_.Extract(scene);
}

std::string Game::StatusJson() const {
    const WorldView::Status status = view_.GetStatus();
    JsonObject json;
    json.Number("hour", hour_);
    json.Integer("chunksActive", status.chunks.active);
    json.Integer("chunksPending",
                 status.chunks.requested + status.chunks.loading + status.chunks.ready);
    json.Integer("grassCells", status.grass.active);
    json.Number("completeRadius", static_cast<double>(status.completeRadius));
    return json.Finish();
}

} // namespace frontier
