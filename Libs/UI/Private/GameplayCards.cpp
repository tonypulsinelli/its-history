// Gameplay cards (UI-07): stance picker, beat card, dawn card, chapter and
// milestone cards, dare confirm, and the HUD's activity and pacing lines.
#include "ItsHistoryUI/GameplayCards.h"

#include "ItsHistoryUI/ContentSafety.h"

namespace ih {
namespace ui {

namespace {

bool gplIsWork(GplObligation o) { return o == GplObligation::Work; }

// "School" / "work" / "the day".
std::string gplPlaceWord(GplObligation o) {
  switch (o) {
    case GplObligation::School: return "school";
    case GplObligation::Work: return "work";
    case GplObligation::None: break;
  }
  return "the day";
}

std::string gplLowerFirst(std::string s) {
  if (s.size() > 1 && s[0] >= 'A' && s[0] <= 'Z' && !(s[1] >= 'A' && s[1] <= 'Z')) s[0] = char(s[0] - 'A' + 'a');
  return s;
}

}  // namespace

// --- stance picker ---------------------------------------------------------------------------

std::string stanceLabel(GplStance s, GplObligation o) {
  switch (s) {
    case GplStance::HeadDown: return "Head down";
    case GplStance::Shine: return "Shine";
    case GplStance::MakeFriends: return "Make friends";
    case GplStance::Coast: return "Coast";
    case GplStance::Skip: return gplIsWork(o) ? "Call in sick" : "Skip";
    case GplStance::Count: break;
  }
  return "";
}

std::string stanceHint(GplStance s, GplObligation o) {
  const bool work = gplIsWork(o);
  switch (s) {
    case GplStance::HeadDown:
      return work ? "Steady, careful work. Tiring, but it adds up." : "Study hard. Tiring, but the grades come.";
    case GplStance::Shine:
      return work ? "Go for the big moments. You'll be noticed, for better or worse."
                  : "Put your hand up for everything. Brilliant or awkward.";
    case GplStance::MakeFriends:
      return work ? "Coworkers first. The work slips a little." : "Friends first. Grades slip a little.";
    case GplStance::Coast: return "Do the least you can get away with. Restful, and it shows.";
    case GplStance::Skip:
      return work ? "Mostly stay home. Do it often and you'll be let go." : "Mostly don't go. Grades fall, and people notice.";
    case GplStance::Count: break;
  }
  return "";
}

GameplayCardVM buildStanceCard(GplObligation o, const std::string& jobTitle, int level, bool hasCurrent,
                               GplStance current) {
  GameplayCardVM c;
  c.kind = GameplayCardKind::Stance;
  c.kicker = "This season";
  c.title = "How do you go about " + gplPlaceWord(o) + "?";
  if (gplIsWork(o) && !jobTitle.empty())
    c.body = safeText(level > 0 ? jobTitle + ", level " + std::to_string(level) + "." : jobTitle + ".");
  else if (o == GplObligation::School)
    c.body = "You can change your mind next season.";
  for (int i = 0; i < int(GplStance::Count); ++i) {
    GameplayChoiceVM ch;
    ch.label = stanceLabel(GplStance(i), o);
    ch.hint = stanceHint(GplStance(i), o);
    ch.recommended = hasCurrent && GplStance(i) == current;
    c.choices.push_back(ch);
  }
  // Gameplay keeps last season's stance (or the default) for this season.
  c.continueLabel = hasCurrent ? "Same as last season" : "Choose for me";
  c.dismissable = true;
  return c;
}

// --- beat card -------------------------------------------------------------------------------

GameplayCardVM buildBeatCard(const std::string& deck, const std::string& text,
                             const std::vector<std::string>& choiceLabels, const std::string& kicker) {
  GameplayCardVM c;
  c.kind = GameplayCardKind::Beat;
  if (kicker.find_first_not_of(" \t\r\n") != std::string::npos)
    c.kicker = kicker;
  else
    c.kicker = deck.empty() ? std::string("Today") : (deck == "School" ? std::string("At school") : "At " + deck);
  c.kicker = safeText(c.kicker);
  c.body = safeText(text);
  for (const std::string& l : choiceLabels) {
    GameplayChoiceVM ch;
    ch.label = safeText(l);
    c.choices.push_back(ch);
  }
  // A card with no choices is just a moment of the day.
  c.continueLabel = "Carry on";
  c.dismissable = choiceLabels.empty();
  return c;
}

GameplayCardVM beatAnswered(const GameplayCardVM& card, int choice, const std::string& result) {
  GameplayCardVM c = card;
  if (choice >= 0 && size_t(choice) < card.choices.size()) c.title = card.choices[size_t(choice)].label;
  c.body = safeText(result.empty() ? std::string("The day goes on.") : result);
  c.choices.clear();
  c.continueLabel = "Carry on";
  c.dismissable = true;
  return c;
}

// --- dawn card -------------------------------------------------------------------------------

GameplayCardVM buildDawnCard(const SeasonInput& s) {
  GameplayCardVM c;
  c.kind = GameplayCardKind::Dawn;
  c.kicker = "Dawn";
  c.title = "Another season behind you";
  if (s.obligation == GplObligation::School) {
    if (!s.grade.empty()) c.lines.push_back(safeText("Report card: " + s.grade + "."));
  } else if (s.obligation == GplObligation::Work) {
    const std::string job = safeText(s.jobTitle);
    if (s.careerOutcome == "promoted") c.lines.push_back(job.empty() ? "You were promoted." : "Promoted: " + job + ".");
    else if (s.careerOutcome == "demoted") c.lines.push_back(job.empty() ? "You were moved down." : "Moved down to " + gplLowerFirst(job) + ".");
    else if (s.careerOutcome == "let_go") c.lines.push_back("You were let go.");
    else if (!job.empty()) c.lines.push_back("Still " + gplLowerFirst(job) + ".");
    if (s.careerOutcome != "let_go") {
      if (s.performance >= 0.75) c.lines.push_back("People noticed your work.");
      else if (s.performance < 0.3) c.lines.push_back("Your work slipped.");
    }
  }
  if (s.healthDelta >= 1.0) c.lines.push_back("You feel healthier.");
  else if (s.healthDelta <= -1.0) c.lines.push_back("Your health slipped.");
  if (s.miserableShare >= 0.3) c.lines.push_back("It was a hard season.");
  if (c.lines.empty()) c.lines.push_back("A quiet season.");
  c.continueLabel = "Start the day";
  return c;
}

// --- chapter and milestone cards ------------------------------------------------------------

GameplayCardVM buildChapterCard(const std::string& title, const std::string& subtitle) {
  GameplayCardVM c;
  c.kind = GameplayCardKind::Chapter;
  c.kicker = "A new chapter";
  c.title = safeText(title);
  c.body = safeText(subtitle);
  c.continueLabel = "Carry on";
  return c;
}

GameplayCardVM buildMomentCard(const std::string& id, const std::string& text) {
  GameplayCardVM c;
  c.kind = GameplayCardKind::Moment;
  // Kickers for the milestones gameplay.md names; anything else is "A moment".
  if (id == "child_born") c.kicker = "A child";
  else if (id == "loss") c.kicker = "In memory";
  else if (id == "omen_met" || id == "all_omens_met") c.kicker = "A sign";
  else if (id.compare(0, 6, "first_") == 0) c.kicker = "A first";
  else c.kicker = "A moment";
  c.body = safeText(text);
  c.continueLabel = "Carry on";
  return c;
}

// --- dare confirm ---------------------------------------------------------------------------

std::string formatDeathChance(double chance) {
  if (!(chance > 0)) return "";
  if (chance >= 0.5) return "More likely than not";
  // 1 / chance, rounded, without libm.
  double inv = 1.0 / chance;
  if (inv > 1e15) inv = 1e15; // a vanishing chance can't overflow the cast (QA fuzz)
  const long long n = (long long)(inv + 0.5);
  if (n <= 2) return "About 1 in 2";
  return "About 1 in " + std::to_string(n);
}

GameplayCardVM buildDareCard(const DareInput& d) {
  GameplayCardVM c;
  c.kind = GameplayCardKind::Dare;
  c.kicker = d.tier == GplDareTier::Deadly ? "A real risk" : (d.tier == GplDareTier::Reckless ? "A reckless dare" : "A dare");
  c.title = safeText(d.label);
  const std::string odds = formatDeathChance(d.deathChance);
  if (d.tier == GplDareTier::Deadly || !odds.empty()) {
    c.warning = true;
    c.body = odds.empty() ? std::string("This could kill you.")
                          : "This could kill you. " + odds + ", and the town decides, not you.";
  } else {
    c.body = "A scrape, a story, maybe a bruise.";
  }
  GameplayChoiceVM go;
  go.label = "Do it";
  go.enabled = d.available && d.cooldownSeasonsLeft <= 0;
  if (!d.available) go.reason = safeText(d.reason.empty() ? std::string("Not now.") : d.reason);
  else if (d.cooldownSeasonsLeft > 0)
    go.reason = d.cooldownSeasonsLeft == 1 ? std::string("Not again until next season.")
                                           : "Not again for " + std::to_string(d.cooldownSeasonsLeft) + " seasons.";
  GameplayChoiceVM no;
  no.label = "Not today";
  // Always the safe default: the card focuses the recommended choice, so a stray
  // Enter on any dare (even a Thrill) answers "Not today", never "Do it".
  no.recommended = true;
  c.choices.push_back(go);
  c.choices.push_back(no);
  c.continueLabel = "Not today";
  return c;
}

// --- HUD ------------------------------------------------------------------------------------

std::string moodBandLabel(GplMoodBand b) {
  switch (b) {
    case GplMoodBand::Miserable: return "Miserable";
    case GplMoodBand::Low: return "Low";
    case GplMoodBand::Okay: return "Okay";
    case GplMoodBand::Good: return "Good";
    case GplMoodBand::Glowing: return "Glowing";
  }
  return "Okay";
}

std::string activityLine(const std::string& label, double hoursLeft, bool fromAutopilot) {
  std::string s = safeText(label);
  if (s.empty()) return "";
  if (hoursLeft >= 0.75) {
    const long long h = (long long)((hoursLeft > 1e6 ? 1e6 : hoursLeft) + 0.5); // inf can't overflow the cast (QA fuzz)
    s += h == 1 ? " \xC2\xB7 about an hour left" : " \xC2\xB7 about " + std::to_string(h) + " hours left";
  } else if (hoursLeft > 0.05) {
    s += " \xC2\xB7 almost done";
  }
  if (fromAutopilot) s += " \xC2\xB7 Autopilot";
  return s;
}

std::string skipAheadLabel(const std::string& skipTo) {
  return skipTo.empty() ? std::string("Skip ahead") : "Skip to " + safeText(skipTo);
}

std::string liveOutLabel() { return "Live out the years"; }

std::vector<std::string> cardStrings(const GameplayCardVM& c) {
  std::vector<std::string> out = {c.kicker, c.title, c.body, c.continueLabel};
  for (const std::string& l : c.lines) out.push_back(l);
  for (const GameplayChoiceVM& ch : c.choices) {
    out.push_back(ch.label);
    out.push_back(ch.hint);
    out.push_back(ch.reason);
  }
  return out;
}

}  // namespace ui
}  // namespace ih
