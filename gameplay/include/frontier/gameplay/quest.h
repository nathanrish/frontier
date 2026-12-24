#pragma once

#include "frontier/gameplay/settlement.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace frontier {

/// One spoken line.
struct Line {
    std::string_view speaker;
    std::string_view text;
};

/// The story: find the lost mail wagon, get the mail past the people who robbed it, and decide what
/// becomes of their leader. Pure rules with no world access, so it can be tested on its own.
class Quest {
public:
    /// Saved as numbers, so new stages go at the end. The last three happen while the mail is on
    /// its way home, and are never saved: a loaded game starts again before the ford.
    enum class Stage : std::uint8_t {
        MeetMarshal,
        RideOut,
        CollectMail,
        ReturnToMarshal,
        Done,
        Ambush,
        Chase,
        Reckoning
    };
    /// What became of Silas Cole.
    enum class Fate : std::uint8_t { Open, Captured, Released, Killed };
    static constexpr std::uint8_t kAllMail = (1U << Settlement::kMailItems) - 1U;

    explicit Quest(const Settlement& settlement);

    /// Notices arrival at the wagon.
    void Step(const Vec3& player);
    /// The next conversation with the marshal. Its effect applies when FinishTalk is called.
    [[nodiscard]] std::span<const Line> MarshalLines() const;
    void FinishTalk();
    /// The uncollected mail item within reach, if any.
    [[nodiscard]] std::optional<std::size_t> MailNear(const Vec3& player, float reach) const;
    void Collect(std::size_t item);
    /// The gang shows itself at the ford.
    void SpringAmbush();
    /// The player went down, and tries again.
    void Retreat();
    void BeginChase();
    void BeginReckoning();
    void Decide(Fate fate);

    [[nodiscard]] Stage GetStage() const noexcept { return stage_; }
    [[nodiscard]] Fate ColesFate() const noexcept { return fate_; }
    [[nodiscard]] bool InFight() const noexcept { return stage_ >= Stage::Ambush; }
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
    [[nodiscard]] bool Restore(std::uint32_t stage, std::uint32_t mail, std::uint32_t fate);

private:
    void Advance(Stage stage);

    std::array<Vec3, Settlement::kMailItems> items_;
    Vec3 marshal_;
    Vec3 wagon_;
    Stage stage_{Stage::MeetMarshal};
    Fate fate_{Fate::Open};
    std::uint8_t mail_{0};
    std::uint32_t progress_{0};
};

} // namespace frontier
