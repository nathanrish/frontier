#pragma once

#include "frontier/gameplay/settlement.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace frontier {

/// One spoken line.
struct Line {
    std::string_view speaker;
    std::string_view text;
};

/// The story. First: find the lost mail wagon, get the mail past the people who robbed it, and
/// decide what becomes of their leader, Silas Cole. Then: follow what is left of the gang into the
/// mountains, and bring home his sister. Last: stop the train of the man who paid for it all. Pure
/// rules with no world access, so it can be tested on its own.
class Quest {
public:
    /// Saved as numbers, so new stages go at the end. Fights are never saved: a loaded game starts
    /// again just before them.
    enum class Stage : std::uint8_t {
        MeetMarshal,
        RideOut,
        CollectMail,
        ReturnToMarshal,
        Done,
        Ambush,
        Chase,
        Reckoning,
        RideWest, ///< To where the tracks leave the road.
        Trail,
        HighCamp, ///< At the mine, before anything has happened.
        Assault,
        Pursuit,
        Verdict,
        Descent, ///< With Ruth Cole, down to the town.
        Home,
        RideEast, ///< To the halt, where the last train is about to leave.
        Boarding, ///< It is moving, and the player is not on it yet.
        Roofs,
        Brink, ///< It stands at the edge of the gorge.
        Payroll,
        Finished
    };
    /// What became of Silas Cole, and later of Boone Tully and Hollis Vane. For Tully, `Released`
    /// means left behind in the storm.
    enum class Fate : std::uint8_t { Open, Captured, Released, Killed };
    static constexpr std::uint8_t kAllMail = (1U << Settlement::kMailItems) - 1U;

    explicit Quest(const Settlement& settlement);

    /// Notices arrival at the wagon.
    void Step(const Vec3& player);
    /// The next conversation with the marshal. Its effect applies when FinishTalk is called.
    [[nodiscard]] std::vector<Line> MarshalLines() const;
    void FinishTalk();
    /// The uncollected mail item within reach, if any.
    [[nodiscard]] std::optional<std::size_t> MailNear(const Vec3& player, float reach) const;
    void Collect(std::size_t item);
    /// The letter within reach on the trail, if any. Those passed by no longer count.
    [[nodiscard]] std::optional<std::size_t> LetterNear(const Vec3& player, float reach) const;
    void TakeLetter(std::size_t letter);
    /// Whoever finds the mine without the trail is there all the same.
    void ReachCamp();
    void StormCamp();
    /// The gang shows itself at the ford.
    void SpringAmbush();
    /// The player went down, and tries again.
    void Retreat();
    void BeginChase();
    void CatchTrain();
    void BoardTrain();
    void BeginReckoning();
    void Decide(Fate fate);

    [[nodiscard]] Stage GetStage() const noexcept { return stage_; }
    [[nodiscard]] Fate ColesFate() const noexcept { return fate_; }
    [[nodiscard]] Fate TullysFate() const noexcept { return tully_; }
    [[nodiscard]] Fate VanesFate() const noexcept { return vane_; }
    [[nodiscard]] std::uint32_t Letters() const noexcept { return letters_; }
    [[nodiscard]] bool InFight() const noexcept {
        return (stage_ >= Stage::Ambush && stage_ <= Stage::Reckoning) ||
               (stage_ >= Stage::Assault && stage_ <= Stage::Verdict) ||
               (stage_ >= Stage::Boarding && stage_ <= Stage::Brink);
    }
    /// The leader has given up, and waits to hear what happens to him.
    [[nodiscard]] bool Deciding() const noexcept {
        return stage_ == Stage::Reckoning || stage_ == Stage::Verdict || stage_ == Stage::Brink;
    }
    /// Where a loaded game carries on: before the fight, if there is one.
    [[nodiscard]] Stage SavedStage() const noexcept;
    [[nodiscard]] std::uint8_t Mail() const noexcept { return mail_; }
    [[nodiscard]] bool Collected(std::size_t item) const {
        return ((static_cast<unsigned>(mail_) >> item) & 1U) != 0U;
    }
    [[nodiscard]] std::string Objective() const;
    /// Where to go next. Empty once the story is over.
    [[nodiscard]] std::optional<Vec3> Marker(const Vec3& player) const;
    /// Counts steps forward, so that sound and saving can react.
    [[nodiscard]] std::uint32_t Progress() const noexcept { return progress_; }

    /// Rejects combinations that play could not produce.
    [[nodiscard]] bool Restore(std::uint32_t stage, std::uint32_t mail, std::uint32_t fate,
                               std::uint32_t letters = 0, std::uint32_t tully = 0,
                               std::uint32_t vane = 0);

private:
    void Advance(Stage stage);

    std::array<Vec3, Settlement::kMailItems> items_;
    Vec3 marshal_;
    Vec3 wagon_;
    HighCamp camp_;
    Vec3 halt_{0.0F};
    Stage stage_{Stage::MeetMarshal};
    Fate fate_{Fate::Open};
    Fate tully_{Fate::Open};
    Fate vane_{Fate::Open};
    std::uint8_t mail_{0};
    std::uint32_t letters_{0};
    std::uint32_t progress_{0};
};

} // namespace frontier
