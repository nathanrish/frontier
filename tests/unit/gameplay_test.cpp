#include "frontier/gameplay/fly_camera.h"
#include "frontier/gameplay/game.h"
#include "frontier/gameplay/prop_meshes.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace frontier {
namespace {

constexpr double kStep = 1.0 / 60.0;

/// Plays the real game without graphics, the way the engine would drive it.
class Session {
public:
    explicit Session(RuntimeConfig config = MakeConfig()) : jobs(3), game(config, logger) {
        game.OnStart();
    }

    static RuntimeConfig MakeConfig() {
        RuntimeConfig config;
        config.weather = "clear";
        config.startHour = 10.0;
        return config;
    }

    void Frame() {
        game.OnFrame(input, kStep);
        game.OnFixedUpdate(kStep, jobs);
        input.ClearDeltas();
        scene = {};
        game.OnExtract(1.0, scene);
    }
    void Run(double seconds) {
        for (int i = 0; i < static_cast<int>(seconds / kStep); ++i) {
            Frame();
        }
    }
    bool RunUntil(double limitSeconds, const std::function<bool()>& done) {
        for (int i = 0; i < static_cast<int>(limitSeconds / kStep); ++i) {
            if (done()) {
                return true;
            }
            Frame();
        }
        return done();
    }
    /// Loads the ground. Wall-clock time matters here because background jobs do the work.
    bool Settle() {
        for (int i = 0; i < 4000; ++i) {
            Frame();
            if (Flag("placed")) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    }
    void Tap(Key key) {
        input.Set(key, true);
        Frame();
        input.Set(key, false);
        Frame();
    }
    /// Turns the camera so that W leads towards a place.
    void Face(float x, float z) {
        const double wanted = glm::degrees(std::atan2(x - Value("x"), -(z - Value("z"))));
        const double turn = std::remainder(wanted - Value("heading"), 360.0);
        input.pointerDeltaX = static_cast<float>(glm::radians(turn)) / kLookRadiansPerPixel;
    }
    double DistanceTo(float x, float z) const { return std::hypot(Value("x") - x, Value("z") - z); }

    std::string Raw(const std::string& key) const {
        const std::string json = game.StatusJson();
        const std::string name = "\"" + key + "\":";
        const std::size_t at = json.find(name);
        if (at == std::string::npos) {
            return {};
        }
        const std::size_t start = at + name.size();
        return json.substr(start,
                           json.find_first_of(json[start] == '"' ? "\"" : ",}", start + 1) - start);
    }
    double Value(const std::string& key) const { return std::strtod(Raw(key).c_str(), nullptr); }
    bool Flag(const std::string& key) const { return Raw(key) == "true"; }

    InputState input;
    RenderScene scene;
    JobSystem jobs;
    Logger logger{LogLevel::Error};
    Game game;
};

TEST(Settlement, IsSolidLitAndOnTheGround) {
    const TerrainField field;
    const Settlement town = BuildSettlement(field);
    EXPECT_GT(town.buildings.indices.size(), 3000U);
    EXPECT_GT(town.windows.indices.size(), 300U);
    EXPECT_GT(town.colliders.size(), 100U);
    EXPECT_GE(town.doors.size(), 11U);
    for (const Vec3& item : town.mail) {
        EXPECT_NEAR(item.y, field.Height(item.x, item.z), 0.2F);
        EXPECT_LT(glm::distance(item, town.wagonPosition), 15.0F);
        EXPECT_GT(field.Normal(item.x, item.z).y, 0.75F);
    }
}

TEST(Props, ScannedVersionsUseImagesAndKeepTheirSize) {
    // Stand-ins for the packed models.
    MeshBuilder builder;
    builder.Box({0.0F, 0.0F, 0.0F}, {1.0F, 2.0F, 3.0F});
    const std::vector<MeshData> models(kScannedModels, builder.Take());
    for (std::size_t i = 0; i < static_cast<std::size_t>(PropKind::Count); ++i) {
        const auto kind = static_cast<PropKind>(i);
        const PropMesh drawn = BuildPropMesh(kind);
        const PropMesh scanned = BuildScannedPropMesh(kind, models);
        ASSERT_FALSE(scanned.nearby.indices.empty()) << i;
        ASSERT_FALSE(scanned.distant.indices.empty()) << i;
        EXPECT_EQ(HasLeafCards(kind), !scanned.middle.indices.empty()) << i;
        if (HasLeafCards(kind)) {
            // Close trees swap for distant ones in view, so they must be about as tall.
            const float height = drawn.nearby.ComputeBounds().max.y;
            EXPECT_NEAR(scanned.nearby.ComputeBounds().max.y, height, height * 0.35F) << i;
            EXPECT_NEAR(scanned.middle.ComputeBounds().max.y, height, height * 0.35F) << i;
            EXPECT_LT(scanned.middle.indices.size(), scanned.nearby.indices.size()) << i;
        }
    }
    EXPECT_FALSE(BuildGrassCards().indices.empty());
}

TEST(PropMeshes, EveryShapeOfTreeHasItsOwnPicture) {
    const std::vector<MeshData> models(kScannedModels, BuildPropMesh(PropKind::Boulder).distant);
    std::set<std::uint32_t> rows;
    for (const PropKind kind : {PropKind::Oak, PropKind::Pine}) {
        ASSERT_GT(ShapesOf(kind), 1);
        for (int shape = 0; shape < ShapesOf(kind); ++shape) {
            const PropMesh tree = BuildScannedPropMesh(kind, models, shape);
            const Bounds card = tree.picture.ComputeBounds();
            const Bounds whole = tree.nearby.ComputeBounds();
            EXPECT_NEAR(card.max.y, whole.max.y, 0.01F);
            EXPECT_LT(card.min.y, -0.3F); // Reaches into the ground, for trees on slopes.
            EXPECT_EQ(card.min.z, card.max.z);
            EXPECT_LT(card.max.x, 5.7F); // Must fit the picture.
            EXPECT_LT(card.max.y, 10.9F);
            EXPECT_NEAR(tree.distant.ComputeBounds().max.y, whole.max.y, 1.5F); // Its shadow.
            std::uint32_t low = 0xFFFFU;
            std::uint32_t high = 0;
            for (const Vertex& vertex : tree.picture.vertices) {
                EXPECT_LE(vertex.uv & 0xFFFFU, 0x2000U); // The first of eight in the row.
                EXPECT_EQ(vertex.normal >> 24U,
                          static_cast<std::uint32_t>(SurfaceKind::TreePicture) * 8U);
                low = std::min(low, vertex.uv >> 16U);
                high = std::max(high, vertex.uv >> 16U);
            }
            EXPECT_EQ(low / 0x2000U, (high - 1U) / 0x2000U);
            EXPECT_TRUE(rows.insert(low / 0x2000U).second);
        }
    }
    EXPECT_TRUE(BuildScannedPropMesh(PropKind::Shrub, models).picture.indices.empty());
}

TEST(PropMeshes, ShapesOfTreesAreMixedEvenly) {
    std::array<int, static_cast<std::size_t>(ShapesOf(PropKind::Oak))> found{};
    for (int i = 0; i < 3000; ++i) {
        const auto step = static_cast<float>(i);
        const PropPlacement place{.position = {step * 1.37F, 0.0F, step * -0.61F}};
        ++found.at(static_cast<std::size_t>(ShapeAt(PropKind::Oak, place)));
    }
    for (const int count : found) {
        EXPECT_GT(count, 850);
    }
    EXPECT_EQ(ShapeAt(PropKind::Boulder, {.position = {5.0F, 1.0F, 2.0F}}), 0);
}

TEST(Walker, WalksRunsAndTurns) {
    Session session;
    ASSERT_TRUE(session.Settle());
    session.Face(-60.0F, 0.0F);
    const double startX = session.Value("x");
    session.input.Set(Key::W, true);
    session.Run(2.0);
    EXPECT_NEAR(session.Value("speed"), 2.6, 0.2);
    EXPECT_LT(session.Value("x"), startX - 4.0);
    EXPECT_TRUE(session.Flag("grounded"));
    session.input.Set(Key::Shift, true);
    session.Run(1.0);
    EXPECT_NEAR(session.Value("speed"), 6.0, 0.3);
    session.input.Set(Key::W, false);
    session.Run(1.0);
    EXPECT_LT(session.Value("speed"), 0.1);
    EXPECT_NEAR(session.Value("y"), TerrainField::kTownHeight, 0.1);
}

TEST(Walker, JumpsOnceAndLands) {
    Session session;
    ASSERT_TRUE(session.Settle());
    session.Run(0.3);
    const double ground = session.Value("y");
    session.Tap(Key::Space);
    double highest = ground;
    for (int i = 0; i < 70; ++i) {
        session.Frame();
        highest = std::max(highest, session.Value("y"));
    }
    EXPECT_GT(highest, ground + 0.7);
    EXPECT_NEAR(session.Value("y"), ground, 0.05);
    EXPECT_TRUE(session.Flag("grounded"));
}

TEST(Walker, HousesAreSolid) {
    Session session;
    ASSERT_TRUE(session.Settle());
    session.game.PlacePlayer(-31.0F, 5.0F);
    ASSERT_TRUE(session.Settle());
    session.input.Set(Key::W, true);
    for (int i = 0; i < 300; ++i) {
        session.Face(-31.0F, 40.0F);
        session.Frame();
    }
    EXPECT_LT(session.Value("z"), 13.0);
}

TEST(Walker, SwimsAcrossDeepWater) {
    Session session;
    const float z = 320.0F;
    const float river = TerrainField::RiverCenter(z);
    session.game.PlacePlayer(river - 45.0F, z);
    ASSERT_TRUE(session.Settle());
    session.input.Set(Key::W, true);
    session.input.Set(Key::Shift, true);
    bool swam = false;
    const bool crossed = session.RunUntil(60.0, [&] {
        session.Face(river + 60.0F, z);
        swam = swam || session.Flag("swimming");
        if (session.Flag("swimming")) {
            EXPECT_GT(session.Value("y"), -1.7);
        }
        return session.Value("x") > river + 35.0F;
    });
    EXPECT_TRUE(swam);
    EXPECT_TRUE(crossed);
    EXPECT_FALSE(session.Flag("swimming"));
}

TEST(Horse, MountsRidesDismountsAndComesWhenCalled) {
    Session session;
    ASSERT_TRUE(session.Settle());
    const Vec3 horse = session.game.Town().horseStart;
    session.input.Set(Key::W, true);
    ASSERT_TRUE(session.RunUntil(10.0, [&] {
        session.Face(horse.x, horse.z);
        return session.Raw("prompt") == "\"Mount";
    })) << session.game.StatusJson();
    session.input.Set(Key::W, false);
    session.Tap(Key::E);
    EXPECT_TRUE(session.Flag("mounted"));

    session.Face(-75.0F, 5.0F);
    session.input.Set(Key::W, true);
    session.input.Set(Key::Shift, true);
    session.Run(4.0);
    EXPECT_GT(session.Value("speed"), 10.0);
    session.input.Set(Key::W, false);
    session.input.Set(Key::Shift, false);
    session.Run(3.0);
    session.Tap(Key::E);
    EXPECT_FALSE(session.Flag("mounted"));
    EXPECT_LT(session.Value("horseDistance"), 2.0);

    session.game.PlacePlayer(-300.0F, 300.0F);
    ASSERT_TRUE(session.Settle());
    session.input.Set(Key::W, true);
    session.Face(-300.0F, 400.0F);
    session.Run(8.0);
    session.input.Set(Key::W, false);
    EXPECT_GT(session.Value("horseDistance"), 12.0);
    session.Tap(Key::H);
    EXPECT_TRUE(session.RunUntil(20.0, [&] { return session.Value("horseDistance") < 3.5; }));
}

/// The whole story, played with the keyboard and mouse only, including the ride there.
TEST(Story, CanBeFinishedFromStartToEnd) {
    Session session;
    ASSERT_TRUE(session.Settle());
    const Settlement& town = session.game.Town();
    const auto walkTo = [&](const Vec3& target, double reach, double seconds) {
        session.input.Set(Key::W, true);
        const bool arrived = session.RunUntil(seconds, [&] {
            session.Face(target.x, target.z);
            return session.DistanceTo(target.x, target.z) < reach;
        });
        session.input.Set(Key::W, false);
        session.Run(0.5);
        return arrived;
    };
    const auto talk = [&] {
        for (int i = 0; i < 12 && (i == 0 || !session.Raw("line").empty()); ++i) {
            session.Tap(Key::E);
            if (session.Raw("line") == "\"") {
                break;
            }
        }
    };
    ASSERT_TRUE(walkTo({town.marshal.x, 0.0F, -6.0F}, 1.0, 20.0));
    ASSERT_TRUE(walkTo(town.marshal, 2.2, 10.0)) << session.game.StatusJson();
    ASSERT_EQ(session.Raw("prompt"), "\"Speak with the marshal");
    talk();
    ASSERT_EQ(session.Value("stage"), 1.0) << session.game.StatusJson();

    session.Tap(Key::H);
    ASSERT_TRUE(walkTo({town.marshal.x, 0.0F, -5.0F}, 1.0, 10.0));
    ASSERT_TRUE(session.RunUntil(25.0, [&] { return session.Raw("prompt") == "\"Mount"; }))
        << session.game.StatusJson();
    session.Tap(Key::E);
    ASSERT_TRUE(session.Flag("mounted"));

    session.input.Set(Key::Shift, true);
    const auto road = TerrainField::Road();
    for (std::size_t i = 5; i < road.size(); ++i) {
        ASSERT_TRUE(walkTo({road[i].x, 0.0F, road[i].y}, 9.0, 60.0))
            << "road point " << i << " " << session.game.StatusJson();
    }
    session.input.Set(Key::Shift, false);
    EXPECT_EQ(session.Value("stage"), 2.0) << session.game.StatusJson();
    session.Run(1.5);
    session.Tap(Key::E);
    ASSERT_FALSE(session.Flag("mounted")) << session.game.StatusJson();
    for (const Vec3& item : town.mail) {
        const double before = session.Value("mail");
        for (int attempt = 0; attempt < 6 && session.Raw("prompt") != "\"Pick up"; ++attempt) {
            // Sidestep the wreck when it is in the way, as a person would.
            session.input.Set(attempt % 2 == 0 ? Key::D : Key::A, attempt > 0);
            session.Run(attempt > 0 ? 0.7 : 0.0);
            session.input.Set(Key::D, false);
            session.input.Set(Key::A, false);
            walkTo(item, 1.5, 8.0);
        }
        session.Tap(Key::E);
        ASSERT_NE(session.Value("mail"), before) << session.game.StatusJson();
    }
    EXPECT_EQ(session.Value("stage"), 3.0);

    session.game.PlacePlayer(town.marshal.x, -5.0F);
    ASSERT_TRUE(session.Settle());
    ASSERT_TRUE(walkTo(town.marshal, 2.2, 10.0));
    talk();
    EXPECT_EQ(session.Value("stage"), 4.0) << session.game.StatusJson();
}

TEST(Saving, CarriesOnWhereThePlayerLeftOff) {
    std::string saved;
    {
        Session session;
        EXPECT_TRUE(session.game.Save().empty()); // Nothing to save before the world is there.
        session.game.PlacePlayer(420.0F, 200.0F);
        ASSERT_TRUE(session.Settle());
        session.Run(0.5);
        saved = session.game.Save();
    }
    Session session;
    ASSERT_TRUE(session.game.Restore(saved).has_value());
    ASSERT_TRUE(session.Settle());
    session.Run(0.5);
    EXPECT_NEAR(session.Value("x"), 420.0, 1.0);
    EXPECT_NEAR(session.Value("z"), 200.0, 1.0);
    EXPECT_TRUE(session.Flag("grounded"));
}

/// Someone with a steady hand, riding home with the mail.
class Gunslinger : public Session {
public:
    explicit Gunslinger(RuntimeConfig config = MakeConfig()) : Session(std::move(config)) {}
    bool Begin() {
        SaveData data{.hour = 10.0, .stage = 3, .mail = 15, .mounted = true};
        data.player = data.horse = {field.Ground(345.0F, 30.0F) + Vec3{0.0F, 0.2F, 0.0F},
                                    YawOf({-1.0F, 0.0F})};
        return game.Restore(Encode(data)).has_value() && Settle();
    }
    /// Turns towards a place, and shoots when on target.
    void Aim(const Vec3& at) {
        input.secondaryDown = true;
        const Vec3 to = glm::normalize(at - scene.camera.position);
        const float turn = std::remainder(YawOf({to.x, to.z}) - scene.camera.yaw,
                                          2.0F * std::numbers::pi_v<float>);
        const float lift = std::asin(to.y) - scene.camera.pitch;
        const float slower = Flag("aiming") ? 0.6F : 1.0F;
        input.pointerDeltaX = -turn / (kLookRadiansPerPixel * slower);
        input.pointerDeltaY = -lift / (kLookRadiansPerPixel * slower);
        input.clicked = std::abs(turn) + std::abs(lift) < 0.012F;
    }
    /// Shoots at the nearest outlaw who can still fight.
    void Fight() {
        input.secondaryDown = false;
        // The leader stays in the saddle until the others are down.
        const bool chase = Value("stage") == 6.0 || Value("stage") == 12.0;
        if (const auto nearest = game.Fight().Outlaws().Nearest(scene.camera.position, chase)) {
            Aim(*nearest);
        }
        Frame();
    }
    /// Gives up when the player falls, because the story then goes back to before the fight.
    bool FightUntil(double stage, int seconds) {
        const double from = Value("stage");
        for (int i = 0; i < seconds * 60 && Value("stage") != stage && Value("stage") >= from;
             ++i) {
            // Hard after whoever runs, and closer to whoever stays in cover.
            const bool chase = Value("stage") == 6.0 || Value("stage") == 12.0;
            const auto last = game.Fight().Outlaws().Nearest(scene.camera.position, false);
            const bool far = last && glm::distance(*last, scene.camera.position) > 28.0F;
            input.Set(Key::W, chase || (i > 40 * 60 && far));
            input.Set(Key::Shift, chase);
            Fight();
        }
        input.ReleaseAll();
        return Value("stage") == stage;
    }

