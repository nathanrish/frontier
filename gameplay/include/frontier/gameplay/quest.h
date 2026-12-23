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

/// The one short story: find the lost mail wagon and bring the mail home. Pure rules with no
/// world access, so it can be tested on its own.
class Quest {
public:
    enum class Stage : std::uint8_t { MeetMarshal, RideOut, CollectMail, ReturnToMarshal, Done };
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

    [[nodiscard]] Stage GetStage() const noexcept { return stage_; }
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
    [[nodiscard]] bool Restore(std::uint32_t stage, std::uint32_t mail);

private:
    void Advance(Stage stage);

    std::array<Vec3, Settlement::kMailItems> items_;
    Vec3 marshal_;
    Vec3 wagon_;
    Stage stage_{Stage::MeetMarshal};
    std::uint8_t mail_{0};
    std::uint32_t progress_{0};
};

} // namespace frontier
