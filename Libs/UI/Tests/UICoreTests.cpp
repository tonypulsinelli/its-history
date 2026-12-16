// Tests for the UI presentation core (Libs/UI). Built by Libs/UI/CMakeLists.txt
// as its_history_ui_tests and run by ctest. Not part of any Unreal module.

#include "ItsHistory/Simulation.h"
#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/LifeLength.h"
#include "ItsHistoryUI/Settings.h"
#include "ItsHistoryUI/Theme.h"
#include "ItsHistoryUI/ViewModels.h"
#include "Policies.h"
#include "TestFramework.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <set>
#include <sstream>

using namespace ih;
using namespace ih::ui;

namespace {

struct IdleAgent : PlayerAgent {
  bool acceptsBond(const World&, const Person&, const Person&) override { return true; }
  bool wantsChild(const World&, const Person&) override { return true; }
};

// A run played by a scripted policy up to `yearsIntoLife` years into the
// second life, with a snapshot of the town taken at the first death.
struct SecondLife {
  explicit SecondLife(uint64_t seed, int yearsIntoLife = 20) : sim(SimConfig{}, seed) {
    sim.generateTown();
    sim.startRun(&policy);
    while (sim.state() == RunState::Alive) sim.step();
    death = buildDeath(sim.world(), sim.playerSoul());
    snapshot = captureTownSnapshot(sim.world(), sim.playerSoul());
    reborn = sim.resolveAfterlife();
    if (reborn) {
      skip = buildTimeSkip(snapshot, sim.world(), sim.playerSoul());
      rebirth = buildRebirth(sim.world(), sim.playerSoul());
    }
    for (int i = 0; reborn && i < yearsIntoLife * kWeeksPerYear && sim.state() == RunState::Alive; ++i) sim.step();
  }
  const World& w() const { return sim.world(); }
  SoulId soul() const { return sim.playerSoul(); }
  PersonId me() const { return sim.world().soul(sim.playerSoul()).current; }
  FamilyPolicy policy;
  Simulation sim;
  DeathVM death;
  TownSnapshot snapshot;
  TimeSkipVM skip;
  RebirthVM rebirth;
  bool reborn = false;
};

// Everything a builder could plausibly touch, beyond stateHash().
uint64_t deepFingerprint(const World& w) {
  uint64_t h = hashWorld(w);
  auto add = [&](uint64_t v) { h = mix64(h ^ v); };
  for (const Person& p : w.people) {
    add(w.contacts(p.id).size());
    add(uint64_t(int64_t(p.uncanny * 1e6)));
    for (const KnownFact& k : p.knowledge) add(uint64_t(k.fact) ^ (uint64_t(k.source) << 40));
    for (PersonId c : w.contacts(p.id)) {
      const Opinion* o = w.opinion(p.id, c);
      add(uint64_t(int64_t(o->affinity * 1e6)) ^ uint64_t(int64_t(o->romance * 1e6)));
    }
  }
  for (const Soul& s : w.souls) {
    add(s.achievements.size());
    add(s.pastLifeFacts.size());
  }
  add(w.records.size());
  add(uint64_t(w.playerActionsUsed));
  add(w.courtships.size());
  return h;
}

std::vector<std::string> allStrings(const HudVM& v) {
  std::vector<std::string> s{v.name, v.stageLabel, v.date, v.weekday, v.timeOfDay, v.townName, v.omenToast.text};
  for (const auto& n : v.needs) s.push_back(n.label);
  for (const auto& n : v.nearby) {
    s.push_back(n.name);
    s.push_back(n.labelText);
    s.push_back(n.echo.text);
  }
  return s;
}

std::vector<std::string> allStrings(const World& w, SoulId soul) {
  std::vector<std::string> s;
  HudInput in;
  for (PersonId id : w.living) in.nearby.push_back(id);
  for (auto& x : allStrings(buildHud(w, soul, in))) s.push_back(x);
  for (const auto& p : buildPeople(w, soul).people) {
    s.push_back(p.name);
    s.push_back(p.labelText);
    s.push_back(p.echo.text);
  }
  const NotebookVM nb = buildNotebook(w, soul);
  for (const auto* list : {&nb.ink, &nb.pencil})
    for (const auto& e : *list) {
      s.push_back(e.text);
      s.push_back(e.stamp);
      s.push_back(e.hint);
      s.push_back(e.learnedDate);
    }
  const PersonId me = w.soul(soul).current;
  if (me != kNone)
    for (PersonId c : w.contacts(me)) {
      const WheelVM wh = buildWheel(w, soul, c);
      for (const auto& t : wh.topics) {
        s.push_back(t.text);
        s.push_back(t.reason);
        s.push_back(t.lead);
      }
      for (const auto& v : wh.verbs) {
        s.push_back(v.label);
        s.push_back(v.reason);
      }
      s.push_back(wh.echo.text);
    }
  const DeathVM d = buildDeath(w, soul);
  for (const auto& x : {d.name, d.cause, d.epitaph, d.runEndTitle, d.runEndText, d.ledger.houseName, d.ledger.houseStage})
    s.push_back(x);
  for (const auto& a : buildAchievements(w, soul).items) {
    s.push_back(a.name);
    s.push_back(a.description);
  }
  const RebirthVM r = buildRebirth(w, soul, expectingMothers(w, kDaysPerYear));
  for (const auto& x : {r.name, r.motherName, r.fatherName, r.houseName, r.gapTitle, r.causalTitle}) s.push_back(x);
  for (const auto& c : r.candidates)
    for (const auto& x : {c.familyName, c.motherName, c.fatherName, c.home, c.tieNote}) s.push_back(x);
  return s;
}

} // namespace

