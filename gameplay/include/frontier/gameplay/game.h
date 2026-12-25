#pragma once

#include "frontier/gameplay/collision.h"
#include "frontier/gameplay/creatures.h"
#include "frontier/gameplay/figure.h"
#include "frontier/gameplay/gunfight.h"
#include "frontier/gameplay/horse.h"
#include "frontier/gameplay/models.h"
#include "frontier/gameplay/person.h"
#include "frontier/gameplay/player.h"
#include "frontier/gameplay/player_body.h"
#include "frontier/gameplay/quest.h"
#include "frontier/gameplay/save.h"
#include "frontier/gameplay/settlement.h"
#include "frontier/gameplay/sky.h"
#include "frontier/gameplay/terrain_field.h"
#include "frontier/gameplay/train.h"
#include "frontier/gameplay/weather.h"
#include "frontier/gameplay/world_view.h"
#include "frontier/runtime/engine.h"

#include <array>
#include <cstddef>
#include <deque>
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
    float shots{0.0F};     ///< Counter.
    float gangShots{0.0F}; ///< Counter.
    float blasts{0.0F};    ///< Counter.
    float breaks{0.0F};    ///< Counter. Wood giving way.
    float hurts{0.0F};     ///< Counter.
    float reloads{0.0F};   ///< Counter.
    float tension{0.0F};   ///< A fight is going on.
    float rumble{0.0F};    ///< Snow coming down a mountain.
    float train{0.0F};     ///< How near and how fast it is.
    float horn{0.0F};      ///< Counter. The steam whistle.
    float squeal{0.0F};    ///< Its brakes.
};

/// What Ruth Cole wrote, and what the player makes of it.
[[nodiscard]] std::span<const Line> LetterLines(std::size_t letter);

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

    /// The player's own body: its shapes first, then what it wears, piece by piece. An empty file
    /// takes a piece off. ShapePlayer makes the changes visible.
    [[nodiscard]] Result<void> SetPlayerBody(std::span<const std::byte> file);
    [[nodiscard]] Result<void> DressPlayer(PlayerBody::Slot slot, std::span<const std::byte> file);
    void ShapePlayer(const PlayerShape& shape);

    /// How the player is shown while their character is being changed.
    struct Portrait {
        float turn{0.0F};  ///< Radians from facing the camera.
        float close{0.0F}; ///< 0 shows the whole body, 1 the face.
        float aside{0.0F}; ///< Where they stand, in half heights of the view right of the middle.
    };
    /// Shows the player from the front, or goes back to the game. Returns false when this is no
    /// moment for it, as in a fight.
    bool ShowPortrait(const std::optional<Portrait>& portrait);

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
    [[nodiscard]] const Gunfight& Fight() const noexcept { return fight_; }
    [[nodiscard]] const Train& LastTrain() const noexcept { return train_; }

