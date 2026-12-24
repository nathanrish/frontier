// The second story: following the gang into the mountains, and the fight at the old mine.

#include "frontier/gameplay/game.h"

#include <algorithm>
#include <cmath>

namespace frontier {

namespace {

constexpr std::string_view kCole = "Silas Cole";
constexpr std::string_view kTully = "Boone Tully";
constexpr std::string_view kRuth = "Ruth Cole";
constexpr std::string_view kYou = "You";

constexpr std::array kTrailhead{
    Line{kYou, "Here. Half a dozen horses left the road, and one of them was led."},
    Line{kYou, "And there comes the snow. These will not last long."}};
constexpr std::array kFilled{
    Line{kYou, "The snow has filled them in. Up the valley, then. There is no other way."}};
constexpr std::array kLetterOne{
    Line{kYou, "A letter, under a stone. She is leaving them for somebody to find."},
    Line{kRuth, "\"Silas. The big almond tree came down in the wind. I thought you would want to "
                "hear it from me.\""}};
constexpr std::array kLetterTwo{
    Line{kRuth, "\"Silas. They tell me you ride with a man called Tully. You always did follow "
                "whoever shouted loudest.\""},
    Line{kYou, "Still warm, this fire. Not far now."}};
constexpr std::array kLetterThree{
    Line{kRuth, "\"To whoever has the others: they talk about an old mine. The miners left because "
                "of the slope above it. It comes down when somebody blasts.\""},
    Line{kRuth, "\"The powder is still up there, on the slope, under a lantern. I will stay close "
                "to the hut.\""},
    Line{kYou, "I like her already."}};

constexpr std::array kColeJoins{
    Line{kCole, "Don't shoot. I have sat here an hour, trying to be as brave as she is."},
    Line{kYou, "You were told to go east."},
    Line{kCole, "I went. Then I heard who met her stage. I let their spare horses loose. After "
                "that I ran out of ideas."},
    Line{kYou, "Stay behind me. And this time, shoot at them."}};

constexpr std::array kSeen{Line{kTully, "There! In the snow! Shoot, damn you!"}};
constexpr std::array kSeenAvenger{
    Line{kTully, "That's the one who shot Silas on his knees! Put them down!"}};
constexpr std::array kSlide{Line{kTully, "The slope! Get off the - "}};
constexpr std::array kFlees{Line{kTully, "Keep her! Keep all of it!"},
                            Line{kYou, "He won't get far in this."}};
constexpr std::array kBeaten{
    Line{kTully, "My hands. I can't feel my hands."},
    Line{kTully, "You can't leave a man up here. Not in this. You know what it does."},
    Line{kYou, "I know what it does."}};

constexpr std::array kBrought{Line{kYou, "Get up. There is a stove in the cell, and it is a long "
                                         "way to it."},
                              Line{kTully, "I would have left you."}, Line{kYou, "I know."}};
constexpr std::array kLeft{Line{kYou, "You brought her up here in this. Find your own way down."},
                           Line{kTully, "Wait. Wait! Rider!"}};
constexpr std::array kKilled{Line{kYou, "..."}};

constexpr std::array kRuthCaptured{
    Line{kRuth, "Is Silas alive?"},
    Line{kYou, "In a cell, and warm. It was his map that got me here."},
    Line{kRuth, "He never could draw. Let's go down, before this gets worse."}};
constexpr std::array kRuthReleased{Line{kRuth, "Silas?"}, Line{kCole, "I got your letters."},
                                   Line{kRuth, "All of them?"},
                                   Line{kCole, "All of them. I am sorry about the tree."}};
constexpr std::array kRuthKilled{
    Line{kRuth, "You are the one who shot my brother."}, Line{kYou, "Yes."},
    Line{kRuth, "The marshal said he had given up."}, Line{kYou, "He had."},
    Line{kRuth, "Then you ride in front, where I can see you. And you tell me about it. All the "
                "way down."}};
constexpr std::array kRuthOpen{Line{kRuth, "Did Silas send you?"},
                               Line{kYou, "No, ma'am. Nobody knows where he is."},
                               Line{kRuth, "Then I will keep writing. Which way is down?"}};

constexpr float kFillSeconds = 105.0F; ///< Of heavy snow, until the tracks are gone.
constexpr float kPrintReach = 46.0F;
constexpr float kCampRange = 80.0F;
constexpr float kKindleReach = 2.3F;

} // namespace

std::span<const Line> LetterLines(std::size_t letter) {
    switch (letter) {
    case 0: return kLetterOne;
    case 1: return kLetterTwo;
    default: return kLetterThree;
    }
}

CampCrew Game::Crew() const {
    const Quest::Fate cole = quest_.ColesFate();
    return {.avengers = cole == Quest::Fate::Killed,
            .horses = cole != Quest::Fate::Released,
            .cole = cole == Quest::Fate::Released};
}

float Game::Tracks() const {
    return 1.0F - Smoothstep(0.35F, 1.0F, filled_ / kFillSeconds);
}

float Game::SeenFrom() const {
    // Snow, fog and darkness hide a person on foot better than one on a horse.
    const float murk = std::min(weather_.Current().fog / 1.5F, 1.0F);
    const float dark = 1.0F - Daylight(hour_);
    return (mounted_ ? 62.0F : 46.0F) * (1.0F - (0.58F * murk)) * (1.0F - (0.25F * dark));
}

std::optional<std::size_t> Game::ColdFireNear(const Vec3& at) const {
    for (std::size_t i = 0; i < lit_.size(); ++i) {
        if (!lit_.at(i) && glm::distance(at, town_.camp.fires.at(i)) < kKindleReach) {
            return i;
        }
    }
    return std::nullopt;
}

std::vector<Vec3> Game::Hearths() const {
    std::vector<Vec3> fires{town_.townFire, town_.wagonFire};
    for (std::size_t i = 0; i < lit_.size(); ++i) {
        if (lit_.at(i)) {
            fires.push_back(town_.camp.fires.at(i));
        }
    }
    const Quest::Stage stage = quest_.GetStage();
    if (stage >= Quest::Stage::RideWest && stage <= Quest::Stage::Descent && !slid_) {
        fires.push_back(town_.camp.fire);
    }
    return fires;
}

void Game::StepTrail(float step) {
    const std::uint32_t leg = quest_.Letters();
    if (leg_ != leg) {
        if (!leg_ && leg == 0) {
            Tell(kTrailhead);
        }
        leg_ = leg;
        filled_ = 0.0F;
        weather_.Summon("blizzard");
    }
    const float before = Tracks();
    if (SnowShare(TemperatureHere()) > 0.5F) { // Under a clear sky they stay.
        filled_ += weather_.Current().rain * step;
    }
    if (before > 0.0F && Tracks() <= 0.0F && quest_.ColesFate() != Quest::Fate::Captured) {
        Tell(kFilled);
    }
}

void Game::StepHunt(float step) {
    using Stage = Quest::Stage;
    const Vec3 at = PlayerPosition();
    const float distance = glm::distance(at, town_.camp.center);
    if (quest_.GetStage() == Stage::Trail) {
        StepTrail(step);
        if (distance < kCampRange * 1.6F) {
            quest_.ReachCamp();
        }
    }
    const Stage stage = quest_.GetStage();
    if (stage < Stage::Trail || stage == Stage::Home) {
        return;
    }
    if (stage == Stage::Descent) {
        if (!prepared_) {
            PrepareFight();
        }
        return;
    }
    if (!CampPrepared() && (stage == Stage::HighCamp || quest_.Letters() == 2)) {
        PrepareFight();
    }
    if (const auto cole = fight_.Outlaws().Waiting(Friend::Cole);
        cole && (glm::distance(*cole, at) < 13.0F || quest_.InFight())) {
        fight_.Join(collision_->Physics(), Friend::Cole);
        if (!quest_.InFight()) {
            Tell(kColeJoins);
        }
    }
    if (stage == Stage::HighCamp) {
        if (!leg_) { // A loaded game.
            leg_ = quest_.Letters();
            weather_.Summon("blizzard");
        }
        const bool provoked = noise_ > 0.0F && distance < kCampRange * 2.0F;
        if (distance < kCampRange || provoked) {
            checkpoint_ = Checkpoint{player_->Current(), horse_->Current(), mounted_};
            quest_.StormCamp();
        }
    } else {
        StepAssault();
    }
}

void Game::StepAssault() {
    using Stage = Quest::Stage;
    const Stage stage = quest_.GetStage();
    const Gunfight::Phase phase = fight_.GetPhase();
    const Vec3 at = PlayerPosition();
    if (fight_.Slope().Moving() && !slid_) {
        slid_ = true;
        Tell(kSlide);
        fight_.Attack();
    }
    if (stage == Stage::Assault && glm::distance(at, fight_.Site().center) > kCampRange * 2.8F) {
        quest_.Retreat();
        PrepareFight();
        Say(kYou, "Too many of them, like that. I need another way in.", 3.5F);
        return;
    }
    if (stage == Stage::Assault && phase == Gunfight::Phase::Waiting) {
        const auto nearest = fight_.Outlaws().Nearest(at);
        const bool seen = nearest && glm::distance(*nearest, at) < SeenFrom();
        if (seen || noise_ > 0.0F) {
            fight_.Attack();
            Tell(quest_.ColesFate() == Quest::Fate::Killed ? kSeenAvenger : kSeen);
        }
    } else if (stage == Stage::Assault && phase == Gunfight::Phase::Chasing) {
        quest_.BeginChase();
        Tell(kFlees);
    }
    if ((stage == Stage::Assault || stage == Stage::Pursuit) && phase == Gunfight::Phase::Beaten) {
        quest_.BeginReckoning();
        Tell(kBeaten);
    }
    if (stage == Stage::Verdict && phase == Gunfight::Phase::Dead) {
        Judge(Quest::Fate::Killed);
    }
}

void Game::TellVerdict(Quest::Fate fate) {
    using Fate = Quest::Fate;
    PhysicsWorld& physics = collision_->Physics();
    if (fate == Fate::Captured) {
        fight_.Release(physics, true);
    }
    fight_.Join(physics, Friend::Ruth);
    std::vector<Line> lines;
    const auto add = [&lines](std::span<const Line> more) {
        lines.insert(lines.end(), more.begin(), more.end());
    };
    add(fate == Fate::Captured   ? std::span<const Line>(kBrought)
        : fate == Fate::Released ? std::span<const Line>(kLeft)
                                 : std::span<const Line>(kKilled));
    switch (quest_.ColesFate()) {
    case Fate::Captured: add(kRuthCaptured); break;
    case Fate::Released: add(kRuthReleased); break;
    case Fate::Killed: add(kRuthKilled); break;
    case Fate::Open: add(kRuthOpen); break;
    }
    Tell(lines);
}

void Game::DrawHunt(float time, RenderScene& scene) {
    const Quest::Stage stage = quest_.GetStage();
    if (stage < Quest::Stage::RideWest) {
        return;
    }
    if (stage == Quest::Stage::Trail) {
        const float left = Tracks();
        const auto print = [&](const HoofPrint& at) {
            const Vec3 up = field_->Normal(at.position.x, at.position.y, 0.4F);
            const Quat lie(Vec3{0.0F, 1.0F, 0.0F}, up);
            draws_.Add(ModelPart::HoofPrint,
                       {field_->Ground(at.position.x, at.position.y), lie * YawRotation(at.yaw)},
                       glm::mix(Vec3{0.62F, 0.66F, 0.74F}, Vec3{0.10F, 0.11F, 0.14F}, left),
                       Vec3{0.75F + (0.35F * left), 1.0F, 0.9F + (0.45F * left)});
        };
        if (left > 0.0F) {
            VisitPrints(quest_.Letters(), {camera_.position.x, camera_.position.z}, kPrintReach,
                        print);
        }
        for (std::size_t i = quest_.Letters(); i < town_.camp.letters.size(); ++i) {
            const Vec3 at = town_.camp.letters.at(i);
            draws_.Add(ModelPart::Letter, {at, YawRotation(static_cast<float>(i) * 1.7F)},
                       Vec3{0.5F}, Vec3{1.4F});
            scene.lights.push_back(
                {.position = at + Vec3{0.0F, 0.7F, 0.0F},
                 .reach = 3.0F,
                 .color = Vec3{1.0F, 0.85F, 0.5F} * (1.1F + (0.7F * std::sin(time * 3.0F)))});
        }
    }
    if (stage <= Quest::Stage::Assault && !slid_ &&
        fight_.Loose().Stands(FightSite::kPowderStore)) {
        const Vec3 at = town_.camp.lantern;
        draws_.Add(ModelPart::Lantern, {at}, Vec3{0.5F}, Vec3{1.6F}, true);
        scene.lights.push_back(
            {.position = at, .reach = 13.0F, .color = Vec3{0.95F, 0.55F, 0.24F} * 1.3F});
    }
}

} // namespace frontier
