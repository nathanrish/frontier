#include "frontier/gameplay/quest.h"

#include <algorithm>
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
         "long enough."},
    Line{kMarshal, "And take this revolver. I hope you bring it back clean."}};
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
constexpr std::array kReturnCaptured{
    Line{kMarshal, "Is that Silas Cole on that horse?"},
    Line{kYou, "The wagon never broke down. He held it up, and then he waited for whoever came."},
    Line{kMarshal, "And you brought him in breathing. I had you down for a rider, not a lawman."},
    Line{kYou, "So did I."},
    Line{kMarshal,
         "There is a letter here from his sister. I will see that he gets to read it. Go and sit "
         "by the fire. You have earned it."}};
constexpr std::array kReturnReleased{
    Line{kMarshal, "The satchel, and all the letters. There was shooting. We heard it from here."},
    Line{kYou, "Cole's people robbed the wagon. They will not be doing it again."},
    Line{kMarshal, "And Cole?"}, Line{kYou, "Gone east. I let him go."},
    Line{kMarshal,
         "Somebody left the rail camp's payroll on my step an hour ago. Every dollar. I did "
         "wonder. Maybe you read people better than I do."}};
constexpr std::array kReturnKilled{
    Line{kMarshal, "All the mail. And the look of someone who paid for it."},
    Line{kYou, "Cole robbed the wagon. He is at the ford. He had given up."},
    Line{kMarshal, "I see."},
    Line{kMarshal,
         "His sister writes here every month. This one is for him. You had better hold on to it "
         "until you know what to write back."}};
constexpr std::array kAfter{Line{kMarshal, "Good to see you, rider. Read any mail lately?"}};
constexpr std::array kAfterCaptured{
    Line{kMarshal, "Cole is asking for paper and a pen. First time for everything."}};
constexpr std::array kAfterReleased{
    Line{kMarshal, "Letter came through from the east. No name on it. It only says thank you."}};
constexpr std::array kAfterKilled{
    Line{kMarshal, "Written that letter yet? No. I would not know how to start it either."}};

// The second story. What the marshal knows depends on what became of Cole.
constexpr std::string_view kRuth = "Ruth Cole";
constexpr std::array kTakenCaptured{
    Line{kMarshal, "I need you again. Cole's sister came in on the stage. Ruth. She sat with him "
                   "an hour, through the bars."},
    Line{kMarshal, "Then what is left of his gang took her off the street. Boone Tully leads them "
                   "now. He wants Cole for her."},
    Line{kYou, "Would you trade?"},
    Line{kMarshal, "Cole won't have it. He drew me a map instead. It is good, too. They are at the "
                   "old mine, high in the western mountains."}};
constexpr std::array kTakenReleased{
    Line{kMarshal, "I need you again. Cole's sister came in on the stage. Ruth. She had a letter "
                   "from him, the first in four years."},
    Line{kMarshal, "Boone Tully met that stage before he did. He has what is left of the gang, and "
                   "he wants the payroll Cole gave back."},
    Line{kYou, "Does Cole know?"},
    Line{kMarshal, "Somebody took a horse from the rail camp last night, and left the money for "
                   "it. What do you think?"}};
constexpr std::array kTakenKilled{
    Line{kMarshal, "Cole's sister came in on the stage. Ruth. She had come to talk him home."},
    Line{kMarshal, "I told her he was dead. She asked who fired. I said I would let you answer "
                   "that."},
    Line{kYou, "Where is she?"},
    Line{kMarshal, "Gone. Boone Tully took her off the street last night, with what is left of the "
                   "gang. He says whoever shot Cole can come up and get her."}};
constexpr std::array kTakenOpen{
    Line{kMarshal, "I need you again. A Ruth Cole came in on the stage, looking for her brother. "
                   "Silas Cole. It was his gang that robbed your wagon."},
    Line{kMarshal, "He ran out on them, and Boone Tully leads them now. Tully thinks she knows "
                   "where Cole went. He took her off the street."},
    Line{kYou, "Does she know?"}, Line{kMarshal, "She came here to ask me."}};
