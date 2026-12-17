// Tests for the UI presentation core (Libs/UI). Built by Libs/UI/CMakeLists.txt
// as its_history_ui_tests and run by ctest. Not part of any Unreal module.

#include "ItsHistory/Simulation.h"
#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/LifeLength.h"
#include "ItsHistoryUI/Settings.h"
#include "ItsHistoryUI/Theme.h"
#include "ItsHistoryUI/ViewModels.h"
#include "Policies.h"
#include "Systems.h"
#include "UICommon.h"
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
  explicit SecondLife(uint64_t runSeed, int yearsIntoLife = 20, const SimConfig& cfg = SimConfig{})
      : sim(cfg, runSeed), seed(runSeed) {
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
  // Reborn, with a living body `yearsIntoLife` years on.
  bool alive() const { return reborn && me() != kNone && w().person(me()).alive(); }
  FamilyPolicy policy;
  Simulation sim;
  uint64_t seed = 0;
  DeathVM death;
  TownSnapshot snapshot;
  TimeSkipVM skip;
  RebirthVM rebirth;
  bool reborn = false;
};

// The first run from `seed` up (at most 40 seeds) whose player is reborn and
// still alive `yearsIntoLife` years later. Sim changes reshuffle every seed,
// so tests search instead of hard-coding one that happens to work today.
std::unique_ptr<SecondLife> livingSecondLife(uint64_t seed, int yearsIntoLife = 20, const SimConfig& cfg = SimConfig{}) {
  for (uint64_t s = seed; s < seed + 40; ++s) {
    std::unique_ptr<SecondLife> run(new SecondLife(s, yearsIntoLife, cfg));
    if (run->alive()) return run;
  }
  return nullptr;
}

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
  std::vector<std::string> s{v.name,          v.stageLabel,       v.date,           v.yearLabel,
                             v.weekday,       v.timeOfDay,        v.townName,       v.omenToast.title,
                             v.omenToast.text, v.omenToast.hint,  v.omens.place};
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
  // Every omen toast this soul could be shown.
  for (const Fact& f : w.facts)
    if (f.kind == FactKind::Omen && f.causedBySoul == soul) {
      const OmenToastVM t = buildOmenToast(w, soul, f.id);
      for (const auto& x : {t.title, t.text, t.hint}) s.push_back(x);
    }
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
  for (const auto& o : nb.omens) {
    s.push_back(o.text);
    s.push_back(o.hint);
  }
  const PersonId me = w.soul(soul).current;
  if (me != kNone)
    for (PersonId c : w.contacts(me)) {
      const WheelVM wh = buildWheel(w, soul, c);
      for (int page = 0; page < wh.topicPageCount; ++page)
        for (const auto& t : (page == 0 ? wh : buildWheel(w, soul, c, page)).topics) {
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
  for (const auto& x : {d.name, d.cause, d.epitaph, d.runEndTitle, d.runEndText, d.ledger.houseName, d.ledger.houseStage,
                        d.birthYearLabel, d.deathYearLabel, d.deathKindLabel, d.killedByName, d.careNote, d.epilogueText})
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
  const SimConfig cfg;
  LifeLengthSettings s;
  CHECK(std::string(presetName(LifeLengthPreset::Brisk)) == "Brisk");
  CHECK(std::string(presetName(LifeLengthPreset::Unhurried)) == "Unhurried");
  CHECK(std::fabs(presetHours(cfg, LifeLengthPreset::Brisk) - 12.0) < 1e-9);
  CHECK(std::fabs(presetHours(cfg, LifeLengthPreset::Standard) - 18.0) < 1e-9);
  CHECK(std::fabs(presetHours(cfg, LifeLengthPreset::Unhurried) - 24.0) < 1e-9);
  CHECK(defaultPreset(cfg) == LifeLengthPreset::Standard);
  // The sim's own conversion, exactly: an 80-year reference life in 18 hours.
  CHECK(realSecondsPerSimDay(cfg, s) == ih::realSecondsPerSimDay(cfg, "Standard"));
  CHECK(std::fabs(realSecondsPerSimDay(cfg, s) * cfg.pacing.referenceLifeYears * kDaysPerYear - 18.0 * 3600.0) < 1e-6);
  CHECK(std::fabs(realSecondsPerSimWeek(cfg, s) - 7.0 * realSecondsPerSimDay(cfg, s)) < 1e-9);
  const LifeLengthSettings brisk{LifeLengthPreset::Brisk, 0.0}, unhurried{LifeLengthPreset::Unhurried, 0.0};
  CHECK(realSecondsPerSimDay(cfg, brisk) < realSecondsPerSimDay(cfg, s));
  CHECK(realSecondsPerSimDay(cfg, unhurried) > realSecondsPerSimDay(cfg, s));
  const LifeLengthSettings slice{LifeLengthPreset::Standard, 0.75};
  CHECK(std::fabs(hoursPerLife(cfg, slice) - 0.75) < 1e-12);
  CHECK(std::fabs(realSecondsPerSimDay(cfg, slice) * cfg.pacing.referenceLifeYears * kDaysPerYear - 0.75 * 3600.0) < 1e-6);
  LifeLengthPreset p = LifeLengthPreset::Brisk;
  CHECK(presetFromName("Unhurried", p) && p == LifeLengthPreset::Unhurried);
  CHECK(!presetFromName("Long", p));
  // Speeds.
  CHECK(simDaysPerRealSecond(cfg, s, TimeSpeed::Paused, Activity::Asleep) == 0.0);
  const double normal = simDaysPerRealSecond(cfg, s, TimeSpeed::Normal, Activity::Awake);
  CHECK(std::fabs(simDaysPerRealSecond(cfg, s, TimeSpeed::Fast, Activity::Awake) - 3.0 * normal) < 1e-12);
  CHECK(std::fabs(simDaysPerRealSecond(cfg, s, TimeSpeed::Ultra, Activity::Asleep) - 10.0 * normal) < 1e-12);
  CHECK(std::fabs(simDaysPerRealSecond(cfg, s, TimeSpeed::Ultra, Activity::Working) - 10.0 * normal) < 1e-12);
  CHECK(effectiveSpeed(TimeSpeed::Ultra, Activity::Awake) == TimeSpeed::Fast);
  CHECK(speedMultiplier(TimeSpeed::Ultra, Activity::Awake) == 3.0);
}

TEST_CASE(ui_life_length_presets_come_from_the_sim_config) {
  // A designer's JSON is the source of truth: hours, reference life and default.
  SimConfig cfg;
  std::string err;
  CHECK_MSG(applyConfigJson(R"({"pacing": {"referenceLifeYears": 70, "defaultPreset": "Brisk",
      "presets": [{"name": "Brisk", "realHoursPerLife": 6}, {"name": "Standard", "realHoursPerLife": 15},
                  {"name": "Unhurried", "realHoursPerLife": 30}]}})",
                            cfg, err),
            err);
  const std::vector<LifePresetVM> rows = lifePresets(cfg);
  CHECK(rows.size() == size_t(kLifeLengthPresetCount));
  const double hours[3] = {6.0, 15.0, 30.0};
  for (size_t i = 0; i < rows.size(); ++i) {
    CHECK(rows[i].preset == LifeLengthPreset(i));
    CHECK(rows[i].name == cfg.pacing.presets[i].name);
    CHECK(std::fabs(rows[i].hoursPerLife - hours[i]) < 1e-9);
    CHECK(rows[i].inConfig);
    CHECK(rows[i].isDefault == (i == 0));
    const LifeLengthSettings s{rows[i].preset, 0.0};
    CHECK(realSecondsPerSimDay(cfg, s) == ih::realSecondsPerSimDay(cfg, rows[i].name));
  }
  CHECK(rows[1].hoursText == "About 15 hours a life");
  CHECK(defaultPreset(cfg) == LifeLengthPreset::Brisk);
  // A preset missing from the config falls back to the default's hours, as the sim does.
  SimConfig two;
  two.pacing.presets = {{"Standard", 20.0}};
  const std::vector<LifePresetVM> r2 = lifePresets(two);
  CHECK(!r2[0].inConfig && std::fabs(r2[0].hoursPerLife - 20.0) < 1e-9);
  CHECK(r2[0].isDefault == false && r2[1].isDefault);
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
  auto lifeOwner = livingSecondLife(11, 25);
  CHECK(lifeOwner != nullptr);
  if (!lifeOwner) return;
  SecondLife& run = *lifeOwner;
  HudInput in;
  in.needs.hunger = 0.1f;
  in.needs.fun = 1.7f;
  in.clock.weekday = 1;
  in.clock.minuteOfDay = 7 * 60 + 40;
  in.speed = TimeSpeed::Ultra;
  in.activity = Activity::Awake;
  in.townName = "Halbrook";
  // The toast comes from this life's newest omen fact.
  for (const Fact& f : run.w().facts)
    if (f.kind == FactKind::Omen && f.causedBySoul == run.soul()) in.omenFact = f.id;
  CHECK(in.omenFact != kNone);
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
  // The town's own calendar: "Mar, Year 34".
  CHECK(h.yearLabel == run.w().yearLabel());
  CHECK(h.yearLabel.compare(0, run.w().cfg.town.yearPrefix.size(), run.w().cfg.town.yearPrefix) == 0);
  CHECK(h.date.size() > h.yearLabel.size() && h.date.substr(h.date.size() - h.yearLabel.size()) == h.yearLabel);
  CHECK(h.hasOmenToast && !h.omenToast.title.empty() && !h.omenToast.text.empty());
  CHECK(h.omenToast.hint.find("Almanac") != std::string::npos);
  // The birth-choice meter is the soul's own: met of dealt.
  const Soul& soul = run.w().soul(run.soul());
  int met = 0;
  for (const OmenState& o : soul.omens) met += o.met ? 1 : 0;
  CHECK(h.omens.met == met && h.omens.total == int(soul.omens.size()));
  CHECK(h.omens.bBirthChoiceUnlocked == soul.rebirthChoiceUnlocked);
  // Any other fact is no toast.
  in.omenFact = 0;
  CHECK(!buildHud(run.w(), run.soul(), in).hasOmenToast);
  CHECK(h.stageLabel == "Adulthood");
}