private:
    enum class Action : std::uint8_t {
        None,
        Talk,
        Collect,
        Kindle,
        Mount,
        Dismount,
        Judge,
        Leap,
        Brake
    };
    struct TimedLine {
        Line line;
        float seconds{3.0F};
    };
    /// The player off their feet, until they get up again.
    struct Fall {
        HumanTumble body;
        float seconds{0.0F};
        bool beaten{false}; ///< Out of health. The fight then starts over.
    };
    struct HorseFall {
        HorseTumble body;
        float seconds{0.0F};
    };
    struct Checkpoint {
        Motion player;
        Motion horse;
        bool mounted{false};
    };
    struct Dialog {
        std::vector<Line> lines;
        std::size_t index{0};
    };
    struct Meshes {
        std::array<MeshHandle, kModelParts> parts{};
        MeshHandle buildings;
        MeshHandle windows;
        MeshHandle wagon;
        MeshHandle mine;
        MeshHandle figure;
        std::array<std::array<MeshHandle, Cast::kLevels>, kBodies> people{};
        std::array<MeshHandle, HorseBody::kLevels> horse{};
        InstancesHandle identity;
    };

    /// Where the player stands for their portrait, and from where they are seen.
    struct Studio {
        Vec3 position{0.0F};
        float yaw{0.0F}; ///< Of the camera.
    };

    [[nodiscard]] const Vec3& PlayerPosition() const;
    [[nodiscard]] bool MayPose() const;
    [[nodiscard]] Studio FindStudio() const;
    void PlacePortraitCamera(const Portrait& portrait);
    [[nodiscard]] Result<void> UploadRider(Renderer& renderer);
    void StepPlayer(float step);
    void StepHorse(float step);
    /// Speaks the lines that are due, and moves the story on.
    void StepStory(float step);
    /// Starts, follows and ends the ambush at the ford.
    void StepAmbush();
    // The hunt for the gang in the mountains, in game_hunt.cpp.
    void StepHunt(float step);
    void StepTrail(float step);
    void StepAssault();
    /// Tully, once the player has decided about him, and Ruth.
    void TellVerdict(Quest::Fate fate);
    // The train, in game_train.cpp.
    void StepTrain(float step);
    void StepLastTrain(float step);
    [[nodiscard]] Result<void> PrepareTrain();
    /// Puts the train and the bridge where the story has them.
    void SetRailway();
    void SetBridge(bool stands);
    [[nodiscard]] bool BridgeStands() const;
    void TellVane(Quest::Fate fate);
    [[nodiscard]] bool Aboard() const;
    /// Loaded ground or a train car holds up whatever is there.
    [[nodiscard]] bool Carried(const Vec3& at) const;
    [[nodiscard]] bool LeverInReach() const;
    void PullBrake();
    [[nodiscard]] std::optional<Vec3> LeapTarget() const;
    void LeapAboard();
    /// Whoever comes off a moving train does not stay on their feet.
    void LandHard();
    [[nodiscard]] Vec2 RoofWind() const;
    void DrawRailway(float alpha);
    [[nodiscard]] CampCrew Crew() const;
    /// The fight that is prepared, or was, is the one at the mine.
    [[nodiscard]] bool CampPrepared() const {
        return prepared_ && fight_.Site().chief == Chief::Tully;
    }
    /// How near an outlaw has to be to notice the player.
    [[nodiscard]] float SeenFrom() const;
    /// How well the tracks can still be made out, 0 to 1.
    [[nodiscard]] float Tracks() const;
    [[nodiscard]] std::optional<std::size_t> ColdFireNear(const Vec3& at) const;
    /// Every fire that burns.
    [[nodiscard]] std::vector<Vec3> Hearths() const;
    void DrawHunt(float time, RenderScene& scene);
    void StepFight(float step);
    void StepFalls(float step);
    void KnockDown(const Vec3& velocity, bool horseToo, bool beaten);
    void StartOver();
    /// Back to just before the fight.
    void Rewind(std::string_view remark);
    /// Sets up the next fight, or those who ride along after one.
    void PrepareFight();
    void Judge(Quest::Fate fate);
    [[nodiscard]] bool MayShoot() const;
    [[nodiscard]] bool Aiming() const;
    [[nodiscard]] AnimalMotion HorseGait(float alpha) const;
    [[nodiscard]] HumanDraw PlayerDraw(float alpha) const;
    [[nodiscard]] bool RealisticPeople() const;
    /// Where a rider sits, and where a shot leaves the barrel, on the bodies in use.
    [[nodiscard]] Pose Seat(const AnimalMotion& motion) const;
    [[nodiscard]] Vec3 Muzzle(const HumanDraw& person) const;
    [[nodiscard]] HorseDraw PlayerHorseDraw(float alpha) const;
    void UpdateAction();
    void Interact();
    void Mount();
    void Dismount();
    void Whistle();
    void Say(std::string_view speaker, std::string_view text, float seconds);
    /// Lines that follow each other by themselves, while the player keeps moving.
    void Tell(std::span<const Line> lines);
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
    void DrawFalling(const Vec3& eye, const Vec3& daylight);
    /// Dust and loose snow that the wind carries past.
    void DrawDrift(const Vec3& eye, std::vector<Puff>& puffs) const;
    void StepWeather(float step);
    void StrikeLightning();
    [[nodiscard]] Clock Now() const { return {day_, hour_}; }
    [[nodiscard]] Place PlaceAt(const Vec3& at) const;
    /// Degrees Celsius where the player is.
    [[nodiscard]] float TemperatureHere() const;
    /// Slows a walker down, and lets the wind push.
    void Hinder(MoveIntent& intent, bool rider) const;
    /// What people have to say about the weather. Empty when it is nothing special.
    [[nodiscard]] std::string_view WeatherRemark() const;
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
    Bounds mineBounds_;
    WorldView view_;
    std::unique_ptr<CollisionWorld> collision_;
    std::unique_ptr<Walker> player_; // Both are empty when physics could not start.
    std::unique_ptr<Walker> horse_;
    Creatures creatures_;
    WeatherDirector weather_;
    Exposure exposure_;
    Quest quest_;
    Gunfight fight_;
    Vitality vitality_;
    HumanLook look_;
    std::optional<Figure> figure_; ///< Only with the `figures` setting.
    std::optional<Cast> cast_;
    std::optional<HorseBody> horseBody_;
    std::optional<PlayerBody> playerBody_;
    PlayerShape playerShape_;
    bool reshaped_{false}; ///< The player's new body is not on the GPU yet.
    std::optional<Portrait> portrait_;
    Studio studio_;
    std::vector<HorseDraw> horses_; ///< To draw this frame.
    std::vector<HumanDraw> people_;

    Camera camera_;
    FollowCamera follow_;
    InputState input_;
    float frameSeconds_{0.0F};
    bool jumpQueued_{false};
    bool interactQueued_{false};
    bool whistleQueued_{false};
    bool weatherQueued_{false};
    bool fireQueued_{false};
    bool reloadQueued_{false};
    bool throwQueued_{false};
    bool otherQueued_{false}; ///< The second of two choices.

    std::optional<Fall> fall_;
    std::optional<HorseFall> horseFall_;
    std::optional<HumanLimbs> riseFrom_;
    std::optional<HorseLimbs> horseRiseFrom_;
    float rise_{1.0F}; ///< 0 to 1 while getting up.
    float horseRise_{1.0F};
    std::optional<Checkpoint> checkpoint_;
    bool prepared_{false};             ///< The gang is, or was, in the world.
    std::optional<std::uint32_t> leg_; ///< Of the trail, once the player is on it.
    float filled_{0.0F};               ///< Seconds that snow has fallen on the tracks.
    bool slid_{false};                 ///< The slope above the mine has come down.
    std::array<bool, HighCamp::kLetters> lit_{};
    float drawn_{0.0F}; ///< Seconds until the revolver goes back in its holster.
    float aim_{0.0F};
    float noise_{0.0F}; ///< Seconds that a shot keeps animals away.
    float slow_{0.0F};  ///< Real seconds of slow motion left.
    std::uint32_t hurts_{0};
    std::deque<TimedLine> script_;

    Train train_;
    bool braked_{false}; ///< The player has pulled the lever.
    bool blown_{false};  ///< The bridge is gone.
    bool toldVane_{false};
    std::uint32_t horns_{0};
    float fuse_{0.0F}; ///< Seconds that the train has stood before the bridge.
    float lost_{0.0F}; ///< Seconds since it went over the edge.
    float ride_{0.0F}; ///< Seconds that the player has been chasing it.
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
    std::uint32_t day_{0};
    double hour_{8.5};
    Vec3 rainDrift_{0.0F}; ///< How far drops, flakes and dust have come, wrapped.
    Vec3 snowDrift_{0.0F};
    Vec3 dustDrift_{0.0F};
    std::uint32_t strikesSeen_{0};
    std::uint32_t weatherChanges_{0}; ///< Counts the player's own choices.
    float complaint_{0.0F};           ///< Seconds until the player may speak of heat or cold again.
    float breath_{0.0F};
    double seconds_{0.0};
};

} // namespace frontier
