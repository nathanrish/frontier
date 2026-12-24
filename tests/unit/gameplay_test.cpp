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
    bool Begin() {
        SaveData data{.hour = 10.0, .stage = 3, .mail = 15, .mounted = true};
        data.player = data.horse = {field.Ground(345.0F, 30.0F) + Vec3{0.0F, 0.2F, 0.0F},
                                    YawOf({-1.0F, 0.0F})};
        return game.Restore(Encode(data)).has_value() && Settle();
    }
    /// Aims at the nearest outlaw who can still fight, and shoots when on target.
    void Fight() {
        std::vector<HumanDraw> people;
        std::vector<HorseDraw> horses;
        game.Fight().Outlaws().Draw(people, horses, 1.0F, 0.0F);
        const Vec3 eye = scene.camera.position;
        std::optional<Vec3> best;
        for (const HumanDraw& person : people) {
            if (person.limbs || !person.motion.armed || person.motion.crouch > 0.6F) {
                continue;
            }
            const Vec3 chest = PoseHuman(person.root, person.look, person.motion)[2].position;
            if (!best || glm::distance(chest, eye) < glm::distance(*best, eye)) {
                best = chest;
            }
        }
        input.secondaryDown = best.has_value();
        if (best) {
            const Vec3 to = glm::normalize(*best - eye);
            const float turn = std::remainder(YawOf({to.x, to.z}) - scene.camera.yaw,
                                              2.0F * std::numbers::pi_v<float>);
            const float lift = std::asin(to.y) - scene.camera.pitch;
            input.pointerDeltaX = -turn / kLookRadiansPerPixel;
            input.pointerDeltaY = -lift / kLookRadiansPerPixel;
            input.pointerDeltaX /= Flag("aiming") ? 0.6F : 1.0F;
            input.pointerDeltaY /= Flag("aiming") ? 0.6F : 1.0F;
            input.clicked = std::abs(turn) + std::abs(lift) < 0.012F;
        }
        Frame();
    }
    bool FightUntil(double stage, int seconds) {
        for (int i = 0; i < seconds * 60 && Value("stage") != stage; ++i) {
            // Only a chase needs riding.
            input.Set(Key::W, Value("stage") == 6.0);
            input.Set(Key::Shift, Value("stage") == 6.0);
            Fight();
        }
        input.ReleaseAll();
        return Value("stage") == stage;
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

    ASSERT_TRUE(rider.FightUntil(6.0, 240)) << rider.game.StatusJson();
    ASSERT_TRUE(rider.FightUntil(7.0, 240)) << rider.game.StatusJson();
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

TEST(Saving, RejectsDamagedText) {
    const SaveData data{.hour = 13.25,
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
    EXPECT_FALSE(Decode("frontier-save 2").has_value());
    // Saves from before the ambush still work.
    std::string old = damaged("frontier-save 2", "frontier-save 1");
    old.erase(old.find("fate="));
    EXPECT_TRUE(Decode(old).has_value());
    EXPECT_FALSE(Decode(damaged("frontier-save 2", "frontier-save 1")).has_value());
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
    std::array<bool, 5> seen{};
    for (int i = 0; i < 60 * 60 * 90; ++i) {
        const float before = changing.Current().rain;
        changing.Step(1.0F / 60.0F);
        ASSERT_LT(std::abs(changing.Current().rain - before), 0.01F);
        seen[changing.Preset()] = true;
    }
    EXPECT_EQ(std::ranges::count(seen, true), 5);
    for (int i = 0; i < 60 * 60; ++i) {
        fixed.Step(1.0F / 60.0F);
    }
    EXPECT_EQ(fixed.Name(), "storm");
    EXPECT_GT(fixed.Thunderclaps(), 1U);
    EXPECT_GT(fixed.Wetness(), 0.9F);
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
