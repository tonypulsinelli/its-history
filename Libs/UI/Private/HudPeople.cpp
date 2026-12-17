// HUD and People view models.
#include "UICommon.h"

#include "ItsHistoryUI/UIText.h"

namespace ih {
namespace ui {

namespace {

std::string hudWeekdayName(int d) {
  static const char* const kDays[7] = {"ui.hud.day_monday", "ui.hud.day_tuesday", "ui.hud.day_wednesday",
                                       "ui.hud.day_thursday", "ui.hud.day_friday", "ui.hud.day_saturday",
                                       "ui.hud.day_sunday"};
  return tr(kDays[((d % 7) + 7) % 7]);
}

std::string hudTimeOfDay(int minuteOfDay) {
  int m = ((minuteOfDay % 1440) + 1440) % 1440;
  const int h24 = m / 60;
  m %= 60;
  const int h12 = h24 % 12 == 0 ? 12 : h24 % 12;
  const std::string minute = (m < 10 ? "0" : "") + std::to_string(m);
  return tr(h24 < 12 ? "ui.hud.clock_am" : "ui.hud.clock_pm",
            {{"hour", h12}, {"hour24", h24}, {"minute", minute}});
}

// NaN counts as 0 (QA fuzz).
float hudClamp01(float v) { return !(v > 0.0f) ? 0.0f : (v > 1.0f ? 1.0f : v); }

} // namespace

OmenToastVM buildOmenToast(const World& w, SoulId soul, FactId fact) {
  OmenToastVM t;
  if (fact < 0 || fact >= FactId(w.facts.size())) return t;
  const Fact& f = w.fact(fact);
  // Only this soul's omen facts: a toast never comes from engine text.
  if (f.kind != FactKind::Omen || f.causedBySoul != soul) return t;
  return omenToastFromText(fact, f.text);
}

HudVM buildHud(const World& w, SoulId soul, const HudInput& in) {
  HudVM vm;
  vm.townName = safeText(in.townName);
  vm.population = w.population();
  vm.birthsThisYear = w.thisYear.births;
  vm.date = formatMonthYear(w, w.today);
  vm.weekday = hudWeekdayName(in.clock.weekday);
  vm.timeOfDay = hudTimeOfDay(in.clock.minuteOfDay);
  vm.requestedSpeed = in.speed;
  vm.speed = effectiveSpeed(in.speed, in.activity);

  const float values[6] = {in.needs.hunger, in.needs.energy, in.needs.hygiene,
                           in.needs.social, in.needs.fun,    in.needs.purpose};
  for (int i = 0; i < 6; ++i) {
    NeedVM n;
    n.kind = NeedKind(i);
    n.label = needLabelText(n.kind);
    n.value = hudClamp01(values[i]);
    n.critical = n.value < kNeedCriticalBelow;
    vm.anyNeedCritical = vm.anyNeedCritical || n.critical;
    vm.needs.push_back(n);
  }
  vm.yearLabel = w.yearLabel();
  vm.omens = buildOmenMeter(w, soul);
  vm.omenToast = buildOmenToast(w, soul, in.omenFact);
  vm.hasOmenToast = vm.omenToast.news != OmenNews::None;

  const PersonId me = detail::currentSelf(w, soul);
  if (me == kNone) return vm;
  const Person& p = w.person(me);
  vm.valid = true;
  vm.person = me;
  vm.name = detail::fullNameOf(w, me);
  vm.age = detail::ageYearsAt(p, w.today);
  vm.lifeNumber = detail::lifeNumberOf(w, soul, me);
  vm.birthYear = w.yearOf(p.birthDay);
  vm.stage = w.stageOf(p);
  vm.stageLabel = stageLabel(vm.stage);
  vm.actionsLeft = std::max(0, w.cfg.player.actionsPerPeriod - w.playerActionsUsed);

  if (!in.nearby.empty()) {
    const detail::EchoIndex echoes = detail::buildEchoIndex(w, soul);
    for (PersonId id : in.nearby) {
      if (!detail::validPersonId(w, id) || id == me || !w.person(id).alive()) continue;
      NearbyPersonVM n;
      n.id = id;
      n.name = detail::fullNameOf(w, id);
      n.known = w.opinion(me, id) != nullptr;
      n.label = relationLabel(w, me, id);
      n.labelText = n.known ? relationLabelText(n.label) : tr("ui.common.stranger");
      auto it = echoes.find(id);
      if (it != echoes.end()) {
        n.echo = it->second;
        vm.echoNearby = true;
      }
      vm.nearby.push_back(n);
    }
  }
  return vm;
}

PeopleVM buildPeople(const World& w, SoulId soul) {
  PeopleVM vm;
  const PersonId me = detail::currentSelf(w, soul);
  if (me == kNone) return vm;
  vm.valid = true;
  const detail::EchoIndex echoes = detail::buildEchoIndex(w, soul);
  const Person& self = w.person(me);
  for (PersonId id : w.contacts(me)) {
    if (!detail::validPersonId(w, id) || id == me) continue;
    const Person& o = w.person(id);
    if (!o.alive()) continue;
    const Opinion* op = w.opinion(me, id);
    if (!op) continue;
    PersonVM p;
    p.id = id;
    p.name = detail::fullNameOf(w, id);
    p.age = detail::ageYearsAt(o, w.today);
    p.alive = true;
    p.label = relationLabel(w, me, id);
    p.labelText = relationLabelText(p.label);
    p.affinity = op->affinity;
    p.familiarity = op->familiarity;
    const bool noRomance = detail::isMinor(w, self) || detail::isMinor(w, o) || w.closeKin(me, id);
    p.romance = noRomance ? 0.0 : op->romance;
    p.closeness = op->familiarity * std::fabs(op->affinity);
    auto it = echoes.find(id);
    if (it != echoes.end()) p.echo = it->second;
    vm.people.push_back(p);
  }
  std::stable_sort(vm.people.begin(), vm.people.end(), [](const PersonVM& a, const PersonVM& b) {
    if (a.closeness != b.closeness) return a.closeness > b.closeness;
    return a.id < b.id;
  });
  return vm;
}

} // namespace ui
} // namespace ih
