// Tests for the gameplay cards (Libs/UI GameplayCards.cpp, card UI-07).
#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/GameplayCards.h"
#include "TestFramework.h"

#include <limits>
#include <set>

using namespace ih::ui;

namespace {

void checkClean(const GameplayCardVM& c) {
  for (const std::string& s : cardStrings(c)) {
    CHECK_MSG(!containsIntimateWording(s), s);
    // A dare is a risk the town rolls, never a chosen death.
    CHECK_MSG(s.find("suicide") == std::string::npos && s.find("kill yourself") == std::string::npos, s);
  }
}

}  // namespace

TEST_CASE(ui_gpl_stance_card_has_five_distinct_choices) {
  for (GplObligation o : {GplObligation::School, GplObligation::Work}) {
    const GameplayCardVM c = buildStanceCard(o, "Line cook", 2, true, GplStance::Coast);
    CHECK(c.kind == GameplayCardKind::Stance);
    CHECK(c.choices.size() == size_t(GplStance::Count));
    std::set<std::string> labels, hints;
    for (const GameplayChoiceVM& ch : c.choices) {
      CHECK(!ch.label.empty() && !ch.hint.empty() && ch.enabled);
      labels.insert(ch.label);
      hints.insert(ch.hint);
    }
    CHECK(labels.size() == c.choices.size() && hints.size() == c.choices.size());
    // The current stance is marked, and only it.
    for (size_t i = 0; i < c.choices.size(); ++i) CHECK(c.choices[i].recommended == (i == size_t(GplStance::Coast)));
    CHECK(c.dismissable);
    checkClean(c);
  }
  CHECK(buildStanceCard(GplObligation::School, "", 0, false, GplStance::HeadDown).title == "How do you go about school?");
  CHECK(buildStanceCard(GplObligation::Work, "Line cook", 2, false, GplStance::HeadDown).body == "Line cook, level 2.");
  CHECK(buildStanceCard(GplObligation::School, "", 0, true, GplStance::Coast).continueLabel == "Same as last season");
  CHECK(buildStanceCard(GplObligation::School, "", 0, false, GplStance::HeadDown).continueLabel == "Choose for me");
  CHECK(stanceLabel(GplStance::Skip, GplObligation::Work) == "Call in sick");
  CHECK(stanceLabel(GplStance::Skip, GplObligation::School) == "Skip");
}

TEST_CASE(ui_gpl_beat_card_must_be_answered_then_shows_the_result) {
  const GameplayCardVM c = buildBeatCard("School", "The teacher asks who wrote on the board.", {"Own up", "Stay quiet"});
  CHECK(c.kind == GameplayCardKind::Beat && c.kicker == "At school");
  CHECK(c.choices.size() == 2 && !c.dismissable);
  const GameplayCardVM a = beatAnswered(c, 1, "Nobody finds out. This time.");
  CHECK(a.choices.empty() && a.dismissable);
  CHECK(a.title == "Stay quiet" && a.body == "Nobody finds out. This time.");
  CHECK(beatAnswered(c, 0, "").body == "The day goes on.");
  CHECK(buildBeatCard("Mill", "x", {"a"}).kicker == "At Mill");
  // The deck's own header from Narrative wins; a blank one falls back.
  CHECK(buildBeatCard("Retired", "x", {"a"}, "In retirement").kicker == "In retirement");
  CHECK(buildBeatCard("Home", "x", {}, "  ").kicker == "At Home");
  CHECK(buildBeatCard("", "x", {}).dismissable);
  checkClean(c);
  checkClean(a);
}