// --- theme, life length, settings -------------------------------------------

TEST_CASE(ui_theme_tokens_match_the_art_direction) {
  CHECK((color::Paper == Rgba{0xF2, 0xF0, 0xEC, 255}));
  CHECK((color::Ink == Rgba{0x1D, 0x1B, 0x18, 255}));
  CHECK(color::Panel.a == 224); // 0.88 opacity
  CHECK((color::InkBlueOnDark == rgb(0x5AA0EA)));
  CHECK((color::OmenViolet == rgb(0x9B7BD8)));
  CHECK(std::string(fontFamily(FontRole::Title)) == "Big Shoulders Display");
  CHECK(std::string(fontFamily(FontRole::Handwriting)) == "Caveat");
  CHECK(std::string(fontFamily(FontRole::Record)) == "IBM Plex Mono");
  CHECK(std::string(fontFamily(FontRole::UI)) == "Inter");
  CHECK(paletteFor(ColorSafePalette::Off).inkBlueOnDark == color::InkBlueOnDark);
  CHECK(contrastRatio(color::PanelText, color::Ink) > 12.0);
}

TEST_CASE(ui_colour_safe_palettes_separate_by_lightness) {
  for (ColorSafePalette v : {ColorSafePalette::Deuteranopia, ColorSafePalette::Protanopia, ColorSafePalette::Tritanopia}) {
    for (bool hc : {false, true}) {
      const Palette p = paletteFor(v, hc);
      const Rgba order[4] = {p.pencilOnDark, p.inkBlueOnDark, p.omenVioletOnDark, p.echoAmber};
      for (int i = 0; i < 4; ++i) CHECK_MSG(contrastRatio(order[i], p.panel) >= 4.5, toString(v));
      for (int i = 1; i < 4; ++i) {
        CHECK_MSG(relativeLuminance(order[i]) > relativeLuminance(order[i - 1]), toString(v));
        CHECK_MSG(contrastRatio(order[i], order[i - 1]) >= 1.2, toString(v));
      }
    }
  }
  const Palette hc = paletteFor(ColorSafePalette::Off, true);
  CHECK(contrastRatio(hc.panelText, hc.panel) >= 15.0);
}

