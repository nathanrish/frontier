#pragma once

#include "frontier/gameplay/collision.h"
#include "frontier/gameplay/creatures.h"
#include "frontier/gameplay/figure.h"
#include "frontier/gameplay/horse.h"
#include "frontier/gameplay/models.h"
#include "frontier/gameplay/person.h"
#include "frontier/gameplay/player.h"
#include "frontier/gameplay/quest.h"
#include "frontier/gameplay/save.h"
#include "frontier/gameplay/settlement.h"
#include "frontier/gameplay/sky.h"
#include "frontier/gameplay/terrain_field.h"
#include "frontier/gameplay/weather.h"
#include "frontier/gameplay/world_view.h"
#include "frontier/runtime/engine.h"

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace frontier {

/// What the player hears, for the sound code in the page. Levels are 0 to 1. Counters go up by one
/// for each event. The order is a contract with web/audio.js.
struct SoundState {
    float wind{0.0F};
    float rain{0.0F};
    float river{0.0F};
    float night{0.0F};
    float fire{0.0F};
    float swimming{0.0F};
    float footsteps{0.0F}; ///< Counter.
    float hoofbeats{0.0F}; ///< Counter.
    float thunder{0.0F};   ///< Counter.
    float progress{0.0F};  ///< Counter.
    float talk{0.0F};      ///< Counter.
    float whistle{0.0F};   ///< Counter.
};

/// The FRONTIER game: owns the world, applies the player's input to it, and turns it into what
/// the engine draws.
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

    /// Scanned models from the page. They are used once the renderer has the images for them.
    [[nodiscard]] Result<void> SetModels(std::span<const std::byte> file);

    /// Realistic people from the page. Until they and their images are there, simple ones stand in.
    [[nodiscard]] Result<void> SetPeople(std::span<const std::byte> file);

    /// The realistic horse from the page. The simple one stands in until it is there.
    [[nodiscard]] Result<void> SetHorse(std::span<const std::byte> file);

    [[nodiscard]] SoundState Sound() const;
    /// Empty while there is nothing to save, as with the free camera.
    [[nodiscard]] std::string Save() const;
    /// Leaves the game as it was when the text is not a valid save.
    [[nodiscard]] Result<void> Restore(std::string_view text);

    /// Diagnostic: moves the free camera to a height above the ground.
    void PlaceCamera(Vec3 position, float yaw, float pitch);
    /// Diagnostic: moves the player, and the horse next to them, onto the ground at a place.
    void PlacePlayer(float x, float z);
    [[nodiscard]] const Camera& GetCamera() const noexcept { return camera_; }
    [[nodiscard]] const Settlement& Town() const noexcept { return town_; }

private:
    enum class Action : std::uint8_t { None, Talk, Collect, Mount, Dismount };
    /// A crate or barrel. It has a body only while there is ground under it.
    struct Loose {
        ModelPart part = ModelPart::Crate;
        BodyTransform current;
        BodyTransform previous;
        BodyHandle body;
    };
    struct Dialog {
        std::span<const Line> lines;
        std::size_t index{0};
    };
    struct Meshes {
        std::array<MeshHandle, kModelParts> parts{};
        MeshHandle buildings;
        MeshHandle windows;
        MeshHandle wagon;
        MeshHandle figure;
        std::array<std::array<MeshHandle, Cast::kLevels>, kBodies> people{};
        std::array<MeshHandle, HorseBody::kLevels> horse{};
        InstancesHandle identity;
    };

    [[nodiscard]] const Vec3& PlayerPosition() const;
    void StepPlayer(float step);
    void StepHorse(float step);
    void StepLoose();
    void UpdateAction();
    void Interact();
    void Mount();
    void Dismount();
    void Whistle();
    void Say(std::string_view speaker, std::string_view text, float seconds);
    [[nodiscard]] MoveIntent Intent() const;
    void DrawActors(float alpha);
    /// Draws everyone in people_, in the style the settings ask for.
    void DrawPeople(RenderScene& scene);
    /// Null until its file has been loaded and sent to the GPU.
    [[nodiscard]] const HorseBody* RealisticHorse() const;
    /// Works out the footing of a horse from the ground below it.
    void Settle(HorseDraw& horse) const;
    void DrawHorses(RenderScene& scene);
    void DrawCast(const Cast& cast, RenderScene& scene);
    void DrawRain(const Vec3& eye);
    void DrawBirds();
    [[nodiscard]] Result<void> UseScans(Renderer& renderer);
    void AddLights(float lamps, RenderScene& scene) const;

    RuntimeConfig config_;
    Logger& logger_;
    bool flying_;
    std::shared_ptr<const TerrainField> field_;
    Settlement town_;
    Bounds buildingBounds_;
    Bounds wagonBounds_;
    WorldView view_;
    std::unique_ptr<CollisionWorld> collision_;
    std::unique_ptr<Walker> player_; // Both are empty when physics could not start.
    std::unique_ptr<Walker> horse_;
    Creatures creatures_;
    WeatherDirector weather_;
    Quest quest_;
    std::vector<Loose> loose_;
    HumanLook look_;
    std::optional<Figure> figure_; ///< Only with the `figures` setting.
    std::optional<Cast> cast_;
    std::optional<HorseBody> horseBody_;
    std::vector<HorseDraw> horses_; ///< To draw this frame.
    std::vector<HumanDraw> people_;

    Camera camera_;
    FollowCamera follow_;
    InputState input_;
    float frameSeconds_{0.0F};
    bool jumpQueued_{false};
    bool interactQueued_{false};
    bool whistleQueued_{false};

    bool mounted_{false};
    float horseCalled_{0.0F}; ///< Seconds the horse keeps coming.
    float horseIdle_{0.0F};
    float horseGrazing_{0.0F};
    bool placed_{false}; ///< False until the ground under the player has loaded.
    Action action_{Action::None};
    std::optional<Entity> person_;
    std::optional<Dialog> dialog_;
    Line subtitle_;
    float subtitleSeconds_{0.0F};
    std::uint32_t talkCount_{0};
    std::uint32_t whistleCount_{0};

    DrawList draws_;
    Meshes meshes_;
    std::vector<MeshData> models_;
    bool scanned_{false}; ///< The scanned meshes are in use.
    double hour_{8.5};
    double seconds_{0.0};
};

} // namespace frontier