TEST_CASE(ui_gpl_dawn_card_reads_the_season) {
  SeasonInput school;
  school.obligation = GplObligation::School;
  school.grade = "B";
  GameplayCardVM c = buildDawnCard(school);
  CHECK(c.kind == GameplayCardKind::Dawn && !c.lines.empty() && c.lines[0] == "Report card: B.");
  SeasonInput work;
  work.obligation = GplObligation::Work;
  work.jobTitle = "Shift manager";
  work.careerOutcome = "promoted";
  work.performance = 0.8;
  work.healthDelta = -3;
  work.miserableShare = 0.5;
  c = buildDawnCard(work);
  CHECK(c.lines.size() == 4);
  CHECK(c.lines[0] == "Promoted: Shift manager.");
  CHECK(c.lines[1] == "People noticed your work.");
  CHECK(c.lines[2] == "Your health slipped.");
  CHECK(c.lines[3] == "It was a hard season.");
  work.careerOutcome = "let_go";
  c = buildDawnCard(work);
  CHECK(c.lines[0] == "You were let go.");
  for (const std::string& l : c.lines) CHECK(l != "People noticed your work.");
  work.careerOutcome = "none";
  CHECK(buildDawnCard(work).lines[0] == "Still shift manager.");
  CHECK(buildDawnCard(SeasonInput{}).lines.size() == 1 && buildDawnCard(SeasonInput{}).lines[0] == "A quiet season.");
  checkClean(c);
}

TEST_CASE(ui_gpl_dare_card_shows_the_sims_chance_first) {
  CHECK(formatDeathChance(0).empty());
  CHECK(formatDeathChance(-1).empty());
  CHECK(formatDeathChance(0.025) == "About 1 in 40");
  CHECK(formatDeathChance(0.3) == "About 1 in 3");
  CHECK(formatDeathChance(0.45) == "About 1 in 2");
  CHECK(formatDeathChance(0.6) == "More likely than not");
  DareInput d;
  d.label = "Walk the bridge girders";
  d.tier = GplDareTier::Deadly;
  d.deathChance = 0.02;
  GameplayCardVM c = buildDareCard(d);
  CHECK(c.warning && c.body.find("About 1 in 50") != std::string::npos);
  CHECK(c.choices.size() == 2 && c.choices[0].enabled && c.choices[1].recommended);
  // On cooldown: greyed with the reason.
  d.cooldownSeasonsLeft = 3;
  c = buildDareCard(d);
  CHECK(!c.choices[0].enabled && c.choices[0].reason == "Not again for 3 seasons.");
  d.cooldownSeasonsLeft = 1;
  CHECK(buildDareCard(d).choices[0].reason == "Not again until next season.");
  // Unavailable: Gameplay's reason.
  d.cooldownSeasonsLeft = 0;
  d.available = false;
  d.reason = "You're too young.";
  CHECK(buildDareCard(d).choices[0].reason == "You're too young.");
  // A Thrill dare has no odds and no warning.
  DareInput t;
  t.label = "Ride the cart down Church Lane";
  c = buildDareCard(t);
  CHECK(!c.warning && c.body.find("kill") == std::string::npos);
  // Every dare recommends "Not today" (the card focuses it first), never "Do it".
  CHECK(!c.choices[0].recommended && c.choices[1].recommended && c.choices[1].label == "Not today");
  checkClean(c);
}

TEST_CASE(ui_gpl_hud_lines) {
  CHECK(activityLine("Eating", 1.1, false) == "Eating \xC2\xB7 about an hour left");
  CHECK(activityLine("Sleeping", 6.4, true) == "Sleeping \xC2\xB7 about 6 hours left \xC2\xB7 Autopilot");
  CHECK(activityLine("Chatting", 0.2, false) == "Chatting \xC2\xB7 almost done");
  CHECK(activityLine("Idle", 0, false) == "Idle");
  // Fuzzed hours (QA): NaN shows no time, absurd values are capped, never undefined.
  CHECK(activityLine("Idle", std::numeric_limits<double>::quiet_NaN(), false) == "Idle");
  CHECK(activityLine("Waiting", std::numeric_limits<double>::infinity(), false) == "Waiting \xC2\xB7 about 1000000 hours left");
  CHECK(activityLine("Waiting", 1e300, false) == "Waiting \xC2\xB7 about 1000000 hours left");
  CHECK(formatDeathChance(1e-300) == "About 1 in 1000000000000000");
  CHECK(activityLine("", 2, true).empty());
  CHECK(skipAheadLabel("School") == "Skip to School");
  CHECK(skipAheadLabel("") == "Skip ahead");
  CHECK(moodBandLabel(GplMoodBand::Glowing) == "Glowing");
  CHECK(buildMomentCard("first_kiss_placeholder", "x").kicker == "A first");
  CHECK(buildMomentCard("loss", "x").kicker == "In memory");
  CHECK(buildChapterCard("Teens", "Everything is loud.").kicker == "A new chapter");
}