TEST_CASE(ui_life_length_presets_map_to_real_time) {
  LifeLengthSettings s;
  CHECK(presetHours(LifeLengthPreset::Short) == 12.0);
  CHECK(presetHours(LifeLengthPreset::Standard) == 18.0);
  CHECK(presetHours(LifeLengthPreset::Long) == 24.0);
  // A 78-year life in 18 hours: 64800 s over 78 * 364 days.
  CHECK(std::fabs(realSecondsPerSimDay(s) - 64800.0 / (78.0 * 364.0)) < 1e-9);
  CHECK(std::fabs(realSecondsPerSimDay(s) * 78.0 * kDaysPerYear - 18.0 * 3600.0) < 1e-6);
  CHECK(std::fabs(realSecondsPerSimWeek(s) - 7.0 * realSecondsPerSimDay(s)) < 1e-9);
  LifeLengthSettings shortLife{LifeLengthPreset::Short, 78.0, 0.0}, longLife{LifeLengthPreset::Long, 78.0, 0.0};
  CHECK(realSecondsPerSimDay(shortLife) < realSecondsPerSimDay(s));
  CHECK(realSecondsPerSimDay(longLife) > realSecondsPerSimDay(s));
  LifeLengthSettings longer = s;
  longer.expectedLifespanYears = 90.0; // same hours over more years: faster days
  CHECK(realSecondsPerSimDay(longer) < realSecondsPerSimDay(s));
  LifeLengthSettings slice{LifeLengthPreset::Standard, 78.0, 0.75};
  CHECK(std::fabs(hoursPerLife(slice) - 0.75) < 1e-12);
  // Speeds.
  CHECK(simDaysPerRealSecond(s, TimeSpeed::Paused, Activity::Asleep) == 0.0);
  const double normal = simDaysPerRealSecond(s, TimeSpeed::Normal, Activity::Awake);
  CHECK(std::fabs(simDaysPerRealSecond(s, TimeSpeed::Fast, Activity::Awake) - 3.0 * normal) < 1e-12);
  CHECK(std::fabs(simDaysPerRealSecond(s, TimeSpeed::Ultra, Activity::Asleep) - 10.0 * normal) < 1e-12);
  CHECK(std::fabs(simDaysPerRealSecond(s, TimeSpeed::Ultra, Activity::Working) - 10.0 * normal) < 1e-12);
  CHECK(effectiveSpeed(TimeSpeed::Ultra, Activity::Awake) == TimeSpeed::Fast);
  CHECK(speedMultiplier(TimeSpeed::Ultra, Activity::Awake) == 3.0);
}

TEST_CASE(ui_settings_round_trip_and_clamp) {
  AccessibilitySettings a;
  a.textScale = 1.35f;
  a.uiScale = 0.9f;
  a.palette = ColorSafePalette::Tritanopia;
  a.highContrast = true;
  a.reduceMotion = true;
  a.plainNotebookFont = true;
  a.subtitles = false;
  a.holdToToggle = true;
  a.narration = true;
  a.autoPauseOnImportant = false;
  a.flashingOff = true;
  const std::string text = serialise(a);
  CHECK(text.find('\n') == std::string::npos); // one ini line
  CHECK(serialise(a) == text);                  // stable
  AccessibilitySettings b;
  std::string err;
  CHECK_MSG(parse(text, b, &err), err);
  CHECK(a == b);
  CHECK(serialise(b) == text);
  // Defaults round-trip too.
  AccessibilitySettings d, d2;
  CHECK(parse(serialise(d), d2) && d == d2);
  // Clamping and bad input.
  AccessibilitySettings c;
  CHECK(parse("textScale=9;uiScale=0.1;someFutureKey=3", c));
  CHECK(c.textScale == kMaxTextScale && c.uiScale == kMinUiScale);
  CHECK(isValid(c));
  AccessibilitySettings e;
  CHECK(!parse("textScale=abc;highContrast=1", e, &err));
  CHECK(e.textScale == 1.0f && e.highContrast);
  CHECK(!err.empty());
  AccessibilitySettings f;
  f.textScale = 5.0f;
  CHECK(!isValid(f));
  CHECK(clampSettings(f) && f.textScale == kMaxTextScale);
}

TEST_CASE(ui_content_filter_catches_intimacy_not_place_names) {
  CHECK(containsIntimateWording("They had sex"));
  CHECK(containsIntimateWording("A child was CONCEIVED"));
  CHECK(containsIntimateWording("an intimate evening"));
  CHECK(containsIntimateWording("they slept with each other"));
  CHECK(!containsIntimateWording("Moved from Sussex to Essex"));
  CHECK(!containsIntimateWording("Ada Bell is expecting a baby"));
  CHECK(!containsIntimateWording("The town was founded"));
  CHECK(safeText("they made love") != "they made love");
  // Conception facts are shown as outcomes only.
  Simulation sim(SimConfig{}, 2);
  sim.generateTown();
  World& w = sim.world();
  const PersonId a = w.living[0], b = w.living[1];
  const FactId f = w.addFact(FactKind::Conception, 0.25, "raw text with intimate detail", {a, b});
  const std::string shown = displayFactText(w, w.fact(f));
  CHECK(shown == w.person(a).fullName() + " is expecting a baby");
  CHECK(!containsIntimateWording(shown));
}

// --- HUD, people, notebook -----------------------------------------------------