constexpr std::array kTakenEnd{
    Line{kMarshal, "They went west, off the end of the road and up. There is a blizzard coming "
                   "down off those mountains to meet you."},
    Line{kMarshal, "It will fill their tracks, and it will kill you if you stand about in it. "
                   "Light the old camp fires on your way."},
    Line{kMarshal, "But nobody can see through it either. Get close before you are seen."},
    Line{kYou, "Then I had better start."}};
constexpr std::array kHunting{
    Line{kMarshal, "West, to where their tracks leave the road, and then up to the old mine. Light "
                   "the camp fires when the cold gets into you."}};

constexpr std::array kHomeCaptured{
    Line{kRuth, "I would like to see my brother now, Marshal."},
    Line{kMarshal, "Door is open, ma'am. So is his, as of this morning. The judge liked the map."},
    Line{kRuth, "Then he can carry my bags."}};
constexpr std::array kHomeReleased{
    Line{kMarshal, "Silas Cole. You have some nerve, riding down my street."},
    Line{"Silas Cole",
         "Yes, sir. I only came to see her safe. The cell is through there, I think."},
    Line{kMarshal, "The cell is full of firewood. Take your sister in by the stove, son, before I "
                   "remember who you are."}};
constexpr std::array kHomeKilled{
    Line{kRuth, "You told me all of it, on the way down. You did not leave anything out."},
    Line{kYou, "No, ma'am."},
    Line{kRuth, "And you came up that mountain for me. I do not know what to do with both of those "
                "things."},
    Line{kYou, "There is a letter of yours that nobody ever answered."},
    Line{kRuth, "Then sit down, and help me write it."}};
constexpr std::array kHomeOpen{
    Line{kMarshal, "Miss Cole. I am sorry it was not him that came for you."},
    Line{kRuth, "Somebody did. I will leave a letter here, in case he passes through."},
    Line{kMarshal, "The mail gets through these days, ma'am. I know the rider."}};
constexpr std::array kTullyBrought{
    Line{kMarshal, "And Boone Tully, alive, and blue as a trout. You could have left him."},
    Line{kYou, "I thought about it the whole way down."}};
constexpr std::array kTullyLeft{Line{kMarshal, "Tully?"},
                                Line{kYou, "On the mountain. I left him to the weather."},
                                Line{kMarshal, "Then we will look for him in the spring."}};
constexpr std::array kTullyKilled{
    Line{kMarshal, "Tully?"}, Line{kYou, "He is not coming down."},
    Line{kMarshal, "I will not pretend to be sorry. But I am sorry for you."}};
constexpr std::array kLater{
    Line{kMarshal, "Snow is off the lower road. Folk are talking about you as if you had put it "
                   "there."}};

constexpr float kArrival = 45.0F;
constexpr float kTrailhead = 32.0F;

} // namespace

Quest::Quest(const Settlement& settlement)
    : items_(settlement.mail), marshal_(settlement.marshal), wagon_(settlement.wagonPosition),
      camp_(settlement.camp) {}

void Quest::Advance(Stage stage) {
    stage_ = stage;
    ++progress_;
}

void Quest::Step(const Vec3& player) {
    if (stage_ == Stage::RideOut && glm::distance(player, wagon_) < kArrival) {
        Advance(Stage::CollectMail);
    } else if (stage_ == Stage::RideWest && glm::distance(player, camp_.trailhead) < kTrailhead) {
        Advance(Stage::Trail);
    }
}