TEST_CASE(ui_people_are_sorted_labelled_and_echoes_are_player_only) {
  auto lifeOwner = livingSecondLife(4, 30);
  CHECK(lifeOwner != nullptr);
  if (!lifeOwner) return;
  SecondLife& run = *lifeOwner;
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
    if (x.age < run.w().cfg.population.adultAge) CHECK(x.romance == 0.0 && x.label != RelationLabel::Crush);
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
    auto lifeOwner = livingSecondLife(seed, 30);
    CHECK(lifeOwner != nullptr);
    if (!lifeOwner) continue;
    SecondLife& run = *lifeOwner;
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

TEST_CASE(ui_omens_match_the_soul_and_the_almanac) {
  // One omen that the test can make come true, as the sim's own test does.
  SimConfig cfg;
  cfg.rebirthChoice.omensPerLife = 2;
  cfg.rebirthChoice.omenPool = {{"vows", "married", 0, "Take vows before the whole town."},
                                {"old_bones", "age", 80, "See eighty winters."}};
  Simulation sim(cfg, 44);
  sim.generateTown();
  IdleAgent agent;
  sim.startRun(&agent);
  World& w = sim.world();
  const SoulId soul = sim.playerSoul();
  const Soul& s = w.soul(soul);
  CHECK(s.omens.size() == 2);
  NotebookVM nb = buildNotebook(w, soul);
  CHECK(nb.omens.size() == s.omens.size());
  for (size_t i = 0; i < nb.omens.size() && i < s.omens.size(); ++i) {
    const OmenDef& d = cfg.rebirthChoice.omenPool[size_t(s.omens[i].def)];
    CHECK(nb.omens[i].def == s.omens[i].def);
    CHECK(nb.omens[i].id == d.id && nb.omens[i].kind == d.kind && nb.omens[i].text == d.text);
    CHECK(nb.omens[i].fulfilled == s.omens[i].met);
    CHECK(!nb.omens[i].bReadInAlmanac);
    CHECK(nb.omens[i].hint == almanacHint());
    // The Almanac record lists the same sign, and its fact names it.
    CHECK(w.records[size_t(s.almanac)].text.find(d.text) != std::string::npos);
    CHECK(nb.omens[i].almanacFact != kNone && w.fact(nb.omens[i].almanacFact).text.find(d.text) != std::string::npos);
  }
  CHECK(nb.omenMeter.enabled && nb.omenMeter.met == 0 && nb.omenMeter.total == 2);
  CHECK(nb.omenMeter.almanac == s.almanac);
  CHECK(nb.omenMeter.birthChoices == cfg.rebirthChoice.choices);
  CHECK(!nb.omenMeter.bBirthChoiceUnlocked);
  // Reading the Almanac at the town hall inks them.
  CHECK(sim.player().readRecord(s.almanac));
  nb = buildNotebook(w, soul);
  for (const OmenVM& o : nb.omens) CHECK(o.bReadInAlmanac && o.hint == almanacReadHint());
  // One sign comes to pass: the meter follows the soul.
  sim.player().self().married = true;
  sim.step();
  nb = buildNotebook(w, soul);
  int met = 0;
  for (size_t i = 0; i < s.omens.size(); ++i) {
    met += s.omens[i].met ? 1 : 0;
    CHECK(nb.omens[i].fulfilled == s.omens[i].met);
  }
  CHECK(met == 1);
  CHECK(nb.omenMeter.met == 1 && nb.omenMeter.total == 2 && !nb.omenMeter.bBirthChoiceUnlocked);
  // The newest omen fact is the "came to pass" toast.
  FactId newest = kNone;
  for (const Fact& f : w.facts)
    if (f.kind == FactKind::Omen) newest = f.id;
  const OmenToastVM t = buildOmenToast(w, soul, newest);
  CHECK(t.news == OmenNews::CameToPass && t.text == "Take vows before the whole town.");
  // Both met: the choice is unlocked, from the soul.
  sim.player().self().birthDay = w.today - yearsToDays(81);
  sim.step();
  nb = buildNotebook(w, soul);
  CHECK(s.rebirthChoiceUnlocked);
  CHECK(nb.omenMeter.met == 2 && nb.omenMeter.bBirthChoiceUnlocked);
  newest = kNone;
  for (const Fact& f : w.facts)
    if (f.kind == FactKind::Omen) newest = f.id;
  CHECK(buildOmenToast(w, soul, newest).news == OmenNews::AllMet);
  // Disabled in data: no omens, no meter.
  SimConfig off;
  off.rebirthChoice.enabled = false;
  Simulation quiet(off, 44);
  quiet.generateTown();
  IdleAgent a2;
  quiet.startRun(&a2);
  const NotebookVM none = buildNotebook(quiet.world(), quiet.playerSoul());
  CHECK(none.omens.empty() && !none.omenMeter.enabled);
}

TEST_CASE(ui_omen_text_parser_matches_the_sims_omens) {
  // The UE contract path rebuilds omens from fact and record text; this keeps
  // that reading honest against real runs (and fails if the sim's wording moves).
  for (const char* policyName : {"family", "mixed"}) {
    for (uint64_t seed : {1ull, 2ull, 3ull}) {
      Simulation sim(SimConfig{}, seed);
      sim.generateTown();
      std::unique_ptr<PlayerAgent> policy = makePolicy(policyName);
      sim.startRun(policy.get());
      for (int lives = 0; lives < 2 && sim.state() != RunState::Ended; ++lives) {
        const World& w = sim.world();
        const Soul& s = w.soul(sim.playerSoul());
        // The Almanac's lines are this life's omens, in order.
        const std::vector<std::string> signs = almanacSigns(w.records[size_t(s.almanac)].text);
        CHECK(signs.size() == s.omens.size());
        for (size_t i = 0; i < signs.size() && i < s.omens.size(); ++i)
          CHECK(signs[i] == w.cfg.rebirthChoice.omenPool[size_t(s.omens[i].def)].text);
        while (sim.state() == RunState::Alive) sim.step();
        // Every omen fact is recognised; "came to pass" names a dealt omen.
        int cameToPass = 0, allMet = 0;
        for (const Fact& f : w.facts) {
          if (f.kind != FactKind::Omen) continue;
          std::string sign;
          const OmenNews n = classifyOmenFact(f.text, &sign);
          CHECK_MSG(n != OmenNews::None, f.text);
          if (n == OmenNews::Dealt || n == OmenNews::CameToPass) CHECK(!sign.empty());
          if (n == OmenNews::CameToPass && f.day >= w.person(s.incarnations.back()).birthDay) ++cameToPass;
          if (n == OmenNews::AllMet && f.day >= w.person(s.incarnations.back()).birthDay) ++allMet;
        }
        int met = 0;
        for (const OmenState& o : s.omens) met += o.met ? 1 : 0;
        CHECK(cameToPass == met);
        CHECK(allMet == (met == int(s.omens.size()) && met > 0 ? 1 : 0));
        if (!sim.resolveAfterlife()) break;
      }
    }
  }
  CHECK(classifyOmenFact("Ann Bell died (Influenza) at 70") == OmenNews::None);
  CHECK(almanacSigns("THE ALMANAC, Year 3\nSigns:\n- One\n- Two\nShould every sign").size() == 2);
}

// --- the wheel -----------------------------------------------------------------

TEST_CASE(ui_wheel_pencil_is_never_selectable_and_ink_cites_a_source) {
  auto lifeOwner = livingSecondLife(9, 30);
  CHECK(lifeOwner != nullptr);
  if (!lifeOwner) return;
  SecondLife& run = *lifeOwner;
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
        CHECK(t.reason == gatedTopicReason());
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
  // A run where someone has both a gated topic and an ink topic they don't know yet.
  std::unique_ptr<SecondLife> lifeOwner;
  PersonId target = kNone;
  FactId pencil = kNone, ink = kNone;
  for (uint64_t seed = 9; seed < 49 && target == kNone; ++seed) {
    lifeOwner = livingSecondLife(seed, 30);
    if (!lifeOwner) break;
    seed = lifeOwner->seed;
    const World& sw = lifeOwner->w();
    for (PersonId id : sw.living) {
      if (id == lifeOwner->me()) continue;
      const WheelVM wh = buildWheel(sw, lifeOwner->soul(), id);
      FactId g = kNone, i = kNone;
      for (const auto& t : wh.topics) {
        // A gated topic they weren't already told (the refusal must be what keeps it from them).
        const bool toldAlready = sw.knows(id, t.fact) && sw.knowledgeOf(id, t.fact)->source == KnowledgeSource::Told;
        if (t.bGated && g == kNone && !toldAlready) g = t.fact;
        if (!t.bGated && i == kNone && !sw.knows(id, t.fact)) i = t.fact;
      }
      if (g != kNone && i != kNone) {
        target = id;
        pencil = g;
        ink = i;
        break;
      }
    }
  }
  CHECK(target != kNone);
  if (target == kNone) return;
  SecondLife& run = *lifeOwner;
  World& w = run.sim.world();
  const int before = run.sim.player().actionsLeft();
  const VerbOutcome refused = performVerb(run.sim, {Verb::Talk, target, pencil});
  CHECK(refused.result == VerbResult::Gated);
  CHECK(refused.message == gatedTopicReason());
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
    auto lifeOwner = livingSecondLife(5, 10);
    CHECK(lifeOwner != nullptr);
    if (!lifeOwner) return;
    SecondLife& run = *lifeOwner;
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
    auto lifeOwner = livingSecondLife(5, 30);
    CHECK(lifeOwner != nullptr);
    if (!lifeOwner) return;
    SecondLife& run = *lifeOwner;
    const World& w = run.w();
    int flirtable = 0;
    for (PersonId id : w.living) {
      if (id == run.me()) continue;
      const double adult = double(w.cfg.population.adultAge);
      const bool off = w.person(id).ageYears(w.today) < adult || w.person(run.me()).ageYears(w.today) < adult ||
                       w.closeKin(run.me(), id);
      bool hasFlirt = false;
      for (const auto& v : buildWheel(w, run.soul(), id).verbs) hasFlirt = hasFlirt || v.verb == Verb::Flirt;
      if (off) CHECK(!hasFlirt);
      flirtable += hasFlirt ? 1 : 0;
    }
    CHECK(flirtable > 0);
  }
}