TEST_CASE(ui_hud_reports_the_character_and_needs) {
  SecondLife run(11, 25);
  CHECK(run.reborn);
  HudInput in;
  in.needs.hunger = 0.1f;
  in.needs.fun = 1.7f;
  in.clock.weekday = 1;
  in.clock.minuteOfDay = 7 * 60 + 40;
  in.speed = TimeSpeed::Ultra;
  in.activity = Activity::Awake;
  in.townName = "Halbrook";
  in.hasPendingOmen = true;
  in.pendingOmen = {7, OmenKind::Dream, "You dream of a red door.", false};
  const HudVM h = buildHud(run.w(), run.soul(), in);
  CHECK(h.valid);
  CHECK(h.lifeNumber == 2);
  CHECK(h.age == int(run.w().person(run.me()).ageYears(run.w().today)));
  CHECK(h.needs.size() == 6);
  CHECK(h.needs[0].critical && h.anyNeedCritical);
  CHECK(h.needs[4].value == 1.0f && !h.needs[4].critical);
  CHECK(h.weekday == "Tuesday");
  CHECK(h.timeOfDay == "7:40 AM");
  CHECK(h.speed == TimeSpeed::Fast); // Ultra only while asleep or working
  CHECK(h.townName == "Halbrook");
  CHECK(h.population == run.w().population());
  CHECK(h.date.size() >= 8 && h.date.substr(h.date.size() - 4) == std::to_string(run.w().year()));
  CHECK(h.hasOmenToast && h.omenToast.kindLabel == "Dream");
  CHECK(h.stageLabel == "Adulthood");
}

TEST_CASE(ui_people_are_sorted_labelled_and_echoes_are_player_only) {
  SecondLife run(4, 30);
  CHECK(run.reborn);
  const PeopleVM p = buildPeople(run.w(), run.soul());
  CHECK(p.valid && !p.people.empty());
  for (size_t i = 1; i < p.people.size(); ++i) CHECK(p.people[i - 1].closeness >= p.people[i].closeness);
  const Person& me = run.w().person(run.me());
  int echoes = 0;
  for (const PersonVM& x : p.people) {
    if (x.id == me.mother || x.id == me.father) CHECK(x.label == RelationLabel::Parent);
    if (x.echo.present) {
      ++echoes;
      CHECK(x.echo.bPlayerOnly);
      CHECK(x.echo.text.find("can't know that") != std::string::npos);
    }
    if (x.age < kAdultAge) CHECK(x.romance == 0.0 && x.label != RelationLabel::Crush);
  }
  // Every living descendant of the past self carries an echo note.
  HudInput in;
  for (PersonId id : run.w().living) in.nearby.push_back(id);
  const HudVM h = buildHud(run.w(), run.soul(), in);
  const PersonId past = run.w().soul(run.soul()).incarnations[0];
  const std::string pastName = run.w().person(past).firstName;
  for (const NearbyPersonVM& n : h.nearby)
    if (run.w().isDescendantOf(n.id, past, 8)) {
      CHECK(n.echo.present);
      CHECK(n.echo.text.find(pastName) != std::string::npos);
      CHECK(h.echoNearby);
    }
  (void)echoes;
}

TEST_CASE(ui_notebook_split_matches_player_api) {
  for (uint64_t seed : {3ull, 8ull}) {
    SecondLife run(seed, 30);
    CHECK(run.reborn);
    const NotebookVM nb = buildNotebook(run.w(), run.soul());
    std::multiset<FactId> inkApi, pencilApi, inkVm, pencilVm;
    for (const NotebookEntry& e : run.sim.player().notebook()) (e.ink ? inkApi : pencilApi).insert(e.fact);
    for (const auto& e : nb.ink) {
      inkVm.insert(e.fact);
      CHECK(e.ink && e.bSelectable && !e.stamp.empty());
      CHECK(e.stamp == sourceStamp(e.source));
      const KnownFact* k = run.w().knowledgeOf(run.me(), e.fact);
      CHECK(k && k->source == e.source);
    }
    for (const auto& e : nb.pencil) {
      pencilVm.insert(e.fact);
      CHECK(!e.ink && !e.bSelectable && !e.hint.empty());
      CHECK(!run.w().knows(run.me(), e.fact));
    }
    CHECK(inkApi == inkVm);
    CHECK(pencilApi == pencilVm);
    CHECK(!pencilVm.empty());
    for (size_t i = 1; i < nb.ink.size(); ++i) CHECK(nb.ink[i - 1].learnedOn >= nb.ink[i].learnedOn);
  }
}

