#include "frontier/gameplay/quest.h"

#include <bit>

namespace frontier {

namespace {

constexpr std::string_view kMarshal = "Marshal Crane";
constexpr std::string_view kYou = "You";

constexpr std::array kIntro{
    Line{kMarshal, "You there. You look like someone who can sit a horse."},
    Line{kMarshal,
         "Our mail wagon left the rail camp three weeks ago and never came in. The driver "
         "walked back half dead with thirst."},
    Line{kYou, "And the mail?"},
    Line{kMarshal,
         "Still out there. Follow the road east, over the ford, right to where it gives out "
         "among the mesas."},
    Line{kMarshal,
         "Bring back the satchel and whatever letters you can find. Folk here have waited "
         "long enough."}};
constexpr std::array kWaiting{Line{
    kMarshal, "The road east, over the ford, to its very end. That is where the wagon went down."}};
constexpr std::array kSearching{Line{
    kMarshal, "The satchel and three letters. The wind will have scattered them, but not far."}};
constexpr std::array kReturn{
    Line{kMarshal, "Well, I'll be. That is the satchel. Letters and all?"},
    Line{kYou, "All four pieces. The wagon is done for."},
    Line{kMarshal,
         "Wagons we can build. There are people in this town who will sleep better tonight "
         "because of you."},
    Line{kMarshal,
         "You have a place by our fire whenever you want it. Go on, the country is yours."}};
constexpr std::array kAfter{Line{kMarshal, "Good to see you, rider. Read any mail lately?"}};

constexpr float kArrival = 45.0F;

} // namespace

Quest::Quest(const Settlement& settlement)
    : items_(settlement.mail), marshal_(settlement.marshal), wagon_(settlement.wagonPosition) {}

void Quest::Advance(Stage stage) {
    stage_ = stage;
    ++progress_;
}

void Quest::Step(const Vec3& player) {
    if (stage_ == Stage::RideOut && glm::distance(player, wagon_) < kArrival) {
        Advance(Stage::CollectMail);
    }
}

std::span<const Line> Quest::MarshalLines() const {
    switch (stage_) {
    case Stage::MeetMarshal: return kIntro;
    case Stage::RideOut: return kWaiting;
    case Stage::CollectMail: return kSearching;
    case Stage::ReturnToMarshal: return kReturn;
    case Stage::Done: break;
    }
    return kAfter;
}

void Quest::FinishTalk() {
    if (stage_ == Stage::MeetMarshal) {
        Advance(Stage::RideOut);
    } else if (stage_ == Stage::ReturnToMarshal) {
        Advance(Stage::Done);
    }
}

std::optional<std::size_t> Quest::MailNear(const Vec3& player, float reach) const {
    if (stage_ != Stage::CollectMail) {
        return std::nullopt;
    }
    std::optional<std::size_t> nearest;
    for (std::size_t i = 0; i < items_.size(); ++i) {
        const float distance = glm::distance(player, items_[i]);
        if (!Collected(i) && distance < reach) {
            reach = distance;
            nearest = i;
        }
    }
    return nearest;
}

void Quest::Collect(std::size_t item) {
    if (stage_ != Stage::CollectMail || item >= items_.size() || Collected(item)) {
        return;
    }
    mail_ = static_cast<std::uint8_t>(mail_ | (1U << item));
    ++progress_;
    if (mail_ == kAllMail) {
        stage_ = Stage::ReturnToMarshal;
    }
}

std::string Quest::Objective() const {
    switch (stage_) {
    case Stage::MeetMarshal: return "Speak with Marshal Crane outside the marshal's office";
    case Stage::RideOut: return "Follow the road east to the lost mail wagon";
    case Stage::CollectMail:
        return "Gather the scattered mail (" + std::to_string(std::popcount(mail_)) + " of " +
               std::to_string(items_.size()) + ")";
    case Stage::ReturnToMarshal: return "Take the mail back to Marshal Crane";
    case Stage::Done: break;
    }
    return "The mail is home. Explore as you like";
}

std::optional<Vec3> Quest::Marker(const Vec3& player) const {
    switch (stage_) {
    case Stage::MeetMarshal:
    case Stage::ReturnToMarshal: return marshal_;
    case Stage::RideOut: return wagon_;
    case Stage::CollectMail:
        if (const auto item = MailNear(player, 1.0e9F)) {
            return items_[*item];
        }
        break;
    case Stage::Done: break;
    }
    return std::nullopt;
}

bool Quest::Restore(std::uint32_t stage, std::uint32_t mail) {
    if (stage > static_cast<std::uint32_t>(Stage::Done) || mail > kAllMail) {
        return false;
    }
    const auto wanted = static_cast<Stage>(stage);
    const bool consistent = wanted < Stage::CollectMail    ? mail == 0
                            : wanted == Stage::CollectMail ? mail < kAllMail
                                                           : mail == kAllMail;
    if (!consistent) {
        return false;
    }
    stage_ = wanted;
    mail_ = static_cast<std::uint8_t>(mail);
    return true;
}

} // namespace frontier