TEST_CASE(ui_adult_age_comes_from_the_sim_config) {
  // Raise the sim's adulthood age: a 19-year-old is a minor for the UI too.
  SimConfig cfg;
  cfg.population.adultAge = 21;
  Simulation sim(cfg, 4);
  sim.generateTown();
  IdleAgent agent;
  sim.startRun(&agent);
  World& w = sim.world();
  const PersonId me = sim.player().self().id;
  w.person(me).birthDay = w.today - yearsToDays(30);
  PersonId other = kNone;
  for (PersonId id : w.living)
    if (id != me && !w.closeKin(me, id) && w.person(id).partner == kNone) {
      other = id;
      break;
    }
  CHECK(other != kNone);
  if (other == kNone) return;
  auto hasFlirt = [&]() {
    bool f = false;
    for (const auto& v : buildWheel(w, sim.playerSoul(), other).verbs) f = f || v.verb == Verb::Flirt;
    return f;
  };
  auto romanceShown = [&]() {
    for (const PersonVM& x : buildPeople(w, sim.playerSoul()).people)
      if (x.id == other) return x.romance;
    return 0.0;
  };
  w.person(other).birthDay = w.today - yearsToDays(19) - 10;
  CHECK(detail::isMinor(w, w.person(other)));
  CHECK(!hasFlirt());
  w.touch(me, other).romance = 0.8;
  w.touch(me, other).familiarity = 0.8;
  CHECK(romanceShown() == 0.0);
  w.person(other).birthDay = w.today - yearsToDays(25);
  CHECK(!detail::isMinor(w, w.person(other)));
  CHECK(hasFlirt());
  CHECK(romanceShown() > 0.0);
}