TEST_CASE(ui_omens_unlock_capped_birth_choice) {
  Simulation sim(SimConfig{}, 1);
  sim.generateTown();
  IdleAgent agent;
  sim.startRun(&agent);
  std::vector<OmenInput> omens{{1, OmenKind::Dream, "A red door", true},
                               {2, OmenKind::Prophecy, "A stranger says the mill will burn", true},
                               {3, OmenKind::Headline, "STRANGE LIGHTS OVER THE RESERVOIR", false},
                               {4, OmenKind::Sign, "Three crows on the fence", true},
                               {5, OmenKind::Dream, "Your own name on a stone", true}};
  NotebookVM nb = buildNotebook(sim.world(), sim.playerSoul(), omens);
  CHECK(nb.omens.size() == 5);
  CHECK(nb.fulfilledOmens == 4);
  CHECK(nb.birthChoiceCount == 3);
  NotebookOptions opt;
  opt.birthChoiceCap = 2;
  CHECK(buildNotebook(sim.world(), sim.playerSoul(), omens, opt).birthChoiceCount == 2);
  CHECK(buildNotebook(sim.world(), sim.playerSoul(), {omens[2]}).birthChoiceCount == 0);
  CHECK(nb.omens[2].kindLabel == "Headline");
}

// --- the wheel -----------------------------------------------------------------

TEST_CASE(ui_wheel_pencil_is_never_selectable_and_ink_cites_a_source) {
  SecondLife run(9, 30);
  CHECK(run.reborn);
  const World& w = run.w();
  int gatedSeen = 0, inkSeen = 0;
  for (PersonId target : w.living) {
    if (target == run.me()) continue;
    const WheelVM wh = buildWheel(w, run.soul(), target);
    CHECK(wh.valid);
    for (const WheelTopicVM& t : wh.topics) {
      if (t.bGated) {
        ++gatedSeen;
        CHECK(!t.bSelectable);
        CHECK(t.reason == kGatedTopicReason);
        CHECK(!w.knows(run.me(), t.fact));
        CHECK(std::binary_search(w.soul(run.soul()).pastLifeFacts.begin(), w.soul(run.soul()).pastLifeFacts.end(), t.fact));
      } else {
        ++inkSeen;
        CHECK(t.bSelectable);
        const KnownFact* k = w.knowledgeOf(run.me(), t.fact);
        CHECK(k != nullptr);
        CHECK(k && t.source == k->source && t.stamp == sourceStamp(k->source));
      }
    }
    CHECK(int(wh.verbs.size()) <= kVerbCount);
  }
  CHECK(gatedSeen > 0);
  CHECK(inkSeen > 0);
}

TEST_CASE(ui_perform_verb_respects_knowledge_gating) {
  SecondLife run(9, 30);
  CHECK(run.reborn);
  World& w = run.sim.world();
  // Find a person with a gated topic and an ink topic.
  PersonId target = kNone;
  FactId pencil = kNone, ink = kNone;
  for (PersonId id : w.living) {
    if (id == run.me()) continue;
    const WheelVM wh = buildWheel(w, run.soul(), id);
    FactId g = kNone, i = kNone;
    for (const auto& t : wh.topics) {
      if (t.bGated && g == kNone) g = t.fact;
      if (!t.bGated && i == kNone && !w.knows(id, t.fact)) i = t.fact;
    }
    if (g != kNone && i != kNone) {
      target = id;
      pencil = g;
      ink = i;
      break;
    }
  }
  CHECK(target != kNone);
  if (target == kNone) return;
  const int before = run.sim.player().actionsLeft();
  const VerbOutcome refused = performVerb(run.sim, {Verb::Talk, target, pencil});
  CHECK(refused.result == VerbResult::Gated);
  CHECK(refused.message == kGatedTopicReason);
  CHECK(run.sim.player().actionsLeft() == before);
  CHECK(!w.knows(target, pencil) || w.knowledgeOf(target, pencil)->source != KnowledgeSource::Told);
  const VerbOutcome told = performVerb(run.sim, {Verb::Talk, target, ink});
  CHECK(told.ok());
  CHECK(w.knows(target, ink) && w.knowledgeOf(target, ink)->source == KnowledgeSource::Told);
  CHECK(run.sim.player().actionsLeft() == before - 1);
  // A made-up fact id is gated too.
  CHECK(performVerb(run.sim, {Verb::Talk, target, FactId(w.facts.size() + 10)}).result == VerbResult::Gated);
  // Introduce isn't backed by the sim yet and says so.
  CHECK(!performVerb(run.sim, {Verb::Introduce, target, kNone}).ok());
}

