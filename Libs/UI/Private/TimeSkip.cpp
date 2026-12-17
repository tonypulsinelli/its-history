// The time-skip: what changed between a death and the next birth. Kept short
// on purpose (bible: changes are discovered by walking around, not listed).
#include "UICommon.h"

#include "ItsHistoryUI/UIText.h"

namespace ih {
namespace ui {

TownSnapshot captureTownSnapshot(const World& w, SoulId soul, double knewFamiliarity) {
  TownSnapshot s;
  if (!detail::validSoulId(w, soul)) return s;
  s.valid = true;
  s.soul = soul;
  s.self = lastIncarnation(w, soul);
  s.day = w.today;
  s.year = w.year();
  s.population = w.population();
  s.factCount = w.facts.size();
  s.historyCount = w.history.size();
  s.thisYear = w.thisYear;
  s.culture = w.culture;
  const Soul& soulRef = w.soul(soul);
  for (const Building& b : w.buildings) {
    TownSnapshot::BuildingState bs;
    bs.id = b.id;
    bs.kind = b.kind;
    bs.name = b.name;
    bs.stage = detail::buildingStage(w, b);
    bs.open = b.open;
    bs.generation = b.generation;
    for (const HomeRef& h : soulRef.homes)
      if (h.building == b.id && h.generation == b.generation) bs.pastHome = true;
    s.buildings.push_back(bs);
  }
  if (detail::validPersonId(w, s.self)) {
    const PersonId partner = detail::formerPartner(w, s.self);
    for (PersonId c : w.contacts(s.self)) {
      if (c == s.self || !w.person(c).alive()) continue;
      const Opinion* o = w.opinion(s.self, c);
      if (!o || o->familiarity < knewFamiliarity) continue;
      const RelationLabel label = c == partner ? RelationLabel::Partner : relationLabel(w, s.self, c);
      s.known.push_back({c, o->familiarity, o->affinity, label});
    }
  }
  return s;
}

namespace {

std::string skipCultureLine(const char* name, double delta) {
  if (std::fabs(delta) < 0.05) return std::string();
  const bool up = delta > 0;
  const std::string n(name);
  if (n == "Trust") return tr(up ? "ui.timeskip.trust_up" : "ui.timeskip.trust_down");
  if (n == "Romance") return tr(up ? "ui.timeskip.romance_up" : "ui.timeskip.romance_down");
  if (n == "Prosperity") return tr(up ? "ui.timeskip.prosperity_up" : "ui.timeskip.prosperity_down");
  if (n == "Fear") return tr(up ? "ui.timeskip.fear_up" : "ui.timeskip.fear_down");
  if (n == "Memory") return tr(up ? "ui.timeskip.memory_up" : "ui.timeskip.memory_down");
  return std::string();
}

} // namespace

TimeSkipVM buildTimeSkip(const TownSnapshot& before, const World& after, SoulId soul) {
  TimeSkipVM vm;
  if (!before.valid || before.historyCount > after.history.size() || before.factCount > after.facts.size()) return vm;
  vm.valid = true;
  vm.gapYears = (after.today - before.day) / kDaysPerYear;
  if (vm.gapYears < 0) vm.gapYears = 0;
  vm.title = detail::formatYearsLater(vm.gapYears);
  vm.startYear = before.year;
  vm.endYear = after.year();
  vm.populationBefore = before.population;
  vm.populationAfter = after.population();
  // Year-end snapshots after the death, plus this year's running counters,
  // minus what had already happened in the death year before the snapshot.
  {
    int births = 0, deaths = 0;
    for (size_t i = before.historyCount; i < after.history.size(); ++i) {
      births += after.history[i].counters.births;
      deaths += after.history[i].counters.deaths;
    }
    births += after.thisYear.births - before.thisYear.births;
    deaths += after.thisYear.deaths - before.thisYear.deaths;
    vm.birthsInGap = births < 0 ? 0 : births;
    vm.deathsInGap = deaths < 0 ? 0 : deaths;
  }

  // Building changes, ranked: past homes first, then rebuilt lots,
  // workplaces opening or closing, new buildings, other houses falling apart.
  std::vector<BuildingChangeVM> changes;
  for (const Building& b : after.buildings) {
    const std::string name = safeText(b.name);
    const BuildingStage now = detail::buildingStage(after, b);
    if (size_t(b.id) >= before.buildings.size()) {
      changes.push_back({b.id, BuildingChangeKind::Built, false, tr("ui.timeskip.built", {{"name", name}}), 40});
      continue;
    }
    const TownSnapshot::BuildingState& was = before.buildings[size_t(b.id)];
    if (b.generation > was.generation) {
      changes.push_back({b.id, BuildingChangeKind::Rebuilt, was.pastHome,
                         tr(was.pastHome ? "ui.timeskip.old_house_rebuilt" : "ui.timeskip.rebuilt", {{"name", name}}),
                         was.pastHome ? 130 : 60});
      continue;
    }
    if (was.open != b.open && b.kind != BuildingKind::House) {
      changes.push_back({b.id, b.open ? BuildingChangeKind::Opened : BuildingChangeKind::Closed, false,
                         tr(b.open ? "ui.timeskip.opened" : "ui.timeskip.closed", {{"name", name}}), 50});
    }
    if (was.stage != now) {
      const int delta = int(now) - int(was.stage);
      const int mag = delta < 0 ? -delta : delta;
      if (!was.pastHome && now < BuildingStage::Derelict && delta > 0) continue; // ordinary wear
      std::string text;
      const std::vector<TextArg> args = {{"name", name}, {"stage", buildingStageText(now)}};
      if (was.pastHome)
        text = tr(delta > 0 ? "ui.timeskip.old_house_stage_now" : "ui.timeskip.old_house_stage_again", args);
      else
        text = tr(delta > 0 ? "ui.timeskip.stage_now" : "ui.timeskip.fixed_up", args);
      changes.push_back({b.id, BuildingChangeKind::StageChanged, was.pastHome, text,
                         (was.pastHome ? 100 : 20) + mag * 5});
    }
  }
  std::stable_sort(changes.begin(), changes.end(), [](const BuildingChangeVM& a, const BuildingChangeVM& b) {
    if (a.significance != b.significance) return a.significance > b.significance;
    return a.id < b.id;
  });
  if (changes.size() > size_t(kMaxBuildingChanges)) changes.resize(size_t(kMaxBuildingChanges));
  vm.buildingChanges = changes;

  // People the previous self knew.
  std::vector<TownSnapshot::KnownPerson> known = before.known;
  std::stable_sort(known.begin(), known.end(), [](const TownSnapshot::KnownPerson& a, const TownSnapshot::KnownPerson& b) {
    const double ca = a.familiarity * std::fabs(a.affinity), cb = b.familiarity * std::fabs(b.affinity);
    if (ca != cb) return ca > cb;
    return a.id < b.id;
  });
  for (const auto& k : known) {
    if (int(vm.peopleYouKnew.size()) >= kMaxPeopleYouKnew) break;
    if (!detail::validPersonId(after, k.id)) continue;
    const Person& p = after.person(k.id);
    KnewPersonVM n;
    n.id = k.id;
    n.name = detail::fullNameOf(after, k.id);
    n.label = k.label;
    n.labelText = relationLabelText(n.label);
    n.alive = p.alive();
    n.leftTown = p.emigrated;
    n.birthYear = after.yearOf(p.birthDay);
    n.deathYear = p.deathDay != kNone ? after.yearOf(p.deathDay) : 0;
    // Someone who left town is not ageing here: their age when they left.
    n.ageNow = detail::ageYearsAt(p, p.emigrated ? detail::departureDay(after, k.id, before.day) : after.today);
    const std::vector<TextArg> args = {{"name", n.name}, {"relation", n.labelText}, {"age", n.ageNow}};
    if (n.alive) n.line = tr("ui.timeskip.knew_alive", args);
    else if (n.leftTown) n.line = tr("ui.timeskip.knew_left", args);
    else
      n.line = tr("ui.timeskip.knew_died",
                  {{"name", n.name}, {"relation", n.labelText}, {"age", n.ageNow}, {"year", after.yearLabel(p.deathDay)}});
    n.line = safeText(n.line);
    vm.peopleYouKnew.push_back(n);
  }

  // Culture.
  const struct { const char* name; double before, after; } cult[5] = {
      {"Trust", before.culture.trust, after.culture.trust},
      {"Romance", before.culture.romance, after.culture.romance},
      {"Prosperity", before.culture.prosperity, after.culture.prosperity},
      {"Fear", before.culture.fear, after.culture.fear},
      {"Memory", before.culture.memory, after.culture.memory},
  };
  for (const auto& c : cult) {
    CultureDeltaVM d;
    d.name = c.name;
    d.before = c.before;
    d.after = c.after;
    d.delta = c.after - c.before;
    d.text = skipCultureLine(c.name, d.delta);
    vm.culture.push_back(d);
  }

  // Headlines: the most significant public facts of the gap.
  std::vector<const Fact*> facts;
  for (size_t i = before.factCount; i < after.facts.size(); ++i) {
    const Fact& f = after.facts[i];
    // Omens belong to the Notebook's Omens tab, never the headlines.
    if (isMetaFact(f) || f.kind == FactKind::Conception || f.kind == FactKind::Diary || f.kind == FactKind::Omen) continue;
    if (f.causedBySoul == soul && f.kind == FactKind::Town && f.actors.empty() && f.significance <= 0.0) continue;
    facts.push_back(&f);
  }
  std::stable_sort(facts.begin(), facts.end(), [](const Fact* a, const Fact* b) {
    if (a->significance != b->significance) return a->significance > b->significance;
    return a->id < b->id;
  });
  // One headline per kind first, so a gap isn't three obituaries.
  std::vector<const Fact*> picked;
  for (int pass = 0; pass < 2; ++pass)
    for (const Fact* f : facts) {
      if (int(picked.size()) >= kMaxHeadlines) break;
      if (std::find(picked.begin(), picked.end(), f) != picked.end()) continue;
      bool kindTaken = false;
      for (const Fact* q : picked) kindTaken = kindTaken || q->kind == f->kind;
      if (pass == 0 && kindTaken) continue;
      picked.push_back(f);
    }
  std::stable_sort(picked.begin(), picked.end(), [](const Fact* a, const Fact* b) { return a->id < b->id; });
  for (const Fact* f : picked) vm.headlines.push_back({f->id, after.yearOf(f->day), displayFactText(after, *f)});
  return vm;
}

} // namespace ui
} // namespace ih