// --- topic paging and gossip ------------------------------------------------------

TEST_CASE(ui_wheel_topics_are_paged_eight_ink_and_two_gated) {
  auto lifeOwner = livingSecondLife(9, 30);
  CHECK(lifeOwner != nullptr);
  if (!lifeOwner) return;
  SecondLife& run = *lifeOwner;
  const World& w = run.w();
  int multiPage = 0;
  for (PersonId target : w.living) {
    if (target == run.me()) continue;
    const WheelVM first = buildWheel(w, run.soul(), target);
    CHECK(first.topicPage == 0);
    CHECK(first.topicPageCount >= 1);
    CHECK(first.inkTopicTotal <= kMaxInkTopics && first.gatedTopicTotal <= kMaxGatedTopics);
    if (first.topicPageCount > 1) ++multiPage;
    std::set<FactId> seen;
    int ink = 0, gated = 0;
    for (int page = 0; page < first.topicPageCount; ++page) {
      const WheelVM wh = page == 0 ? first : buildWheel(w, run.soul(), target, page);
      CHECK(wh.topicPage == page && wh.topicPageCount == first.topicPageCount);
      CHECK(int(wh.topics.size()) <= kMaxTopicsPerPage);
      int pageInk = 0, pageGated = 0;
      bool gatedStarted = false;
      for (const WheelTopicVM& t : wh.topics) {
        CHECK(seen.insert(t.fact).second); // no topic on two pages
        if (t.bGated) {
          ++pageGated;
          gatedStarted = true;
        } else {
          ++pageInk;
          CHECK(!gatedStarted); // ink first on every page
        }
      }
      CHECK(pageInk <= kInkTopicsPerPage && pageGated <= kGatedTopicsPerPage);
      ink += pageInk;
      gated += pageGated;
      // The verbs don't depend on the page.
      CHECK(wh.verbs.size() == first.verbs.size());
    }
    CHECK(ink == first.inkTopicTotal && gated == first.gatedTopicTotal);
    // Out-of-range pages clamp to the last one.
    CHECK(buildWheel(w, run.soul(), target, 99).topicPage == first.topicPageCount - 1);
    CHECK(buildWheel(w, run.soul(), target, -3).topicPage == 0);
  }
  CHECK(multiPage > 0);
}