TEST_CASE(ui_no_romance_verbs_with_minors_or_kin) {
  // As a child: nobody is flirtable.
  {
    SecondLife run(5, 10);
    CHECK(run.reborn);
    for (PersonId id : run.w().living) {
      if (id == run.me()) continue;
      for (const auto& v : buildWheel(run.w(), run.soul(), id).verbs) CHECK(v.verb != Verb::Flirt);
    }
    PersonId adult = kNone;
    for (PersonId id : run.w().living)
      if (id != run.me() && run.w().person(id).ageYears(run.w().today) > 25) adult = id;
    CHECK(performVerb(run.sim, {Verb::Flirt, adult, kNone}).result == VerbResult::NotAvailable);
  }
  // As an adult: never minors, never close kin.
  {
    SecondLife run(5, 30);
    CHECK(run.reborn);
    const World& w = run.w();
    int flirtable = 0;
    for (PersonId id : w.living) {
      if (id == run.me()) continue;
      const bool off = w.person(id).ageYears(w.today) < 18.0 || w.person(run.me()).ageYears(w.today) < 18.0 ||
                       w.closeKin(run.me(), id);
      bool hasFlirt = false;
      for (const auto& v : buildWheel(w, run.soul(), id).verbs) hasFlirt = hasFlirt || v.verb == Verb::Flirt;
      if (off) CHECK(!hasFlirt);
      flirtable += hasFlirt ? 1 : 0;
    }
    CHECK(flirtable > 0);
  }
}

// --- read-only guarantee ---------------------------------------------------------

TEST_CASE(ui_builders_do_not_change_the_world) {
  SecondLife run(6, 30);
  CHECK(run.reborn);
  const World& w = run.w();
  const uint64_t hash = run.sim.stateHash();
  const uint64_t deep = deepFingerprint(w);
  const size_t facts = w.facts.size();
  for (int i = 0; i < 2; ++i) {
    (void)allStrings(w, run.soul());
    (void)buildTimeSkip(run.snapshot, w, run.soul());
    (void)captureTownSnapshot(w, run.soul());
    std::vector<OmenInput> omens{{1, OmenKind::Sign, "x", true}};
    (void)buildNotebook(w, run.soul(), omens);
  }
  CHECK(run.sim.stateHash() == hash);
  CHECK(deepFingerprint(w) == deep);
  CHECK(w.facts.size() == facts);
  // And a built VM is a pure function of the state: building twice is identical.
  const NotebookVM a = buildNotebook(w, run.soul()), b = buildNotebook(w, run.soul());
  CHECK(a.ink.size() == b.ink.size() && a.pencil.size() == b.pencil.size());
  for (size_t i = 0; i < a.pencil.size() && i < b.pencil.size(); ++i) CHECK(a.pencil[i].fact == b.pencil[i].fact);
}

// --- death, time-skip, rebirth ------------------------------------------------------

TEST_CASE(ui_death_screen_reads_the_legacy) {
  SecondLife run(12, 0);
  const DeathVM& d = run.death;
  CHECK(d.valid);
  CHECK(d.lifeNumber == 1);
  CHECK(d.deathYear >= d.birthYear);
  CHECK(!d.cause.empty());
  CHECK(d.ledger.childrenAlive <= d.ledger.childrenTotal);
  const Soul& s = run.w().soul(run.soul());
  for (const std::string& a : d.ledger.achievementsThisLife) CHECK(s.hasAchievement(a));
  CHECK(!d.bRunEnded);
  // A headstone's epitaph line is shown when there is one.
  const Person& dead = run.w().person(d.person);
  if (dead.headstone != kNone) CHECK(d.ledger.hasHeadstone);
}