std::vector<Line> Quest::MarshalLines() const {
    const auto say = [](auto... parts) {
        std::vector<Line> lines;
        (lines.insert(lines.end(), parts.begin(), parts.end()), ...);
        return lines;
    };
    using Lines = std::span<const Line>;
    const auto byFate = [](Fate fate, Lines open, Lines captured, Lines released, Lines killed) {
        switch (fate) {
        case Fate::Captured: return captured;
        case Fate::Released: return released;
        case Fate::Killed: return killed;
        case Fate::Open: break;
        }
        return open;
    };
    switch (stage_) {
    case Stage::MeetMarshal: return say(kIntro);
    case Stage::RideOut: return say(kWaiting);
    case Stage::CollectMail: return say(kSearching);
    case Stage::ReturnToMarshal:
        // Open when the player found another way across the river.
        return say(byFate(fate_, kReturn, kReturnCaptured, kReturnReleased, kReturnKilled));
    case Stage::Done:
        return say(byFate(fate_, kAfter, kAfterCaptured, kAfterReleased, kAfterKilled),
                   byFate(fate_, kTakenOpen, kTakenCaptured, kTakenReleased, kTakenKilled),
                   kTakenEnd);
    case Stage::Descent:
        return say(byFate(fate_, kHomeOpen, kHomeCaptured, kHomeReleased, kHomeKilled),
                   byFate(tully_, {}, kTullyBrought, kTullyLeft, kTullyKilled));
    case Stage::Home: return say(kLater);
    default: return say(kHunting);
    }
}

void Quest::FinishTalk() {
    if (stage_ == Stage::MeetMarshal) {
        Advance(Stage::RideOut);
    } else if (stage_ == Stage::ReturnToMarshal) {
        Advance(Stage::Done);
    } else if (stage_ == Stage::Done) {
        Advance(Stage::RideWest);
    } else if (stage_ == Stage::Descent) {
        Advance(Stage::Home);
    }
}

std::optional<std::size_t> Quest::LetterNear(const Vec3& player, float reach) const {
    if (stage_ != Stage::Trail) {
        return std::nullopt;
    }
    std::optional<std::size_t> nearest;
    for (std::size_t i = letters_; i < camp_.letters.size(); ++i) {
        const float distance = glm::distance(player, camp_.letters.at(i));
        if (distance < reach) {
            reach = distance;
            nearest = i;
        }
    }
    return nearest;
}

void Quest::TakeLetter(std::size_t letter) {
    if (stage_ != Stage::Trail || letter < letters_ || letter >= HighCamp::kLetters) {
        return;
    }
    letters_ = static_cast<std::uint32_t>(letter) + 1U;
    ++progress_;
    if (letters_ == HighCamp::kLetters) {
        stage_ = Stage::HighCamp;
    }
}

void Quest::ReachCamp() {
    if (stage_ == Stage::Trail) {
        letters_ = HighCamp::kLetters;
        Advance(Stage::HighCamp);
    }
}

void Quest::StormCamp() {
    if (stage_ == Stage::HighCamp) {
        Advance(Stage::Assault);
    }
}