TEST_CASE(ui_gossip_with_a_topic_needs_the_sims_significance) {
  auto lifeOwner = livingSecondLife(9, 30);
  CHECK(lifeOwner != nullptr);
  if (!lifeOwner) return;
  SecondLife& run = *lifeOwner;
  World& w = run.sim.world();
  const double bar = w.cfg.knowledge.gossipMinSignificance;
  PersonId target = kNone;
  FactId trivial = kNone, juicy = kNone;
  for (PersonId id : w.living) {
    if (id == run.me()) continue;
    const WheelVM wh = buildWheel(w, run.soul(), id);
    bool gossipOn = false;
    for (const auto& v : wh.verbs) gossipOn = gossipOn || (v.verb == Verb::Gossip && v.enabled);
    if (!gossipOn) continue;
    FactId lo = kNone, hi = kNone;
    for (const KnownFact& k : w.person(run.me()).knowledge) {
      const Fact& f = w.fact(k.fact);
      if (isMetaFact(f) || detail::containsId(f.actors, id) || w.knows(id, f.id)) continue;
      if (f.significance < bar && lo == kNone) lo = f.id;
      if (f.significance >= bar && hi == kNone) hi = f.id;
    }
    if (lo != kNone && hi != kNone) {
      target = id;
      trivial = lo;
      juicy = hi;
      break;
    }
  }
  CHECK(target != kNone);
  if (target == kNone) return;
  const int before = run.sim.player().actionsLeft();
  const VerbOutcome refused = performVerb(run.sim, {Verb::Gossip, target, trivial});
  CHECK(refused.result == VerbResult::Refused);
  CHECK(run.sim.player().actionsLeft() == before);
  CHECK(!w.knows(target, trivial));
  const VerbOutcome told = performVerb(run.sim, {Verb::Gossip, target, juicy});
  CHECK(told.ok());
  CHECK(w.knows(target, juicy));
}

// --- leaving town and the notebook's owner ------------------------------------------