TEST_CASE(ui_time_skip_is_capped_and_counts_the_gap) {
  for (uint64_t seed : {2ull, 7ull, 13ull}) {
    SecondLife run(seed, 0);
    CHECK(run.reborn);
    const TimeSkipVM& t = run.skip;
    CHECK(t.valid);
    CHECK(int(t.buildingChanges.size()) <= kMaxBuildingChanges);
    CHECK(int(t.peopleYouKnew.size()) <= kMaxPeopleYouKnew);
    CHECK(int(t.headlines.size()) <= kMaxHeadlines);
    CHECK(t.gapYears == run.w().soul(run.soul()).lastGapYears);
    CHECK(t.gapYears >= 2 || !run.rebirth.causalRuleId.empty());
    CHECK(t.endYear - t.startYear >= t.gapYears);
    CHECK(t.populationAfter == run.w().population());
    CHECK(t.culture.size() == 5);
    if (t.gapYears >= 2) CHECK(t.birthsInGap > 0 && t.deathsInGap > 0);
    for (size_t i = 1; i < t.buildingChanges.size(); ++i)
      CHECK(t.buildingChanges[i - 1].significance >= t.buildingChanges[i].significance);
    for (const auto& h : t.headlines) {
      CHECK(h.year >= t.startYear && h.year <= t.endYear);
      CHECK(run.w().fact(h.fact).kind != FactKind::Conception);
    }
    // With a low bar many people qualify; the list still stops at eight.
    const TownSnapshot wide = captureTownSnapshot(run.w(), run.soul(), 0.0);
    const TimeSkipVM t2 = buildTimeSkip(wide, run.w(), run.soul());
    if (wide.known.size() >= size_t(kMaxPeopleYouKnew)) CHECK(int(t2.peopleYouKnew.size()) == kMaxPeopleYouKnew);
    // Births in the gap match the sim's own counters.
    int births = 0;
    for (size_t i = run.snapshot.historyCount; i < run.w().history.size(); ++i) births += run.w().history[i].counters.births;
    births += run.w().thisYear.births - run.snapshot.thisYear.births;
    CHECK(t.birthsInGap == births);
  }
}

TEST_CASE(ui_rebirth_card_and_causal_loop_title) {
  SecondLife run(10, 0);
  CHECK(run.reborn);
  const RebirthVM& r = run.rebirth;
  CHECK(r.valid);
  CHECK(r.lifeNumber == 2);
  CHECK(!r.name.empty() && !r.motherName.empty());
  CHECK(r.gapTitle == std::to_string(r.gapYears) + " years later");
  CHECK(!r.bCausalLoop);

  // Your Own Father: die while your child is due in 40 days.
  Simulation sim(SimConfig{}, 21);
  sim.generateTown();
  IdleAgent agent;
  sim.startRun(&agent);
  World& w = sim.world();
  Person& me = sim.player().self();
  me.sex = Sex::Male;
  me.birthDay = w.today - yearsToDays(28);
  PersonId mother = kNone;
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    const double a = p.ageYears(w.today);
    if (p.sex == Sex::Female && p.partner == kNone && a >= 20 && a <= 38 && p.soul == kNone && p.pregnancyDue == kNone)
      mother = id;
  }
  CHECK(mother != kNone);
  if (mother == kNone) return;
  me.partner = mother;
  w.person(mother).partner = me.id;
  w.person(mother).pregnancyDue = w.today + 40;
  w.person(mother).pregnancyFather = me.id;
  // Birth choice candidates are listed before the sim resolves the rebirth.
  const std::vector<PersonId> expecting = expectingMothers(w, kDaysPerYear);
  CHECK(std::find(expecting.begin(), expecting.end(), mother) != expecting.end());
  for (size_t i = 1; i < expecting.size(); ++i)
    CHECK(w.person(expecting[i - 1]).pregnancyDue <= w.person(expecting[i]).pregnancyDue);
  sim.player().die("Fell from the mill roof", false);
  const BirthCandidateVM c = buildBirthCandidate(w, sim.playerSoul(), mother);
  CHECK(c.bTiedToPastLife); // the father is the past self
  CHECK(!c.tieNote.empty());
  CHECK(!c.familyName.empty());
  CHECK(sim.resolveAfterlife());
  const RebirthVM loop = buildRebirth(w, sim.playerSoul(), expecting);
  CHECK(loop.bCausalLoop);
  CHECK(loop.causalRuleId == "own_father");
  CHECK(loop.causalTitle == "Your Own Father");
  CHECK(loop.gapTitle == "Your Own Father");
  CHECK(loop.bHasChoice == (loop.candidates.size() >= 2));
}

// --- achievements ----------------------------------------------------------------------