    /// Who falls may try again, just like a person. Fights are not the same every time.
    bool Win(const std::function<bool()>& attempt) {
        for (int i = 0; i < 5; ++i) {
            if (attempt()) {
                return true;
            }
            input.ReleaseAll();
            RunUntil(15.0, [&] { return !Flag("down"); });
            Settle();
        }
        return false;
    }

    TerrainField field;
};

TEST(Ambush, CanBeWonAndTheLeaderBroughtHome) {
    Gunslinger rider;
    ASSERT_TRUE(rider.Begin());
    ASSERT_TRUE(rider.RunUntil(5.0, [&] { return rider.Value("outlaws") == 7.0; }))
        << rider.game.StatusJson();
    rider.input.Set(Key::W, true);
    ASSERT_TRUE(rider.RunUntil(20.0, [&] { return rider.Value("stage") == 5.0; }));
    rider.input.Set(Key::W, false);
    // What is saved now is the moment before.
    const auto saved = Decode(rider.game.Save());
    ASSERT_TRUE(saved.has_value());
    EXPECT_EQ(saved->stage, 3U);

    ASSERT_TRUE(rider.Win([&] {
        rider.input.Set(Key::W, true);
        const bool there = rider.RunUntil(20.0, [&] { return rider.Value("stage") == 5.0; });
        rider.input.Set(Key::W, false);
        return there && rider.FightUntil(6.0, 240) && rider.FightUntil(7.0, 240);
    })) << rider.game.StatusJson();
    EXPECT_GT(rider.Value("hits"), 5.0);

    // Walk up to Cole, and choose.
    const auto approach = [&] {
        rider.Face(rider.game.Fight().Outlaws().LeaderPosition().x,
                   rider.game.Fight().Outlaws().LeaderPosition().z);
        rider.input.Set(Key::W, true);
        rider.Frame();
        // Around whatever is in the way.
        for (int i = 0; rider.Value("speed") < 0.8 && i < 90; ++i) {
            rider.input.Set(Key::W, i > 60);
            rider.input.Set(Key::D, true);
            rider.Frame();
        }
        rider.input.Set(Key::D, false);
        return rider.Raw("choice") == "\"Let him go";
    };
    ASSERT_TRUE(rider.RunUntil(60.0, approach)) << rider.game.StatusJson();
    rider.input.ReleaseAll();
    rider.Tap(Key::E);
    EXPECT_EQ(rider.Value("fate"), 1.0);
    EXPECT_EQ(rider.Value("stage"), 3.0);

    // He follows to town, and the marshal has something to say about it.
    const Settlement town = BuildSettlement(rider.field);
    rider.game.PlacePlayer(town.marshal.x, -5.0F);
    ASSERT_TRUE(rider.Settle());
    rider.Run(6.0);
    const Vec3 cole = rider.game.Fight().Outlaws().LeaderPosition();
    EXPECT_LT(rider.DistanceTo(cole.x, cole.z), 50.0);
    // Still a prisoner after a break.
    const auto kept = Decode(rider.game.Save());
    ASSERT_TRUE(kept.has_value());
    EXPECT_EQ(kept->fate, 1U);
}

TEST(Ambush, StartsOverWhenThePlayerFalls) {
    Gunslinger rider;
    ASSERT_TRUE(rider.Begin());
    rider.input.Set(Key::W, true);
    ASSERT_TRUE(rider.RunUntil(20.0, [&] { return rider.Value("stage") == 5.0; }));
    rider.input.Set(Key::W, false);
    const double x = rider.Value("x");
    // Standing in the open without shooting is not a plan.
    ASSERT_TRUE(rider.RunUntil(180.0, [&] { return rider.Value("health") <= 0.0; }))
        << rider.game.StatusJson();
    EXPECT_TRUE(rider.Flag("down"));
    ASSERT_TRUE(rider.RunUntil(15.0, [&] { return !rider.Flag("down"); }));
    EXPECT_EQ(rider.Value("health"), 100.0);
    EXPECT_EQ(rider.Value("outlaws"), 7.0);
    EXPECT_TRUE(rider.Flag("mounted"));
    EXPECT_NEAR(rider.Value("x"), x, 3.0);
}

/// Someone on the way into the mountains, with the weather as the story wants it.
class Tracker : public Gunslinger {
public:
    explicit Tracker(RuntimeConfig config = MakeStormy()) : Gunslinger(std::move(config)) {}
    static RuntimeConfig MakeStormy() {
        RuntimeConfig config = MakeConfig();
        config.weather = "auto";
        return config;
    }
    bool Start(Quest::Stage stage, Quest::Fate cole, const Vec2& at, bool mounted,
               std::uint32_t letters = 0, Quest::Fate tully = Quest::Fate::Open) {
        SaveData data{.hour = 11.0,
                      .stage = static_cast<std::uint32_t>(stage),
                      .mail = 15,
                      .fate = static_cast<std::uint32_t>(cole),
                      .letters = letters,
                      .tully = static_cast<std::uint32_t>(tully),
                      .mounted = mounted};
        data.player = {field.Ground(at.x, at.y) + Vec3{0.0F, 0.2F, 0.0F}, YawOf({-1.0F, 0.0F})};
        data.horse = data.player;
        data.horse.position.x += mounted ? 0.0F : 2.5F;
        return game.Restore(Encode(data)).has_value() && Settle();
    }
    bool GoTo(const Vec2& at, double reach, double seconds) {
        input.Set(Key::W, true);
        const bool arrived = RunUntil(seconds, [&] {
            Face(at.x, at.y);
            return DistanceTo(at.x, at.y) < reach;
        });
        input.Set(Key::W, false);
        return arrived;
    }
    void Listen() {
        for (int i = 0; i < 30 && (i == 0 || Raw("prompt") == "\"Continue"); ++i) {
            Tap(Key::E);
        }
    }
};

TEST(Hunt, TheTracksLeadFromTheMarshalToTheMine) {
    Tracker rider;
    const Settlement& town = rider.game.Town();
    ASSERT_TRUE(rider.Start(Quest::Stage::Done, Quest::Fate::Open, {town.marshal.x, -9.4F}, false));
    rider.Run(0.3);
    rider.Listen();
    ASSERT_EQ(rider.Value("stage"), 8.0) << rider.game.StatusJson();

    ASSERT_TRUE(rider.Start(Quest::Stage::RideWest, Quest::Fate::Open,
                            {town.camp.trailhead.x + 45.0F, town.camp.trailhead.z - 25.0F}, true));
    ASSERT_TRUE(rider.GoTo({town.camp.trailhead.x, town.camp.trailhead.z}, 8.0, 30.0));
    ASSERT_EQ(rider.Value("stage"), 9.0);
    EXPECT_GT(rider.Value("tracks"), 0.9);
    EXPECT_TRUE(rider.Raw("markerBearing").empty()); // The tracks have to do.

    double worst = 0.0;
    for (std::size_t leg = 0; leg < HighCamp::kLetters; ++leg) {
        rider.input.Set(Key::Shift, true);
        for (const Vec2& point : TrailLeg(leg)) {
            ASSERT_TRUE(rider.GoTo(point, 7.0, 45.0)) << leg << " " << rider.game.StatusJson();
            worst = std::max(worst, rider.Value("strain"));
        }
        rider.input.Set(Key::Shift, false);
        rider.Run(1.5);
        rider.Tap(Key::E);
        ASSERT_FALSE(rider.Flag("mounted")) << rider.game.StatusJson();
        const Vec3 fire = town.camp.fires.at(leg);
        ASSERT_TRUE(rider.GoTo({fire.x, fire.z}, 1.6, 12.0)) << rider.game.StatusJson();
        ASSERT_EQ(rider.Raw("prompt"), "\"Light the fire");
        rider.Tap(Key::E);
        if (leg == 1) { // It drives the cold out.
            const double cold = rider.Value("strain");
            rider.Run(6.0);
            EXPECT_LT(rider.Value("strain"), std::max(0.05, cold * 0.7));
        }
        const Vec3 letter = town.camp.letters.at(leg);
        ASSERT_TRUE(rider.GoTo({letter.x, letter.z}, 1.5, 12.0)) << rider.game.StatusJson();
        ASSERT_EQ(rider.Raw("prompt"), "\"Pick up");
        rider.Tap(Key::E);
        EXPECT_EQ(rider.Value("letters"), static_cast<double>(leg + 1));
        if (leg == 0) {
            EXPECT_EQ(rider.Raw("weather"), "\"blizzard");
            // Whoever waits too long has to do without them.
            ASSERT_TRUE(rider.RunUntil(150.0, [&] { return rider.Value("tracks") <= 0.0; }));
            rider.Run(0.5);
            EXPECT_FALSE(rider.Raw("markerBearing").empty());
        }
        rider.Tap(Key::H);
        ASSERT_TRUE(rider.RunUntil(20.0, [&] { return rider.Raw("prompt") == "\"Mount"; }));
        rider.Tap(Key::E);
    }
    EXPECT_GT(worst, 0.05);
    ASSERT_EQ(rider.Value("stage"), 10.0);
    for (const Vec2& point : TrailLeg(3)) {
        ASSERT_TRUE(rider.GoTo(point, 7.0, 45.0)) << rider.game.StatusJson();
        if (rider.Value("stage") == 11.0) {
            break;
        }
    }
    EXPECT_EQ(rider.Value("stage"), 11.0);
    EXPECT_FALSE(rider.Flag("noticed")); // Not from here, in this.
    const auto saved = Decode(rider.game.Save());
    ASSERT_TRUE(saved.has_value());
    EXPECT_EQ(saved->stage, 10U);
}

TEST(Hunt, TheStormHidesWhoeverComesOnFoot) {
    const auto noticed = [](const char* weather) {
        RuntimeConfig config = Session::MakeConfig();
        config.weather = weather;
        Tracker rider(config);
        EXPECT_TRUE(
            rider.Start(Quest::Stage::HighCamp, Quest::Fate::Open, {-1772.0F, 14.0F}, false, 3));
        rider.RunUntil(5.0, [&] { return rider.Value("stage") == 11.0; });
        rider.RunUntil(60.0, [&] {
            rider.Face(-1840.0F, 14.0F);
            rider.input.Set(Key::W, true);
            return rider.Flag("noticed");
        });
        return rider.DistanceTo(-1841.0F, 12.0F);
    };
    const double storm = noticed("blizzard");
    const double clear = noticed("clear");
    EXPECT_LT(storm, 24.0);
    EXPECT_GT(clear, 40.0);
}

TEST(Hunt, TheCampCanBeTakenAndRuthBroughtHome) {
    Tracker rider;
    ASSERT_TRUE(
        rider.Start(Quest::Stage::HighCamp, Quest::Fate::Released, {-1772.0F, 14.0F}, true, 3));
    ASSERT_TRUE(rider.RunUntil(10.0, [&] { return rider.Value("stage") == 11.0; }))
        << rider.game.StatusJson();
    EXPECT_EQ(rider.Value("outlaws"), 4.0);
    ASSERT_TRUE(rider.Win([&] {
        return rider.GoTo({-1812.0F, 20.0F}, 4.0, 30.0) && rider.FightUntil(12.0, 240) &&
               rider.FightUntil(13.0, 240);
    })) << rider.game.StatusJson();
    const auto near = [&] {
        const Vec3 tully = rider.game.Fight().Outlaws().LeaderPosition();
        rider.Face(tully.x, tully.z);
        rider.input.Set(Key::W, true);
        return rider.Raw("choice") == "\"Leave him to the storm";
    };
    ASSERT_TRUE(rider.RunUntil(60.0, near)) << rider.game.StatusJson();
    rider.input.ReleaseAll();
    rider.Tap(Key::E);
    EXPECT_EQ(rider.Value("stage"), 14.0);
    EXPECT_EQ(rider.Value("tully"), 1.0);

    // Everyone comes along, also after a break.
    const auto kept = Decode(rider.game.Save());
    ASSERT_TRUE(kept.has_value());
    const Settlement& town = rider.game.Town();
    ASSERT_TRUE(rider.Start(Quest::Stage::Descent, Quest::Fate::Released, {town.marshal.x, -9.4F},
                            false, 3, Quest::Fate::Captured));
    rider.Run(1.0);
    std::vector<HumanDraw> people;
    std::vector<HorseDraw> horses;
    rider.game.Fight().Outlaws().Draw(people, horses, 1.0F, 0.0F);
    EXPECT_EQ(people.size(), 3U);
    rider.Listen();
    EXPECT_EQ(rider.Value("stage"), 15.0) << rider.game.StatusJson();
}

TEST(Hunt, ABlastOnTheSlopeBuriesTheCamp) {
    Tracker rider;
    ASSERT_TRUE(
        rider.Start(Quest::Stage::HighCamp, Quest::Fate::Killed, {-1772.0F, 14.0F}, false, 3));
    ASSERT_TRUE(rider.RunUntil(10.0, [&] { return rider.Value("stage") == 11.0; }));
    EXPECT_EQ(rider.Value("outlaws"), 7.0);
    // One good shot at the kegs, from as far off as the storm allows.
    ASSERT_TRUE(rider.GoTo({-1801.0F, 40.0F}, 2.0, 60.0)) << rider.game.StatusJson();
    const Vec3 store = rider.game.Town().camp.powder + Vec3{0.0F, 1.6F, 0.0F};
    ASSERT_TRUE(rider.RunUntil(20.0, [&] {
        rider.Aim(store);
        return rider.Flag("slid");
    })) << rider.game.StatusJson();
    rider.input.ReleaseAll();
    rider.Run(12.0);
    EXPECT_LE(rider.Value("outlaws"), 2.0) << rider.game.StatusJson();
    EXPECT_GT(rider.Value("health"), 0.0);
}

TEST(Railway, LiesLevelAndCrossesTheGorge) {
    const TerrainField field;
    for (float metres = 10.0F; metres < Railway::Length() - 10.0F; metres += 7.0F) {
        const Railway::Spot spot = Railway::At(metres);
        EXPECT_NEAR(Railway::Along(spot.position.x, spot.position.z), metres, 0.3F);
        EXPECT_LT(std::abs(spot.direction.y), 0.06F) << metres;
        const float ground = field.Height(spot.position.x, spot.position.z);
        if (metres < Railway::BridgeStart() - 2.0F || metres > Railway::BridgeEnd() + 2.0F) {
            EXPECT_NEAR(ground, spot.position.y - 0.35F, 0.3F) << metres;
        }
    }
    const Vec3 middle =
        Railway::At((Railway::BridgeStart() + Railway::BridgeEnd()) * 0.5F).position;
    EXPECT_LT(field.Height(middle.x, middle.z), middle.y - 10.0F);
    EXPECT_GT(field.Height(middle.x, middle.z), 1.0F); // Dry.
}

/// Someone who has to catch a train.
class Stowaway : public Tracker {
public:
    bool Meet(Quest::Fate cole, Quest::Fate tully) {
        const Vec3 tail = Railway::At(10.0F).position;
        return Start(Quest::Stage::RideEast, cole, {tail.x - 106.0F, tail.z + 45.0F}, true, 3,
                     tully);
    }
    const Train& Cars() const { return game.LastTrain(); }
    /// Gallops up beside the last car, and jumps.
    bool Board(double seconds) {
        input.Set(Key::W, true);
        input.Set(Key::Shift, true);
        const bool beside = RunUntil(seconds, [&] {
            const Vec3 at = Cars().On(Train::Tail, {3.4F, 0.0F, 1.0F}).position;
            Face(at.x + (Cars().Velocity().x * 0.4F), at.z + (Cars().Velocity().z * 0.4F));
            input.Set(Key::W, DistanceTo(at.x, at.z) > 1.0);
            return Value("stage") == 17.0 && Raw("prompt") == "\"Jump aboard";
        });
        input.ReleaseAll();
        Tap(Key::E);
        return beside && RunUntil(3.0, [&] { return Value("stage") == 18.0; });
    }
    /// After a fall: whistles, mounts, and gallops after the train for one frame at a time.
    void CatchUp() {
        input.ReleaseAll();
        const std::string prompt = Raw("prompt");
        if (prompt == "\"Jump aboard" || prompt == "\"Mount") {
            Tap(Key::E);
        } else if (!Flag("mounted")) {
            Tap(Key::H);
            Run(0.5);
        } else {
            const Vec3 at = Cars().On(Train::Tail, {3.4F, 0.0F, 0.0F}).position;
            const Vec3 lead = Cars().Velocity() * 0.4F;
            Face(at.x + lead.x, at.z + lead.z);
            input.Set(Key::W, true);
            input.Set(Key::Shift, true);
            Frame();
        }
    }
    /// Goes forward car by car, over whatever is in the way, and shoots at whoever shows himself.
    bool Forward(double seconds, const std::function<bool()>& done) {
        int stuck = 0;
        int overboard = 0;
        for (int i = 0; i < static_cast<int>(seconds * 60.0) && !done(); ++i) {
            const bool chasing = Value("stage") == 17.0 || Value("stage") == 18.0;
            if (!Flag("aboard") && !Flag("down") && chasing && Cars().Speed() > 0.0F) {
                if (++overboard > 45) { // Not just in the air between two cars.
                    CatchUp();
                    continue;
                }
            } else {
                overboard = 0;
            }
            const Vec3 eye = scene.camera.position;
            const auto threat = game.Fight().Outlaws().Nearest(eye);
            input.ReleaseAll();
            // Whoever stays in cover does not hold him up for long.
            if (threat && i % 480 < 300 && glm::distance(*threat, eye) < 26.0F && !Flag("down")) {
                Aim(*threat);
                Frame();
                continue;
            }
            const Vec3 lever = Cars().Lever();
            Face(lever.x, lever.z);
            stuck = Value("speed") < 1.0 ? stuck + 1 : 0;
            input.Set(Key::W, true);
            input.Set(Key::Space, stuck > 12 && stuck % 20 < 2);
            Frame();
        }
        input.ReleaseAll();
        return done();
    }
};

TEST(LastTrain, CarriesWhoeverStandsOnIt) {
    Stowaway rider;
    ASSERT_TRUE(rider.Meet(Quest::Fate::Open, Quest::Fate::Captured));
    ASSERT_TRUE(rider.Board(60.0)) << rider.game.StatusJson();
    EXPECT_FALSE(rider.Flag("mounted"));
    rider.Run(1.0);
    const auto local = [&] {
        const Pose car = rider.Cars().On(Train::Tail, Vec3{0.0F});
        const Vec3 at{rider.Value("x"), rider.Value("y"), rider.Value("z")};
        return glm::conjugate(car.rotation) * (at - car.position);
    };
    const Vec3 before = local();
    const double z = rider.Value("z");
    rider.Run(4.0);
    EXPECT_GT(rider.Value("z"), z + 20.0);
    EXPECT_LT(glm::distance(local(), before), 0.8F);
    EXPECT_LT(rider.Value("speed"), 0.5); // Their own.
    // Jumping straight up comes down on the same car.
    rider.Tap(Key::Space);
    rider.Run(1.5);
    EXPECT_TRUE(rider.Flag("aboard"));
    EXPECT_LT(rider.Value("horseDistance"), 40.0);
    // Stepping off sideways is another matter.
    const Pose beside = rider.Cars().On(Train::Tail, {30.0F, 0.0F, 0.0F});
    rider.Face(beside.position.x, beside.position.z);
    rider.input.Set(Key::W, true);
    EXPECT_TRUE(rider.RunUntil(5.0, [&] { return rider.Flag("down"); }));
    rider.input.ReleaseAll();
    EXPECT_TRUE(rider.RunUntil(12.0, [&] { return !rider.Flag("down"); }));
    EXPECT_GT(rider.Value("health"), 0.0);
}

TEST(LastTrain, CanBeStoppedBeforeTheBridge) {
    Stowaway rider;
    ASSERT_TRUE(rider.Meet(Quest::Fate::Released, Quest::Fate::Released));
    ASSERT_TRUE(rider.Board(60.0)) << rider.game.StatusJson();
    EXPECT_EQ(rider.Raw("weather"), "\"dust");
    const auto saved = Decode(rider.game.Save());
    ASSERT_TRUE(saved.has_value());
    EXPECT_EQ(saved->stage, 16U);
    ASSERT_TRUE(rider.Forward(600.0, [&] { return rider.Raw("prompt") == "\"Pull the brake"; }))
        << rider.game.StatusJson();
    RecordProperty("metres_left", static_cast<int>(rider.Value("bridgeDistance")));
    rider.Tap(Key::E);
    ASSERT_TRUE(rider.RunUntil(15.0, [&] { return rider.Value("trainSpeed") <= 0.0; }));
    ASSERT_TRUE(rider.RunUntil(10.0, [&] { return !rider.Flag("bridge"); }));
    ASSERT_TRUE(rider.Forward(60.0, [&] { return rider.Value("stage") == 19.0; }))
        << rider.game.StatusJson();
    ASSERT_TRUE(rider.RunUntil(20.0, [&] {
        const Vec3 vane = rider.game.Fight().Outlaws().LeaderPosition();
        rider.Face(vane.x, vane.z);
        rider.input.Set(Key::W, rider.DistanceTo(vane.x, vane.z) > 1.2);
        return rider.Raw("choice") == "\"Send him away";
    })) << rider.game.StatusJson();
    rider.input.ReleaseAll();
    rider.Tap(Key::E);
    EXPECT_EQ(rider.Value("stage"), 20.0);
    EXPECT_EQ(rider.Value("vane"), 1.0);
    rider.Run(2.0);
    const auto kept = Decode(rider.game.Save());
    ASSERT_TRUE(kept.has_value());
    EXPECT_EQ(kept->vane, 1U);
}

TEST(LastTrain, GoesOverTheEdgeWhenNobodyStopsIt) {
    Stowaway rider;
    ASSERT_TRUE(rider.Meet(Quest::Fate::Open, Quest::Fate::Killed));
    ASSERT_TRUE(rider.RunUntil(60.0, [&] {
        const Vec3 at = rider.Cars().On(Train::Tail, {9.0F, 0.0F, 0.0F}).position;
        rider.Face(at.x, at.z);
        rider.input.Set(Key::W, true);
        return rider.Value("stage") == 17.0;
    }));
    // Follows out of range, which is still inside the loaded ground.
    ASSERT_TRUE(rider.RunUntil(240.0, [&] {
        const Vec3 at = rider.Cars().On(Train::Tail, {34.0F, 0.0F, 30.0F}).position;
        rider.Face(at.x, at.z);
        rider.input.Set(Key::W, rider.DistanceTo(at.x, at.z) > 3.0);
        rider.input.Set(Key::Shift, rider.DistanceTo(at.x, at.z) > 6.0);
        return !rider.Flag("bridge");
    })) << rider.game.StatusJson();
    rider.input.ReleaseAll();
    EXPECT_TRUE(rider.RunUntil(8.0, [&] { // In the gorge.
        return rider.Cars().On(Train::Engine, Vec3{0.0F}).position.y < 9.0F;
    }));
    EXPECT_EQ(rider.Cars().GetState(), Train::State::Wrecked);
    // And everything is as it was before, for another try.
    ASSERT_TRUE(rider.RunUntil(20.0, [&] { return rider.Flag("bridge"); }));
    EXPECT_NE(rider.Cars().GetState(), Train::State::Wrecked);
    EXPECT_LT(rider.Cars().Front(), Train::kHaltAt + 5.0F);
    EXPECT_LT(rider.Value("z"), 0.0);
}

TEST(Saving, KeepsTheThirdStory) {
    const Settlement town = BuildSettlement(TerrainField{});
    Quest quest(town);
    ASSERT_TRUE(quest.Restore(15, 15, 1, 3, 2)); // Finished before there was a third one.
    quest.FinishTalk();
    EXPECT_EQ(quest.GetStage(), Quest::Stage::RideEast);
    quest.CatchTrain();
    quest.BoardTrain();
    EXPECT_TRUE(quest.InFight());
    EXPECT_EQ(quest.SavedStage(), Quest::Stage::RideEast);
    quest.BeginReckoning();
    quest.Decide(Quest::Fate::Released);
    EXPECT_EQ(quest.GetStage(), Quest::Stage::Payroll);
    EXPECT_FALSE(quest.Restore(18, 15, 0, 3, 1)); // In the middle of a fight.
    EXPECT_FALSE(quest.Restore(20, 15, 0, 3, 1)); // Nobody has decided about Vane.
    EXPECT_FALSE(quest.Restore(16, 15, 0, 3, 1, 1));
    EXPECT_FALSE(quest.Restore(22, 15, 0, 3, 1, 1));
    for (std::uint32_t cole = 0; cole <= 3; ++cole) {
        for (std::uint32_t other = 1; other <= 3; ++other) {
            ASSERT_TRUE(quest.Restore(15, 15, cole, 3, other));
            EXPECT_GE(quest.MarshalLines().size(), 8U);
            ASSERT_TRUE(quest.Restore(20, 15, cole, 3, 1, other));
            EXPECT_GE(quest.MarshalLines().size(), 6U);
        }
    }
}

TEST(Saving, KeepsTheSecondStory) {
    const Settlement town = BuildSettlement(TerrainField{});
    Quest quest(town);
    EXPECT_TRUE(quest.Restore(4, 15, 2)); // Finished before there was a second one.
    quest.FinishTalk();
    EXPECT_EQ(quest.GetStage(), Quest::Stage::RideWest);
    quest.Step(town.camp.trailhead);
    quest.TakeLetter(1); // Missed the first one.
    EXPECT_EQ(quest.Letters(), 2U);
    quest.TakeLetter(0);
    EXPECT_EQ(quest.Letters(), 2U);
    quest.ReachCamp();
    quest.StormCamp();
    EXPECT_EQ(quest.SavedStage(), Quest::Stage::HighCamp);
    EXPECT_TRUE(quest.Restore(9, 15, 0, 2, 0));
    EXPECT_FALSE(quest.Restore(9, 15, 0, 3, 0));
    EXPECT_FALSE(quest.Restore(8, 15, 0, 1, 0));
    EXPECT_FALSE(quest.Restore(11, 15, 0, 3, 0)); // In the middle of a fight.
    EXPECT_FALSE(quest.Restore(14, 15, 0, 3, 0)); // Nobody has decided about Tully.
    EXPECT_FALSE(quest.Restore(10, 15, 0, 3, 1));
    EXPECT_TRUE(quest.Restore(15, 15, 3, 3, 2));
    for (std::uint32_t cole = 0; cole <= 3; ++cole) {
        for (std::uint32_t tully = 1; tully <= 3; ++tully) {
            ASSERT_TRUE(quest.Restore(14, 15, cole, 3, tully));
            EXPECT_GE(quest.MarshalLines().size(), 5U);
        }
    }
}

TEST(Saving, RejectsDamagedText) {
    const SaveData data{.day = 6,
                        .hour = 13.25,
                        .weather = 2,
                        .stage = 2,
                        .mail = 5,
                        .mounted = true,
                        .player = {{1.5F, 2.0F, -3.0F}, 0.5F},
                        .horse = {{4.0F, 5.0F, 6.0F}, -1.0F}};
    const std::string good = Encode(data);
    const auto back = Decode(good);
    ASSERT_TRUE(back.has_value());
    EXPECT_DOUBLE_EQ(back->hour, 13.25);
    EXPECT_EQ(back->mail, 5U);
    EXPECT_TRUE(back->mounted);
    EXPECT_FLOAT_EQ(back->horse.position.z, 6.0F);

    const auto damaged = [&](std::string_view from, std::string_view to) {
        std::string text = good;
        text.replace(text.find(from), from.size(), to);
        return text;
    };
    EXPECT_FALSE(Decode("").has_value());
    EXPECT_FALSE(Decode("frontier-save 5").has_value());
    // Saves from before the ambush still work.
    std::string first = damaged("frontier-save 5", "frontier-save 1");
    first.erase(first.find("fate="));
    EXPECT_TRUE(Decode(first).has_value());
    // And those from before the weather had days.
    std::string third = damaged("frontier-save 5", "frontier-save 3");
    third.erase(third.find("letters="));
    EXPECT_TRUE(Decode(third).has_value());
    std::string second = damaged("frontier-save 5", "frontier-save 2");
    second.erase(second.find("day="));
    EXPECT_TRUE(Decode(second).has_value());
    EXPECT_FALSE(Decode(damaged("frontier-save 5", "frontier-save 1")).has_value());
    EXPECT_FALSE(Decode(damaged("frontier-save 5", "frontier-save 2")).has_value());
    EXPECT_FALSE(Decode(damaged("weather=2", "weather=8")).has_value());
    EXPECT_FALSE(Decode(damaged("day=6", "day=-1")).has_value());
    EXPECT_EQ(back->day, 6U);
    EXPECT_FALSE(Decode(damaged("letters=0", "letters=4")).has_value());
    EXPECT_FALSE(Decode(damaged("fate=0", "fate=4")).has_value());
    EXPECT_FALSE(Decode(good.substr(0, good.size() / 2)).has_value());
    EXPECT_FALSE(Decode(good + "\nextra=1").has_value());
    EXPECT_FALSE(Decode(damaged("mail=5", "mail=55")).has_value());
    EXPECT_FALSE(Decode(damaged("mail=5", "mail=1.5")).has_value());
    EXPECT_FALSE(Decode(damaged("hour=13.250", "hour=nan")).has_value());
    EXPECT_FALSE(Decode(damaged("player.x=1.500", "player.x=1e30")).has_value());
    EXPECT_FALSE(Decode(std::string(5000, 'x')).has_value());

    const Settlement town = BuildSettlement(TerrainField{});
    Quest quest(town);
    EXPECT_FALSE(quest.Restore(0, 3, 0)); // Mail before hearing about it.
    EXPECT_FALSE(quest.Restore(4, 1, 0));
    EXPECT_TRUE(quest.Restore(2, 3, 0));
    EXPECT_TRUE(quest.Collected(1));
}

TEST(WeatherDirector, ChangesSmoothlyOrStaysFixed) {
    WeatherDirector fixed("storm");
    WeatherDirector changing("auto");
    const Clock clock;
    std::array<bool, kWeatherPresets> seen{};
    for (int i = 0; i < 60 * 60 * 90; ++i) {
        const float before = changing.Current().rain;
        changing.Step(1.0F / 60.0F, clock);
        ASSERT_LT(std::abs(changing.Current().rain - before), 0.01F);
        seen[changing.Preset()] = true;
    }
    // A mild place at noon: the five ordinary kinds, and no blizzard.
    EXPECT_GE(std::ranges::count(seen, true), 5);
    EXPECT_FALSE(seen.back());
    for (int i = 0; i < 60 * 60; ++i) {
        fixed.Step(1.0F / 60.0F);
    }
    EXPECT_EQ(fixed.Name(), "storm");
    EXPECT_GT(fixed.Thunderclaps(), 1U);
    EXPECT_GT(fixed.Wetness(), 0.9F);
}

TEST(Climate, PlaceAndTimeDecideTheTemperature) {
    const Clock noon{.day = 0, .hour = 14.0};
    const Clock night{.day = 0, .hour = 3.0};
    const Place town;
    const Place peak{.height = 330.0F};
    const Place desert{.height = 20.0F, .aridity = 1.0F};
    EXPECT_NEAR(Temperature(noon, {}, town), 23.0F, 3.0F);
    EXPECT_LT(Temperature(noon, {}, peak), 0.0F);
    EXPECT_GT(Temperature(noon, {}, desert), Temperature(noon, {}, town) + 3.0F);
    EXPECT_LT(Temperature(night, {}, desert), Temperature(night, {}, town));
    const Weather heat = WeatherPresets()[5].weather;
    const Weather blizzard = WeatherPresets()[7].weather;
    EXPECT_GT(Temperature(noon, heat, desert), 38.0F);
    EXPECT_LT(Temperature(noon, blizzard, town), 0.0F);
    // No jump from one day to the next.
    EXPECT_NEAR(Temperature({0, 23.999}, {}, town), Temperature({1, 0.0}, {}, town), 0.05F);

    float hottest = -100.0F;
    float coldest = 100.0F;
    for (std::uint32_t day = 0; day < 40; ++day) {
        const float temperature = Temperature({day, 14.0}, {}, town);
        hottest = std::max(hottest, temperature);
        coldest = std::min(coldest, temperature);
    }
    EXPECT_GT(hottest - coldest, 8.0F);
}

TEST(Climate, WeatherSuitsThePlace) {
    const auto share = [](const Clock& clock, const Place& place, std::size_t kind) {
        const auto chances = WeatherChances(clock, place);
        float sum = 0.0F;
        for (const float chance : chances) {
            EXPECT_GE(chance, 0.0F);
            sum += chance;
        }
        return chances[kind] / sum;
    };
    const Clock noon{.day = 0, .hour = 13.0};
    const Place desert{.height = 20.0F, .aridity = 1.0F};
    const Place peak{.height = 330.0F};
    EXPECT_GT(share(noon, desert, 6), 4.0F * share(noon, {}, 6)); // Dust.
    EXPECT_GT(share(noon, desert, 5), share(noon, {}, 5));        // Heat.
    EXPECT_GT(share(noon, peak, 7), 0.25F);                       // Blizzards.
    EXPECT_FLOAT_EQ(share(noon, {}, 7), 0.0F);
    EXPECT_FLOAT_EQ(share({0, 2.0}, desert, 5), 0.0F);
}

TEST(Climate, SnowSettlesFromTheMountainsDownAndMelts) {
    WeatherDirector blizzard("blizzard");
    WeatherDirector clear("clear");
    const Clock noon{.day = 0, .hour = 12.0};
    clear.Step(1.0F / 60.0F, noon);
    const float usual = clear.SnowLine();
    EXPECT_GT(usual, 150.0F); // Only the mountains are white.
    EXPECT_LT(usual, 330.0F);
    blizzard.Step(1.0F / 60.0F, noon);
    EXPECT_FLOAT_EQ(SnowCover(blizzard.SnowLine(), TerrainField::kTownHeight + 25.0F), 1.0F);
    EXPECT_LT(blizzard.Wetness(), 0.1F); // Snow does not soak the ground as rain does.

    // Once the player picks other weather, the snow draws back up.
    const auto run = [&](float seconds) {
        for (int i = 0; i < static_cast<int>(seconds * 60.0F); ++i) {
            blizzard.Step(1.0F / 60.0F, noon);
        }
    };
    blizzard.Advance();
    EXPECT_EQ(blizzard.Name(), "clear");
    run(60.0F);
    const float melting = blizzard.SnowLine();
    run(60.0F);
    EXPECT_GT(blizzard.SnowLine(), melting + 10.0F);
}

TEST(Climate, HeatAndColdWearPeopleDown) {
    const auto after = [](float temperature, float wind, float fire, bool wading) {
        Exposure exposure;
        for (int i = 0; i < 60 * 150; ++i) {
            exposure.Step(temperature, wind, fire, wading, 1.0F / 60.0F);
        }
        return exposure.Strain();
    };
    EXPECT_FLOAT_EQ(after(20.0F, 0.3F, 0.0F, false), 0.0F);
    EXPECT_GT(after(44.0F, 0.1F, 0.0F, false), 0.9F);
    EXPECT_FLOAT_EQ(after(44.0F, 0.1F, 0.0F, true), 0.0F); // The river cools.
    EXPECT_GT(after(-12.0F, 1.3F, 0.0F, false), 0.9F);
    EXPECT_FLOAT_EQ(after(-12.0F, 1.3F, 1.0F, false), 0.0F); // A fire warms.
}

TEST(Game, GalesRollLooseThingsAndDriveThePlayer) {
    RuntimeConfig config = Session::MakeConfig();
    const auto travelled = [&](const std::string& weather) {
        config.weather = weather;
        Session session(config);
        EXPECT_TRUE(session.Settle());
        const auto crates = [&] {
            std::vector<Vec3> places;
            for (const Thing& thing : session.game.Fight().Loose().Things()) {
                places.push_back(thing.current.position);
            }
            return places;
        };
        const std::vector<Vec3> before = crates();
        session.Run(25.0);
        const std::vector<Vec3> after = crates();
        float most = 0.0F;
        for (std::size_t i = 0; i < std::min(before.size(), after.size()); ++i) {
            most = std::max(most, glm::distance(before[i], after[i]));
        }
        return most;
    };
    EXPECT_LT(travelled("clear"), 0.5F);
    EXPECT_GT(travelled("dust"), 3.0F);
}

TEST(Game, ThePlayerCanChangeTheWeather) {
    Session session;
    ASSERT_TRUE(session.Settle());
    EXPECT_EQ(session.Raw("weather"), "\"clear");
    session.Tap(Key::T);
    EXPECT_EQ(session.Raw("weather"), "\"cloudy");
    EXPECT_EQ(session.Value("weatherChanges"), 1.0);
}

TEST(Game, LightningStrikesInAStorm) {
    RuntimeConfig config = Session::MakeConfig();
    config.weather = "storm";
    Session session(config);
    ASSERT_TRUE(session.Settle());
    session.game.PlacePlayer(-300.0F, 200.0F);
    ASSERT_TRUE(session.Settle());
    EXPECT_TRUE(session.RunUntil(150.0, [&] { return session.game.Fight().Loose().Blasts() > 0; }));
}

TEST(Creatures, DeerFleeAndTownsfolkGoHomeAtNight) {
    const auto field = std::make_shared<const TerrainField>();
    const Settlement town = BuildSettlement(*field);
    const auto physics = PhysicsWorld::Create();
    ASSERT_TRUE(physics.has_value());
    Creatures creatures(field, town);
    const auto run = [&](const Presence& player, double hour, int seconds) {
        for (int i = 0; i < seconds * 60; ++i) {
            creatures.Step(player, hour, **physics, 1.0F / 60.0F);
        }
    };
    run({field->Ground(-500.0F, -100.0F), 0.0F}, 12.0, 1);
    EXPECT_GT(creatures.Count().animals, 5U);
    EXPECT_LT(creatures.Count().animals, 120U);
    EXPECT_EQ(creatures.Count().people, 14U);
    const std::size_t calm = creatures.Count().fleeing;

    // Walk across the area at a gallop; something must take fright.
    std::size_t fled = 0;
    for (int i = 0; i < 40; ++i) {
        run({field->Ground(-800.0F + (static_cast<float>(i) * 15.0F), -100.0F), 2.0F}, 12.0, 1);
        fled = std::max(fled, creatures.Count().fleeing);
    }
    EXPECT_GT(fled, calm);

    run({{0.0F, 9.0F, 60.0F}, 0.0F}, 23.9, 170);
    EXPECT_LE(creatures.Count().people, 3U); // The marshal never leaves.
    run({{0.0F, 9.0F, 60.0F}, 0.0F}, 9.0, 1);
    EXPECT_EQ(creatures.Count().people, 14U);
}

} // namespace
} // namespace frontier