TEST_CASE(ui_time_skip_stops_ageing_people_who_left_town) {
  auto lifeOwner = livingSecondLife(2, 0);
  CHECK(lifeOwner != nullptr);
  if (!lifeOwner) return;
  SecondLife& run = *lifeOwner;
  World& w = run.sim.world();
  PersonId leaver = kNone;
  for (const auto& k : run.snapshot.known)
    if (detail::validPersonId(w, k.id) && w.person(k.id).alive() && w.person(k.id).soul == kNone) {
      leaver = k.id;
      break;
    }
  CHECK(leaver != kNone);
  if (leaver == kNone) return;
  // Wide enough that the leaver is in the list whatever their closeness.
  TownSnapshot snap = run.snapshot;
  snap.known.erase(std::remove_if(snap.known.begin(), snap.known.end(),
                                  [&](const TownSnapshot::KnownPerson& k) { return k.id != leaver; }),
                   snap.known.end());
  const Day left = w.today;
  sys::emigrate(w, leaver);
  CHECK(w.person(leaver).emigrated);
  CHECK(detail::departureDay(w, leaver, kNone) == left);
  for (int i = 0; i < 3 * kWeeksPerYear && run.sim.state() == RunState::Alive; ++i) run.sim.step();
  const TimeSkipVM t = buildTimeSkip(snap, w, run.soul());
  CHECK(t.peopleYouKnew.size() == 1);
  if (t.peopleYouKnew.empty()) return;
  const KnewPersonVM& n = t.peopleYouKnew[0];
  CHECK(n.leftTown && !n.alive);
  CHECK(n.ageNow == detail::ageYearsAt(w.person(leaver), left));
  CHECK(n.ageNow < detail::ageYearsAt(w.person(leaver), w.today));
  CHECK(n.line.find("Left town, aged " + std::to_string(n.ageNow)) != std::string::npos);
}

TEST_CASE(ui_notebook_has_no_ink_without_a_living_self) {
  auto lifeOwner = livingSecondLife(3, 10);
  CHECK(lifeOwner != nullptr);
  if (!lifeOwner) return;
  SecondLife& run = *lifeOwner;
  World& w = run.sim.world();
  Soul& s = w.soul(run.soul());
  const PersonId cur = s.current;
  CHECK(!buildNotebook(w, run.soul()).ink.empty());
  s.current = PersonId(w.people.size() + 7); // not a person
  const NotebookVM bad = buildNotebook(w, run.soul());
  CHECK(bad.valid && bad.ink.empty());
  s.current = cur;
}

// --- read-only guarantee ---------------------------------------------------------