Quest::Stage Quest::SavedStage() const noexcept {
    if (!InFight()) {
        return stage_;
    }
    return stage_ >= Stage::Assault ? Stage::HighCamp : Stage::ReturnToMarshal;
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

void Quest::SpringAmbush() {
    if (stage_ == Stage::ReturnToMarshal && fate_ == Fate::Open) {
        Advance(Stage::Ambush);
    }
}

void Quest::Retreat() {
    stage_ = SavedStage();
}

void Quest::BeginChase() {
    if (stage_ == Stage::Ambush) {
        Advance(Stage::Chase);
    } else if (stage_ == Stage::Assault) {
        Advance(Stage::Pursuit);
    }
}

void Quest::BeginReckoning() {
    if (stage_ == Stage::Ambush || stage_ == Stage::Chase) {
        Advance(Stage::Reckoning);
    } else if (stage_ == Stage::Assault || stage_ == Stage::Pursuit) {
        Advance(Stage::Verdict);
    }
}

void Quest::Decide(Fate fate) {
    if (stage_ == Stage::Reckoning && fate != Fate::Open) {
        fate_ = fate;
        Advance(Stage::ReturnToMarshal);
    } else if (stage_ == Stage::Verdict && fate != Fate::Open) {
        tully_ = fate;
        Advance(Stage::Descent);
    }
}

std::string Quest::Objective() const {
    switch (stage_) {
    case Stage::MeetMarshal: return "Speak with Marshal Crane outside the marshal's office";
    case Stage::RideOut: return "Follow the road east to the lost mail wagon";
    case Stage::CollectMail:
        return "Gather the scattered mail (" + std::to_string(std::popcount(mail_)) + " of " +
               std::to_string(items_.size()) + ")";
    case Stage::ReturnToMarshal:
        return fate_ == Fate::Captured ? "Take Cole and the mail to Marshal Crane"
                                       : "Take the mail back to Marshal Crane";
    case Stage::Ambush: return "Fight your way past Cole's gang at the ford";
    case Stage::Chase: return "Run down Silas Cole";
    case Stage::Reckoning: return "Decide what happens to Silas Cole";
    case Stage::Done: return "The mail is home. Marshal Crane has news when you are ready";
    case Stage::RideWest: return "Ride west along the road to where the gang's tracks leave it";
    case Stage::Trail: return "Follow the tracks into the mountains before the snow fills them";
    case Stage::HighCamp: return "Find Tully's camp at the old mine";
    case Stage::Assault: return "Free Ruth Cole. The storm hides you until you are close";
    case Stage::Pursuit: return "Run down Boone Tully";
    case Stage::Verdict: return "Decide what happens to Boone Tully";
    case Stage::Descent: return "Bring Ruth Cole down to Marshal Crane, out of the storm";
    case Stage::Home: break;
    }
    return "Ruth Cole is safe. Explore as you like";
}

std::optional<Vec3> Quest::Marker(const Vec3& player) const {
    switch (stage_) {
    case Stage::MeetMarshal:
    case Stage::ReturnToMarshal:
    case Stage::Done:
    case Stage::Descent: return marshal_;
    case Stage::RideWest: return camp_.trailhead;
    case Stage::Trail: return camp_.letters.at(std::min<std::size_t>(letters_, 2));
    case Stage::HighCamp: return camp_.center;
    case Stage::RideOut: return wagon_;
    case Stage::CollectMail:
        if (const auto item = MailNear(player, 1.0e9F)) {
            return items_[*item];
        }
        break;
    default: break;
    }
    return std::nullopt;
}

bool Quest::Restore(std::uint32_t stage, std::uint32_t mail, std::uint32_t fate,
                    std::uint32_t letters, std::uint32_t tully) {
    if (stage > static_cast<std::uint32_t>(Stage::Home) || mail > kAllMail ||
        fate > static_cast<std::uint32_t>(Fate::Killed) ||
        tully > static_cast<std::uint32_t>(Fate::Killed)) {
        return false;
    }
    const auto wanted = static_cast<Stage>(stage);
    const bool fighting = (wanted >= Stage::Ambush && wanted <= Stage::Reckoning) ||
                          (wanted >= Stage::Assault && wanted <= Stage::Verdict);
    const bool trail = wanted < Stage::Trail    ? letters == 0
                       : wanted == Stage::Trail ? letters < HighCamp::kLetters
                                                : letters == HighCamp::kLetters;
    if (fighting || !trail || (wanted >= Stage::Descent) != (tully != 0)) {
        return false;
    }
    const bool consistent = wanted < Stage::CollectMail    ? mail == 0
                            : wanted == Stage::CollectMail ? mail < kAllMail
                                                           : mail == kAllMail;
    if (!consistent || (wanted < Stage::ReturnToMarshal && fate != 0)) {
        return false;
    }
    fate_ = static_cast<Fate>(fate);
    tully_ = static_cast<Fate>(tully);
    letters_ = letters;
    stage_ = wanted;
    mail_ = static_cast<std::uint8_t>(mail);
    return true;
}

} // namespace frontier
