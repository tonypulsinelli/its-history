#include "Policies.h"

#include <algorithm>

namespace ih {

static double age(const World& w, const Person& p) { return p.ageYears(w.today); }

void FamilyPolicy::explore(PlayerApi& api) {
  World& w = api.world();
  Person& me = api.self();
  if (exploredFor_ == me.id || age(w, me) < 12) return;
  exploredFor_ = me.id;
  // Only what a curious kid could really do: listen to people they know,
  // walk the cemetery, read the town archive and the papers at home.
  for (PersonId c : std::vector<PersonId>(w.contacts(me.id))) {
    const Opinion* o = w.opinion(me.id, c);
    if (o && o->familiarity >= 0.3) api.hearStoryFrom(c);
  }
  for (const auto& r : w.records) {
    if (r.kind == RecordKind::Headstone) api.visitHeadstone(r.id);
    else api.readRecord(r.id);
  }
}

void FamilyPolicy::takeTurn(PlayerApi& api) {
  World& w = api.world();
  Person& me = api.self();
  const double a = age(w, me);
  explore(api);
  if (a < 6) return;
  // Make friends with people you already know a little.
  const auto& known = w.contacts(me.id);
  if (!known.empty()) {
    const PersonId t = known[size_t(w.rng.range(0, int(known.size()) - 1))];
    if (w.person(t).alive()) api.befriend(t);
  }
  // Court the most promising eligible person.
  if (a >= 18 && me.partner == kNone) {
    PersonId best = kNone;
    double bestAff = 0.1;
    for (PersonId t : w.contacts(me.id)) {
      const Person& o = w.person(t);
      const Opinion* op = w.opinion(me.id, t);
      if (!o.alive() || o.partner != kNone || o.sex == me.sex || !op) continue;
      const double gap = o.ageYears(w.today) - a;
      if (gap > 8 || gap < -8 || o.ageYears(w.today) < 18 || w.closeKin(me.id, t)) continue;
      if (op->affinity > bestAff) {
        bestAff = op->affinity;
        best = t;
      }
    }
    if (best != kNone) api.flirt(best);
  }
  // A diary entry every year from adulthood; a letter to the future in old age.
  const int week = (w.today / kDaysPerWeek) % kWeeksPerYear;
  if (a >= 16 && week == 10) api.writeDiary("Another year in town. I want someone to remember this.");
  if (a >= 60 && week == 20 && api.world().soul(w.playerSoul).ledger.diariesWritten % 7 == 3)
    api.writeDeadLetter("To whoever I am next: the house on the hill was mine.", w.year() + 30);
}

bool FamilyPolicy::acceptsBond(const World& w, const Person& self, const Person& other) {
  const Opinion* o = w.opinion(self.id, other.id);
  return self.partner == kNone && o && o->affinity >= 0.25;
}

bool FamilyPolicy::wantsChild(const World&, const Person& self) { return self.children.size() < 3; }

void SaboteurPolicy::takeTurn(PlayerApi& api) {
  World& w = api.world();
  Person& me = api.self();
  explore(api);
  const double a = age(w, me);
  if (a < 14) return;
  // Get to know people: you can only meddle with couples you know.
  PersonId stranger = w.rng.pick(w.living);
  if (stranger != me.id) api.befriend(stranger);
  // Hit courting pairs first, then young couples.
  std::vector<std::pair<PersonId, PersonId>> targets;
  for (const auto& kv : w.courtships)
    targets.emplace_back(PersonId(kv.first >> 32), PersonId(kv.first & 0xFFFFFFFFu));
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    if (p.sex == Sex::Female && p.partner != kNone && p.ageYears(w.today) < 40) targets.emplace_back(id, p.partner);
  }
  for (const auto& t : targets) {
    if (api.actionsLeft() <= 0) break;
    if (t.first == me.id || t.second == me.id) continue;
    api.sabotage(t.first, t.second);
  }
}

// Lives a family life, and as a man courts death on the day each child is born
// (Apoth: the father's death must occur the same day). Whether the risk kills
// him is the sim's roll, so the loop is earned, not scripted.
void OwnFatherPolicy::onDay(PlayerApi& api) {
  const World& w = api.world();
  const Person& me = api.self();
  if (me.sex != Sex::Male) return;
  for (PersonId c : me.children)
    if (w.person(c).birthDay == w.today) {
      api.takeRisk("Fell from the mill roof");
      return;
    }
}

void HeirPolicy::takeTurn(PlayerApi& api) {
  FamilyPolicy::takeTurn(api);
  if (!api.alive()) return;
  const World& w = api.world();
  const Person& me = api.self();
  if (me.ageYears(w.today) < w.cfg.population.elderAge || me.willRecord != kNone) return;
  if (me.household == kNone || w.households[size_t(me.household)].home == kNone) return;
  bool kids = false;
  for (PersonId c : me.children) kids = kids || w.person(c).alive();
  api.writeEpitaph("Kept the porch light on");
  std::vector<WillClause> will{{"first_child_born_in_house", kNone}, {"epitaph_request", kNone}};
  will.push_back({kids ? "savings_split" : "no_fuss", kNone});
  api.writeWill(will);
}

PlayerAgent& MixedPolicy::pick(const World& w) {
  const Soul& s = w.soul(w.playerSoul);
  switch (s.incarnations.size() % 3) {
    case 1: return family_;
    case 2: return ownFather_;
    default: return saboteur_;
  }
}
void MixedPolicy::takeTurn(PlayerApi& api) { pick(api.world()).takeTurn(api); }
bool MixedPolicy::acceptsBond(const World& w, const Person& s, const Person& o) { return pick(w).acceptsBond(w, s, o); }
bool MixedPolicy::wantsChild(const World& w, const Person& s) { return pick(w).wantsChild(w, s); }

std::unique_ptr<PlayerAgent> makePolicy(const std::string& name) {
  if (name == "family") return std::unique_ptr<PlayerAgent>(new FamilyPolicy());
  if (name == "saboteur") return std::unique_ptr<PlayerAgent>(new SaboteurPolicy());
  if (name == "ownfather") return std::unique_ptr<PlayerAgent>(new OwnFatherPolicy());
  if (name == "heir") return std::unique_ptr<PlayerAgent>(new HeirPolicy());
  if (name == "mixed") return std::unique_ptr<PlayerAgent>(new MixedPolicy());
  return nullptr;
}

} // namespace ih
