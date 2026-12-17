// Death screen and rebirth title card.
#include "UICommon.h"

#include "ItsHistoryUI/UIText.h"

namespace ih {
namespace ui {

namespace {

// Third line of a headstone ("HERE LIES ...", "1900 - 1972", epitaph).
std::string deathEpitaph(const Record& r) {
  std::vector<std::string> lines;
  std::string cur;
  for (char c : r.text) {
    if (c == '\n') {
      lines.push_back(cur);
      cur.clear();
    } else {
      cur += c;
    }
  }
  lines.push_back(cur);
  if (lines.size() < 3 || lines[2].empty() || lines[2][0] == '(') return std::string();
  return lines[2];
}

// The last home's state in the UI's words (never the sim's enum text).
std::string deathHouseStage(BuildingStage st) {
  switch (st) {
    case BuildingStage::Pristine: return tr("ui.death.house_stage_pristine");
    case BuildingStage::Worn: return tr("ui.death.house_stage_worn");
    case BuildingStage::Shabby: return tr("ui.death.house_stage_shabby");
    case BuildingStage::Derelict: return tr("ui.death.house_stage_derelict");
    case BuildingStage::Ruin: return tr("ui.death.house_stage_ruin");
    case BuildingStage::EmptyLot: return tr("ui.death.house_stage_empty_lot");
  }
  return tr("ui.death.house_stage_worn");
}

} // namespace

DeathVM buildDeath(const World& w, SoulId soul) {
  DeathVM vm;
  const PersonId id = lastIncarnation(w, soul);
  if (!detail::validPersonId(w, id)) return vm;
  const Person& p = w.person(id);
  vm.valid = true;
  vm.person = id;
  vm.name = detail::fullNameOf(w, id);
  vm.lifeNumber = detail::lifeNumberOf(w, soul, id);
  vm.birthYear = w.yearOf(p.birthDay);
  const Day end = p.deathDay != kNone ? p.deathDay : w.today;
  vm.deathYear = w.yearOf(end);
  vm.age = detail::ageYearsAt(p, end);
  vm.birthYearLabel = w.yearLabel(p.birthDay);
  vm.deathYearLabel = w.yearLabel(end);
  vm.deathKind = p.deathKind;
  vm.bSuicide = p.deathKind == DeathKind::Suicide || p.suicide;
  if (vm.bSuicide) vm.deathKind = DeathKind::Suicide;
  vm.deathKindLabel = deathKindLabel(vm.deathKind);
  if (!vm.bSuicide && detail::validPersonId(w, p.killedBy)) {
    vm.killedBy = p.killedBy;
    vm.killedByName = detail::fullNameOf(w, p.killedBy);
  }
  // A death the sim never classified (or a move away) keeps the sim's words.
  vm.cause = deathCauseText(vm.deathKind, p.causeOfDeath, vm.killedByName);
  if (vm.bSuicide)
    vm.careNote = suicideCareNote();

  LegacyLedgerVM& L = vm.ledger;
  if (p.headstone != kNone && p.headstone < RecordId(w.records.size())) {
    const Record& stone = w.records[size_t(p.headstone)];
    L.hasHeadstone = !stone.destroyed;
    L.headstoneDefaced = stone.defaced;
    if (L.hasHeadstone) vm.epitaph = safeText(deathEpitaph(stone));
  }
  // The last home this incarnation lived in.
  const Soul& s = w.soul(soul);
  for (const HomeRef& h : s.homes) {
    if (h.incarnation != id || h.building == kNone) continue;
    const Building& b = w.building(h.building);
    L.hadHome = true;
    L.houseName = safeText(b.name);
    const BuildingStage st = detail::buildingStage(w, b);
    L.houseStanding = b.generation == h.generation && st < BuildingStage::Ruin;
    L.houseStage = b.generation == h.generation ? deathHouseStage(st) : tr("ui.death.house_gone");
  }
  for (PersonId c : p.children) {
    ++L.childrenTotal;
    if (detail::validPersonId(w, c) && w.person(c).alive()) ++L.childrenAlive;
  }
  for (PersonId other : w.living) {
    for (const Memory& m : w.person(other).memories)
      if (m.subject == id) {
        ++L.rememberedBy;
        break;
      }
  }
  for (const Record& r : w.records)
    if (r.author == id && !r.destroyed) ++L.recordsAuthored;
  // Achievements granted during this life (grant() writes an Achievement fact).
  for (const Fact& f : w.facts) {
    if (f.kind != FactKind::Achievement || f.causedBySoul != soul) continue;
    const bool mine = detail::containsId(f.actors, id) ||
                      ((f.actors.empty() || f.actors[0] == kNone) && f.day >= p.birthDay && f.day <= end);
    if (!mine) continue;
    const std::string prefix = "Achievement: ";
    std::string name = f.text.compare(0, prefix.size(), prefix) == 0 ? f.text.substr(prefix.size()) : f.text;
    L.achievementsThisLife.push_back(safeText(name));
  }

  vm.runEnd = w.runEnd;
  vm.bRunEnded = w.runState == RunState::Ended;
  vm.bEpilogue = !vm.bRunEnded && w.rebirth.active && w.rebirth.soul == soul && w.rebirth.epilogue;
  if (vm.bEpilogue) vm.epilogueText = tr("ui.death.epilogue");
  if (vm.bRunEnded) {
    switch (w.runEnd) {
      case RunEnd::Extinction:
        vm.runEndTitle = tr("ui.death.run_end_extinction_title");
        vm.runEndText = tr("ui.death.run_end_extinction");
        break;
      case RunEnd::NoBirths:
        vm.runEndTitle = tr("ui.death.run_end_title");
        vm.runEndText = tr("ui.death.run_end_no_births");
        break;
      case RunEnd::Retired:
      case RunEnd::None:
        vm.runEndTitle = tr("ui.death.run_end_title");
        vm.runEndText = tr("ui.death.run_end_over");
        break;
    }
  }
  return vm;
}

std::vector<PersonId> expectingMothers(const World& w, int windowDays) {
  std::vector<PersonId> out;
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    if (p.pregnancyDue != kNone && p.pregnancyDue >= w.today && p.pregnancyDue <= w.today + windowDays)
      out.push_back(id);
  }
  std::stable_sort(out.begin(), out.end(), [&](PersonId a, PersonId b) {
    if (w.person(a).pregnancyDue != w.person(b).pregnancyDue) return w.person(a).pregnancyDue < w.person(b).pregnancyDue;
    return a < b;
  });
  return out;
}

BirthCandidateVM buildBirthCandidate(const World& w, SoulId soul, PersonId mother) {
  BirthCandidateVM c;
  if (!detail::validPersonId(w, mother)) return c;
  const Person& m = w.person(mother);
  c.mother = mother;
  c.father = m.pregnancyFather;
  c.due = m.pregnancyDue;
  c.motherName = detail::fullNameOf(w, mother);
  c.fatherName = c.father != kNone ? detail::fullNameOf(w, c.father) : std::string();
  // The baby takes the household's family name, as the sim does.
  c.familyName = safeText(m.household != kNone ? w.households[size_t(m.household)].familyName : m.lastName);
  if (m.household != kNone) {
    const BuildingId home = w.households[size_t(m.household)].home;
    c.home = home != kNone ? safeText(w.building(home).name) : tr("ui.death.no_home");
  }
  bool tiedM = false, tiedF = false;
  std::string note = detail::pastLifeTie(w, soul, mother, &tiedM);
  if (!tiedM && c.father != kNone) note = detail::pastLifeTie(w, soul, c.father, &tiedF);
  c.bTiedToPastLife = tiedM || tiedF;
  c.tieNote = note;
  return c;
}

RebirthVM buildRebirth(const World& w, SoulId soul, const std::vector<PersonId>& candidateMothers) {
  RebirthVM vm;
  for (PersonId m : candidateMothers) {
    BirthCandidateVM c = buildBirthCandidate(w, soul, m);
    if (c.mother != kNone) vm.candidates.push_back(c);
  }
  if (detail::validSoulId(w, soul)) {
    // While the afterlife runs the plan says whether the omens unlocked a choice;
    // after the birth, the soul remembers whether it was the player's pick.
    const Soul& s0 = w.soul(soul);
    vm.bChoiceUnlocked = w.rebirth.active && w.rebirth.soul == soul && w.rebirth.choiceUnlocked;
    vm.bChosenByPlayer = s0.current != kNone && s0.lastBirthChosen;
  }
  vm.bHasChoice = vm.bChoiceUnlocked && !vm.candidates.empty();
  const PersonId me = detail::currentSelf(w, soul);
  if (me == kNone) return vm;
  const Soul& s = w.soul(soul);
  const Person& p = w.person(me);
  vm.valid = true;
  vm.person = me;
  vm.name = detail::fullNameOf(w, me);
  vm.birthDate = formatMonthYear(w, p.birthDay);
  vm.birthYear = w.yearOf(p.birthDay);
  vm.mother = p.mother;
  vm.father = p.father;
  vm.motherName = p.mother != kNone ? detail::fullNameOf(w, p.mother) : std::string();
  vm.fatherName = p.father != kNone ? detail::fullNameOf(w, p.father) : std::string();
  if (p.household != kNone) {
    const BuildingId home = w.households[size_t(p.household)].home;
    if (home != kNone) vm.houseName = safeText(w.building(home).name);
  }
  vm.lifeNumber = detail::lifeNumberOf(w, soul, me);
  vm.gapYears = s.lastGapYears;
  vm.bCausalLoop = !s.lastCausalRule.empty();
  vm.causalRuleId = s.lastCausalRule;
  if (vm.bCausalLoop) {
    vm.causalTitle = s.lastCausalRule;
    for (const CausalRuleDef& r : w.cfg.reincarnation.causalRules)
      if (r.id == s.lastCausalRule) vm.causalTitle = r.achievement;
    vm.causalTitle = safeText(vm.causalTitle);
    vm.gapTitle = vm.causalTitle;
  } else if (vm.lifeNumber > 1) {
    vm.gapTitle = detail::formatYearsLater(vm.gapYears);
  }
  return vm;
}

} // namespace ui
} // namespace ih
