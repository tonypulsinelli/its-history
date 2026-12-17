// Gameplay cards (UI-07): stance picker, beat card, dawn card, chapter and
// milestone cards, dare confirm, and the HUD's activity and pacing lines.
#include "ItsHistoryUI/GameplayCards.h"

#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/DayPlan.h"
#include "ItsHistoryUI/UIText.h"

namespace ih {
namespace ui {

namespace {

bool gplIsWork(GplObligation o) { return o == GplObligation::Work; }


std::string gplLowerFirst(std::string s) {
  if (s.size() > 1 && s[0] >= 'A' && s[0] <= 'Z' && !(s[1] >= 'A' && s[1] <= 'Z')) s[0] = char(s[0] - 'A' + 'a');
  return s;
}

}  // namespace

// --- stance picker ---------------------------------------------------------------------------

std::string stanceLabel(GplStance s, GplObligation o) {
  switch (s) {
    case GplStance::HeadDown: return tr("ui.cards.stance_head_down");
    case GplStance::Shine: return tr("ui.cards.stance_shine");
    case GplStance::MakeFriends: return tr("ui.cards.stance_make_friends");
    case GplStance::Coast: return tr("ui.cards.stance_coast");
    case GplStance::Skip: return tr(gplIsWork(o) ? "ui.cards.stance_call_in_sick" : "ui.cards.stance_skip");
    case GplStance::Count: break;
  }
  return "";
}

std::string stanceHint(GplStance s, GplObligation o) {
  const bool work = gplIsWork(o);
  switch (s) {
    case GplStance::HeadDown:
      return tr(work ? "ui.cards.hint_head_down_work" : "ui.cards.hint_head_down_school");
    case GplStance::Shine: return tr(work ? "ui.cards.hint_shine_work" : "ui.cards.hint_shine_school");
    case GplStance::MakeFriends:
      return tr(work ? "ui.cards.hint_make_friends_work" : "ui.cards.hint_make_friends_school");
    case GplStance::Coast: return tr("ui.cards.hint_coast");
    case GplStance::Skip: return tr(work ? "ui.cards.hint_skip_work" : "ui.cards.hint_skip_school");
    case GplStance::Count: break;
  }
  return "";
}

GameplayCardVM buildStanceCard(GplObligation o, const std::string& jobTitle, int level, bool hasCurrent,
                               GplStance current) {
  GameplayCardVM c;
  c.kind = GameplayCardKind::Stance;
  c.kicker = tr("ui.cards.stance_kicker");
  c.title = tr(o == GplObligation::School ? "ui.cards.stance_title_school"
               : o == GplObligation::Work ? "ui.cards.stance_title_work"
                                          : "ui.cards.stance_title_day");
  if (gplIsWork(o) && !jobTitle.empty())
    c.body = safeText(level > 0 ? tr("ui.cards.job_level", {{"job", jobTitle}, {"level", level}})
                                : tr("ui.cards.job", {{"job", jobTitle}}));
  else if (o == GplObligation::School)
    c.body = tr("ui.cards.stance_school_body");
  for (int i = 0; i < int(GplStance::Count); ++i) {
    GameplayChoiceVM ch;
    ch.label = stanceLabel(GplStance(i), o);
    ch.hint = stanceHint(GplStance(i), o);
    ch.recommended = hasCurrent && GplStance(i) == current;
    c.choices.push_back(ch);
  }
  // Gameplay keeps last season's stance (or the default) for this season.
  c.continueLabel = tr(hasCurrent ? "ui.cards.stance_same" : "ui.cards.stance_choose_for_me");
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
    c.kicker = deck.empty() ? tr("ui.cards.beat_today")
                            : (deck == "School" ? tr("ui.cards.beat_at_school") : tr("ui.cards.beat_at", {{"deck", deck}}));
  c.kicker = safeText(c.kicker);
  c.body = safeText(text);
  for (const std::string& l : choiceLabels) {
    GameplayChoiceVM ch;
    ch.label = safeText(l);
    c.choices.push_back(ch);
  }
  // A card with no choices is just a moment of the day.
  c.continueLabel = tr("ui.cards.carry_on");
  c.dismissable = choiceLabels.empty();
  return c;
}

GameplayCardVM beatAnswered(const GameplayCardVM& card, int choice, const std::string& result) {
  GameplayCardVM c = card;
  if (choice >= 0 && size_t(choice) < card.choices.size()) c.title = card.choices[size_t(choice)].label;
  c.body = safeText(result.empty() ? tr("ui.cards.beat_day_goes_on") : result);
  c.choices.clear();
  c.continueLabel = tr("ui.cards.carry_on");
  c.dismissable = true;
  return c;
}

// --- dawn card -------------------------------------------------------------------------------

GameplayCardVM buildDawnCard(const SeasonInput& s) {
  GameplayCardVM c;
  c.kind = GameplayCardKind::Dawn;
  c.kicker = tr("ui.cards.dawn_kicker");
  c.title = tr("ui.cards.dawn_title");
  if (s.obligation == GplObligation::School) {
    if (!s.grade.empty()) c.lines.push_back(safeText(tr("ui.cards.dawn_report_card", {{"grade", s.grade}})));
  } else if (s.obligation == GplObligation::Work) {
    const std::string job = safeText(s.jobTitle);
    // jobLower: the title with its first letter lower-cased (English: "Moved down to clerk.").
    const std::vector<TextArg> args = {{"job", job}, {"jobLower", gplLowerFirst(job)}};
    if (s.careerOutcome == "promoted")
      c.lines.push_back(tr(job.empty() ? "ui.cards.dawn_promoted" : "ui.cards.dawn_promoted_to", args));
    else if (s.careerOutcome == "demoted")
      c.lines.push_back(tr(job.empty() ? "ui.cards.dawn_demoted" : "ui.cards.dawn_demoted_to", args));
    else if (s.careerOutcome == "let_go") c.lines.push_back(tr("ui.cards.dawn_let_go"));
    else if (!job.empty()) c.lines.push_back(tr("ui.cards.dawn_still", args));
    if (s.careerOutcome != "let_go") {
      if (s.performance >= 0.75) c.lines.push_back(tr("ui.cards.dawn_work_noticed"));
      else if (s.performance < 0.3) c.lines.push_back(tr("ui.cards.dawn_work_slipped"));
    }
  }
  if (s.healthDelta >= 1.0) c.lines.push_back(tr("ui.cards.dawn_healthier"));
  else if (s.healthDelta <= -1.0) c.lines.push_back(tr("ui.cards.dawn_health_slipped"));
  if (s.miserableShare >= 0.3) c.lines.push_back(tr("ui.cards.dawn_hard_season"));
  if (c.lines.empty()) c.lines.push_back(tr("ui.cards.dawn_quiet_season"));
  c.continueLabel = tr("ui.cards.dawn_start");
  return c;
}

// --- chapter and milestone cards ------------------------------------------------------------

GameplayCardVM buildChapterCard(const std::string& title, const std::string& subtitle) {
  GameplayCardVM c;
  c.kind = GameplayCardKind::Chapter;
  c.kicker = tr("ui.cards.chapter_kicker");
  c.title = safeText(title);
  c.body = safeText(subtitle);
  c.continueLabel = tr("ui.cards.carry_on");
  return c;
}

GameplayCardVM buildMomentCard(const std::string& id, const std::string& text) {
  GameplayCardVM c;
  c.kind = GameplayCardKind::Moment;
  // Kickers for the milestones gameplay.md names; anything else is "A moment".
  if (id == "child_born") c.kicker = tr("ui.cards.moment_child");
  else if (id == "loss") c.kicker = tr("ui.cards.moment_loss");
  else if (id == "omen_met" || id == "all_omens_met") c.kicker = tr("ui.cards.moment_sign");
  else if (id.compare(0, 6, "first_") == 0) c.kicker = tr("ui.cards.moment_first");
  else c.kicker = tr("ui.cards.moment_other");
  c.body = safeText(text);
  c.continueLabel = tr("ui.cards.carry_on");
  return c;
}

// --- dare confirm ---------------------------------------------------------------------------

std::string formatDeathChance(double chance) {
  if (!(chance > 0)) return "";
  if (chance >= 0.5) return tr("ui.cards.odds_likely");
  // 1 / chance, rounded, without libm.
  double inv = 1.0 / chance;
  if (inv > 1e15) inv = 1e15; // a vanishing chance can't overflow the cast (QA fuzz)
  const long long n = (long long)(inv + 0.5);
  return tr("ui.cards.odds_one_in", {{"n", int64_t(n <= 2 ? 2 : n)}});
}

GameplayCardVM buildDareCard(const DareInput& d) {
  GameplayCardVM c;
  c.kind = GameplayCardKind::Dare;
  c.kicker = dareTierWords(d.tier);
  c.title = safeText(d.label);
  const std::string odds = formatDeathChance(d.deathChance);
  if (d.tier == GplDareTier::Deadly || !odds.empty()) {
    c.warning = true;
    c.body = odds.empty() ? tr("ui.cards.dare_could_kill") : tr("ui.cards.dare_could_kill_odds", {{"odds", odds}});
  } else {
    c.body = tr("ui.cards.dare_harmless");
  }
  GameplayChoiceVM go;
  go.label = tr("ui.cards.dare_do_it");
  go.enabled = d.available && d.cooldownSeasonsLeft <= 0;
  if (!d.available) go.reason = safeText(d.reason.empty() ? tr("ui.day.dare_not_now") : d.reason);
  else if (d.cooldownSeasonsLeft > 0) go.reason = tr("ui.day.dare_cooldown", {{"seasons", d.cooldownSeasonsLeft}});
  GameplayChoiceVM no;
  no.label = tr("ui.cards.dare_not_today");
  // Always the safe default: the card focuses the recommended choice, so a stray
  // Enter on any dare (even a Thrill) answers "Not today", never "Do it".
  no.recommended = true;
  c.choices.push_back(go);
  c.choices.push_back(no);
  c.continueLabel = tr("ui.cards.dare_not_today");
  return c;
}

// --- HUD ------------------------------------------------------------------------------------

std::string moodBandLabel(GplMoodBand b) {
  switch (b) {
    case GplMoodBand::Miserable: return tr("ui.cards.mood_miserable");
    case GplMoodBand::Low: return tr("ui.cards.mood_low");
    case GplMoodBand::Okay: return tr("ui.cards.mood_okay");
    case GplMoodBand::Good: return tr("ui.cards.mood_good");
    case GplMoodBand::Glowing: return tr("ui.cards.mood_glowing");
  }
  return tr("ui.cards.mood_okay");
}

std::string activityLine(const std::string& label, double hoursLeft, bool fromAutopilot) {
  std::string s = safeText(label);
  if (s.empty()) return "";
  if (hoursLeft >= 0.75) {
    const long long h = (long long)((hoursLeft > 1e6 ? 1e6 : hoursLeft) + 0.5); // inf can't overflow the cast (QA fuzz)
    s = tr("ui.cards.activity_hours_left", {{"activity", s}, {"hours", int64_t(h)}});
  } else if (hoursLeft > 0.05) {
    s = tr("ui.cards.activity_almost_done", {{"activity", s}});
  }
  if (fromAutopilot) s = tr("ui.cards.activity_autopilot", {{"activity", s}});
  return s;
}

std::string skipAheadLabel(const std::string& skipTo) {
  return skipTo.empty() ? tr("ui.cards.skip_ahead") : tr("ui.cards.skip_to", {{"to", safeText(skipTo)}});
}

std::string liveOutLabel() { return tr("ui.cards.live_out"); }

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