TEST_CASE(ui_achievement_catalog_covers_every_sim_achievement) {
  // Every literal the sim passes to grant(), read from the sim's sources.
  std::vector<std::string> granted;
  for (const char* file : {"Afterlife.cpp", "Fate.cpp", "Legacy.cpp", "Simulation.cpp", "Social.cpp", "Town.cpp",
                           "Life.cpp", "World.cpp"}) {
    std::ifstream in(std::string(IH_REPO_DIR) + "/Sim/Private/" + file);
    CHECK_MSG(in.good(), file);
    std::stringstream ss;
    ss << in.rdbuf();
    const std::string src = ss.str();
    size_t pos = 0;
    while ((pos = src.find("grant(w,", pos)) != std::string::npos) {
      const size_t end = src.find(')', pos);
      const size_t q1 = src.find('"', pos);
      if (q1 != std::string::npos && q1 < end) {
        const size_t q2 = src.find('"', q1 + 1);
        granted.push_back(src.substr(q1 + 1, q2 - q1 - 1));
      }
      pos += 8;
    }
  }
  CHECK(granted.size() >= 10);
  for (const CausalRuleDef& r : SimConfig{}.reincarnation.causalRules) granted.push_back(r.achievement);
  for (const std::string& g : granted) CHECK_MSG(findAchievement(g) != nullptr, g);
  // The bible's list.
  for (const char* id : {"Extinction", "Your Own Father", "Your Own Heir", "Your Own Grandchild", "Dead Letter",
                         "Haunting", "Here Lies Me", "Wrong About Me", "Old Soul", "Home Again", "Unmarked", "Dynasty",
                         "Legend", "Ghost Town", "Ordinary Life", "Your Own Mother"})
    CHECK_MSG(findAchievement(id) != nullptr, id);
  for (const AchievementDef& d : achievementCatalog()) {
    CHECK(!containsIntimateWording(d.description));
    if (d.category == AchievementCategory::CausalLoop) CHECK(d.bHiddenUntilEarned);
  }
  // Merged with a soul: unearned loops are hidden, earned ones are shown.
  Simulation sim(SimConfig{}, 1);
  sim.generateTown();
  IdleAgent agent;
  sim.startRun(&agent);
  sim.world().soul(sim.playerSoul()).achievements.push_back("Your Own Mother");
  const AchievementsVM vm = buildAchievements(sim.world(), sim.playerSoul());
  CHECK(vm.total == int(achievementCatalog().size()));
  for (const AchievementVM& a : vm.items) {
    if (a.id == "Your Own Mother") CHECK(a.earned && !a.hidden && a.name == "Your Own Mother");
    if (a.id == "Your Own Father") CHECK(!a.earned && a.hidden && a.name == "???");
    if (a.id == "Here Lies Me") CHECK(!a.hidden);
  }
  CHECK(vm.earned >= 1);
}

// --- the content rule, over whole lives ---------------------------------------------------

TEST_CASE(ui_no_intimate_wording_anywhere_over_several_lives) {
  for (const char* policyName : {"mixed", "ownfather"}) {
    Simulation sim(SimConfig{}, 1);
    sim.generateTown();
    std::unique_ptr<PlayerAgent> policy = makePolicy(policyName);
    sim.startRun(policy.get());
    int lives = 0, checked = 0, conceptionFacts = 0;
    while (lives < 3 && sim.state() != RunState::Ended) {
      int week = 0;
      while (sim.state() == RunState::Alive) {
        sim.step();
        if (++week % (kWeeksPerYear * 4) == 0 && sim.state() == RunState::Alive) {
          for (const std::string& s : allStrings(sim.world(), sim.playerSoul())) {
            CHECK_MSG(!containsIntimateWording(s), s);
            CHECK_MSG(s.find("expecting a child with") == std::string::npos, s);
            ++checked;
          }
        }
      }
      for (const std::string& s : allStrings(sim.world(), sim.playerSoul())) CHECK_MSG(!containsIntimateWording(s), s);
      const TownSnapshot snap = captureTownSnapshot(sim.world(), sim.playerSoul());
      if (!sim.resolveAfterlife()) break;
      const TimeSkipVM t = buildTimeSkip(snap, sim.world(), sim.playerSoul());
      for (const auto& h : t.headlines) CHECK_MSG(!containsIntimateWording(h.text), h.text);
      for (const auto& b : t.buildingChanges) CHECK(!containsIntimateWording(b.text));
      for (const auto& p : t.peopleYouKnew) CHECK(!containsIntimateWording(p.line));
      ++lives;
    }
    for (const Fact& f : sim.world().facts) conceptionFacts += f.kind == FactKind::Conception ? 1 : 0;
    CHECK(checked > 1000);
    CHECK(conceptionFacts > 0); // the run did produce raw conception facts to neutralise
  }
}