TEST_CASE(ui_builders_do_not_change_the_world) {
  auto lifeOwner = livingSecondLife(6, 30);
  CHECK(lifeOwner != nullptr);
  if (!lifeOwner) return;
  SecondLife& run = *lifeOwner;
  const World& w = run.w();
  const uint64_t hash = run.sim.stateHash();
  const uint64_t deep = deepFingerprint(w);
  const size_t facts = w.facts.size();
  for (int i = 0; i < 2; ++i) {
    (void)allStrings(w, run.soul());
    (void)buildTimeSkip(run.snapshot, w, run.soul());
    (void)captureTownSnapshot(w, run.soul());
    (void)buildNotebook(w, run.soul());
    (void)buildOmens(w, run.soul());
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
  CHECK(d.deathKind == run.w().person(d.person).deathKind);
  CHECK(d.deathKind != DeathKind::None);
  CHECK(d.deathKindLabel == deathKindLabel(d.deathKind));
  CHECK(d.deathYearLabel == run.w().yearLabel(run.w().person(d.person).deathDay));
  CHECK(!d.bEpilogue);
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
    auto lifeOwner = livingSecondLife(seed, 0);
    CHECK(lifeOwner != nullptr);
    if (!lifeOwner) continue;
    SecondLife& run = *lifeOwner;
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
  // The family policy writes itself dead letters, so Return to Sender (SIM-21) would
  // place most rebirths: switch it off here to keep the plain "N years later" path.
  SimConfig noLetter;
  for (auto& rule : noLetter.reincarnation.causalRules)
    if (rule.id == "return_to_sender") rule.enabled = false;
  auto lifeOwner = livingSecondLife(10, 0, noLetter);
  CHECK(lifeOwner != nullptr);
  if (!lifeOwner) return;
  SecondLife& run = *lifeOwner;
  const RebirthVM& r = run.rebirth;
  CHECK(r.valid);
  CHECK(r.lifeNumber == 2);
  CHECK(!r.name.empty() && !r.motherName.empty());
  CHECK(r.gapTitle == std::to_string(r.gapYears) + " years later");
  CHECK(!r.bCausalLoop);

  // Your Own Father, as the sim's own test triggers it: the causal rules have a
  // 0-day window now, so the father dies (an accident, not suicide) on the due day.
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
  w.person(mother).pregnancyDue = w.today; // due today, not yet delivered
  w.person(mother).pregnancyFather = me.id;
  const PersonId father = me.id;
  // A preview of who is expecting (the real choice list comes from chooseBirth).
  const std::vector<PersonId> expecting = expectingMothers(w, kDaysPerYear);
  CHECK(std::find(expecting.begin(), expecting.end(), mother) != expecting.end());
  for (size_t i = 1; i < expecting.size(); ++i)
    CHECK(w.person(expecting[i - 1]).pregnancyDue <= w.person(expecting[i]).pregnancyDue);
  sim.player().die("Fell from the mill roof", false);
  CHECK(w.person(father).deathKind == DeathKind::Accident);
  CHECK(w.rebirth.causalRule == "own_father");
  const DeathVM dad = buildDeath(w, sim.playerSoul());
  CHECK(dad.deathKind == DeathKind::Accident && dad.cause == "Fell from the mill roof" && !dad.bSuicide);
  const BirthCandidateVM c = buildBirthCandidate(w, sim.playerSoul(), mother);
  CHECK(c.bTiedToPastLife); // the father is the past self
  CHECK(!c.tieNote.empty());
  CHECK(!c.familyName.empty());
  CHECK(sim.resolveAfterlife());
  CHECK(w.person(w.soul(sim.playerSoul()).current).mother == mother);
  const RebirthVM loop = buildRebirth(w, sim.playerSoul(), expecting);
  CHECK(loop.bCausalLoop);
  CHECK(loop.causalRuleId == "own_father");
  CHECK(loop.causalTitle == "Your Own Father");
  CHECK(loop.gapTitle == "Your Own Father");
  CHECK(!loop.bChoiceUnlocked && !loop.bHasChoice && !loop.bChosenByPlayer); // a loop is never a choice

  // Return to Sender (SIM-21) reads as a loop too.
  bool sawLetter = false;
  for (uint64_t s = 10; s < 30 && !sawLetter; ++s) {
    SecondLife run(s, 0);
    if (!run.reborn || run.w().soul(run.soul()).lastCausalRule != "return_to_sender") continue;
    sawLetter = true;
    CHECK(run.rebirth.bCausalLoop);
    CHECK(run.rebirth.causalTitle == "Return to Sender");
  }
  CHECK(sawLetter);
}

// Picks the last mother it is offered, and remembers the offer.
struct ChoosyAgent : IdleAgent {
  std::vector<PersonId> offered;
  RebirthVM shown;
  int chooseBirth(const World& w, const std::vector<PersonId>& mothers) override {
    offered = mothers;
    // What the engine does here: build the choice screen from the sim's list.
    shown = buildRebirth(w, w.playerSoul, mothers);
    return int(mothers.size()) - 1;
  }
};

TEST_CASE(ui_birth_choice_comes_from_the_sim) {
  SimConfig cfg;
  cfg.rebirthChoice.omensPerLife = 1;
  cfg.rebirthChoice.omenPool = {{"vows", "married", 0, "Take vows before the whole town."}};
  Simulation sim(cfg, 44);
  sim.generateTown();
  ChoosyAgent agent;
  sim.startRun(&agent);
  World& w = sim.world();
  sim.player().self().married = true;
  sim.step();
  CHECK(buildOmenMeter(w, sim.playerSoul()).bBirthChoiceUnlocked);
  sim.player().die("Accident", false);
  CHECK(sim.resolveAfterlife());
  CHECK(!agent.offered.empty());
  const RebirthVM& shown = agent.shown;
  CHECK(shown.bChoiceUnlocked && shown.bHasChoice);
  CHECK(shown.candidates.size() == agent.offered.size());
  for (size_t i = 0; i < shown.candidates.size() && i < agent.offered.size(); ++i)
    CHECK(shown.candidates[i].mother == agent.offered[i]);
  CHECK(int(shown.candidates.size()) <= cfg.rebirthChoice.choices);
  const RebirthVM after = buildRebirth(w, sim.playerSoul());
  CHECK(after.valid && after.bChosenByPlayer && !after.bChoiceUnlocked);
  if (!agent.offered.empty()) CHECK(sim.player().self().mother == agent.offered.back());
  // Without the omens, fate decides and nobody is asked.
  Simulation fate(SimConfig{}, 44);
  fate.generateTown();
  ChoosyAgent a2;
  fate.startRun(&a2);
  fate.player().die("Accident", false);
  CHECK(fate.resolveAfterlife());
  CHECK(a2.offered.empty());
  CHECK(!buildRebirth(fate.world(), fate.playerSoul()).bChosenByPlayer);
}

TEST_CASE(ui_death_kind_text_never_describes_a_suicide) {
  const std::string method = "Jumped from the quarry bridge";
  Simulation sim(SimConfig{}, 9);
  sim.generateTown();
  IdleAgent agent;
  sim.startRun(&agent);
  World& w = sim.world();
  sim.player().self().birthDay = w.today - yearsToDays(34);
  const PersonId me = sim.player().self().id;
  const std::string name = w.person(me).fullName();
  sim.player().die(method, true);
  CHECK(w.person(me).deathKind == DeathKind::Suicide);
  const DeathVM d = buildDeath(w, sim.playerSoul());
  CHECK(d.bSuicide && d.deathKind == DeathKind::Suicide);
  CHECK(d.cause == "Died by suicide");
  CHECK(d.deathKindLabel == "Suicide");
  CHECK(!d.careNote.empty());
  CHECK(d.killedBy == kNone && d.killedByName.empty());
  // Nothing the UI can show about this death names the method: not the death
  // screen, not the obituary fact, not a notebook entry or a headline later.
  auto noMethod = [&](const std::string& s) {
    CHECK_MSG(s.find("quarry") == std::string::npos && s.find("Jumped") == std::string::npos, s);
  };
  for (const auto& x : {d.cause, d.careNote, d.deathKindLabel, d.epitaph}) noMethod(x);
  int deathFacts = 0;
  for (const Fact& f : w.facts)
    if (f.kind == FactKind::Death && !f.actors.empty() && f.actors[0] == me) {
      ++deathFacts;
      const std::string shown = displayFactText(w, f);
      noMethod(shown);
      CHECK(shown.find(name + " died by suicide") == 0);
    }
  CHECK(deathFacts == 1);
  const TownSnapshot snap = captureTownSnapshot(w, sim.playerSoul());
  if (sim.resolveAfterlife()) {
    for (const std::string& s : allStrings(w, sim.playerSoul())) noMethod(s);
    for (const auto& h : buildTimeSkip(snap, w, sim.playerSoul()).headlines) noMethod(h.text);
    CHECK(!buildRebirth(w, sim.playerSoul()).bCausalLoop); // suicide never satisfies a loop
  }
  // The text helpers on their own.
  CHECK(withoutSuicideMethod("Ann Bell died (" + method + ") at 34", "Ann Bell") == "Ann Bell died by suicide at 34");
  CHECK(withoutSuicideMethod("Death: Ann Bell died (" + method + ") at 34, Year 9.", "Ann Bell") ==
        "Death: Ann Bell died by suicide at 34, Year 9.");
  CHECK(withoutSuicideMethod(method, "Ann Bell") == "Ann Bell died by suicide");
  // Matching one known death: name, cause and age must all be that death's.
  const std::string fact = "Ann Bell died (" + method + ") at 34";
  CHECK(withoutSuicideMethodOf(fact, "Ann Bell", method, 34) == "Ann Bell died by suicide at 34");
  CHECK(withoutSuicideMethodOf("Tom says Ann was kind. " + fact + ". So it goes.", "Ann Bell", method, 34) ==
        "Tom says Ann was kind. Ann Bell died by suicide at 34. So it goes.");
  CHECK(withoutSuicideMethodOf("Death: " + fact + ", Year 9.", "Ann Bell", method, -1) ==
        "Death: Ann Bell died by suicide at 34, Year 9.");
  // Someone else of the same name, another cause, another age: never relabelled.
  for (const std::string& other : {std::string("Ann Bell died (Influenza) at 34"), "Ann Bell died (" + method + ") at 81",
                                   "Ann Bell died (" + method + ") at 340", "Joann Bell died (" + method + ") at 34",
                                   "Ann Bello died (" + method + ") at 34", std::string("Nothing about a death")})
    CHECK_MSG(withoutSuicideMethodOf(other, "Ann Bell", method, 34) == other, other);
  CHECK(withoutSuicideMethodOf(fact, "", method, 34) == fact);
  // Known by id to be about her: any cause in the death phrase goes, the rest stays.
  CHECK(withoutSuicideMethodIfPresent("Death: Ann Bell died (a (strange) fall) at 34, Year 9.", "Ann Bell") ==
        "Death: Ann Bell died by suicide at 34, Year 9.");
  CHECK(withoutSuicideMethodIfPresent("HERE LIES Ann Bell\nYear 3 - Year 37", "Ann Bell") ==
        "HERE LIES Ann Bell\nYear 3 - Year 37");
  CHECK(deathCauseText(DeathKind::Suicide, method, "Kyle Bell") == "Died by suicide");
  CHECK(deathCauseText(DeathKind::Killed, "Killed by Kyle Bell", "Kyle Bell") == "Killed by Kyle Bell");
  CHECK(deathCauseText(DeathKind::Accident, "Car accident", "Kyle Bell") == "Car accident, caused by Kyle Bell");
  CHECK(deathCauseText(DeathKind::Childbirth, "Childbirth", "") == "Died in childbirth");
  CHECK(deathCauseText(DeathKind::Illness, "Influenza", "") == "Influenza");
}

TEST_CASE(ui_killed_by_is_plain_text) {
  Simulation sim(SimConfig{}, 15);
  sim.generateTown();
  IdleAgent agent;
  sim.startRun(&agent);
  World& w = sim.world();
  const PersonId me = sim.player().self().id;
  PersonId other = kNone;
  for (PersonId id : w.living)
    if (id != me && w.person(id).ageYears(w.today) > 20) other = id;
  CHECK(other != kNone);
  if (other == kNone) return;
  sys::killBy(w, me, other, "Killed by " + w.nameOf(other), true);
  const DeathVM d = buildDeath(w, sim.playerSoul());
  CHECK(d.deathKind == DeathKind::Killed);
  CHECK(d.killedBy == other && d.killedByName == w.person(other).fullName());
  CHECK(d.cause == "Killed by " + w.person(other).fullName());
  CHECK(!d.bSuicide && d.careNote.empty());
}

TEST_CASE(ui_building_stage_mirrors_the_sim) {
  // The UI's copy of Building::stage (so it calls only exported sim functions).
  SimConfig cfg;
  for (double ruin : {cfg.buildings.ruinBelow, 30.0}) {
    for (double lot : {cfg.buildings.emptyLotBelow, 5.0}) {
      cfg.buildings.ruinBelow = ruin;
      cfg.buildings.emptyLotBelow = lot;
      World w(cfg, 1);
      Building b;
      for (int i = 0; i <= 2000; ++i) {
        b.condition = i * 0.05;
        CHECK(detail::buildingStage(w, b) == b.stage(ruin, lot));
      }
    }
  }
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
    CHECK(!containsIntimateWording(achievementDescription(d)));
    CHECK_MSG(!achievementDescription(d).empty() && achievementName(d) == d.id, d.id); // Narrative's row exists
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

