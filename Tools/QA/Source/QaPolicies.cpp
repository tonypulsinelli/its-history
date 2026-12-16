#include "QaPolicies.h"

#include <algorithm>

using namespace ih;

namespace qa {

const std::vector<std::string>& allPolicies() {
  static const std::vector<std::string> names{"family", "saboteur", "ownfather", "mixed", "idle",
                                              "yes",    "risk",     "suicide",   "medic", "completionist", "fuzz"};
  return names;
}

std::unique_ptr<PlayerAgent> makeQaPolicy(const std::string& name) {
  if (auto p = makePolicy(name)) return p;
  if (name == "idle") return std::unique_ptr<PlayerAgent>(new IdlePolicy());
  if (name == "yes") return std::unique_ptr<PlayerAgent>(new YesPolicy());
  if (name == "risk") return std::unique_ptr<PlayerAgent>(new RiskPolicy());
  if (name == "suicide") return std::unique_ptr<PlayerAgent>(new SuicidePolicy());
  if (name == "medic") return std::unique_ptr<PlayerAgent>(new MedicPolicy());
  if (name == "completionist") return std::unique_ptr<PlayerAgent>(new CompletionistPolicy());
  if (name == "fuzz") return std::unique_ptr<PlayerAgent>(new FuzzPolicy());
  return nullptr;
}

static double age(const World& w, const Person& p) { return p.ageYears(w.today); }

// Deterministic stand-in for a coin flip in const hooks (no World::rng there).
static uint64_t mix(uint64_t x) {
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}

void YesPolicy::takeTurn(PlayerApi& api) {
  World& w = api.world();
  if (age(w, api.self()) < 6 || w.living.empty()) return;
  const PersonId me = api.self().id;
  const PersonId t = w.rng.pick(w.living);
  if (t != me) api.befriend(t);
  for (PersonId c : std::vector<PersonId>(w.contacts(me))) {
    if (api.actionsLeft() <= 0) break;
    if (w.person(c).alive() && api.self().partner == kNone) api.flirt(c);
  }
}

void RiskPolicy::onDay(PlayerApi& api) {
  if (age(api.world(), api.self()) >= 16) api.takeRisk("Swam the quarry at night");
}

void SuicidePolicy::onDay(PlayerApi& api) {
  if (age(api.world(), api.self()) >= 18) api.die("Walked into the river", true);
}

void MedicPolicy::takeTurn(PlayerApi& api) {
  api.takeMedicine();
  FamilyPolicy::takeTurn(api);
}

void CompletionistPolicy::takeTurn(PlayerApi& api) {
  World& w = api.world();
  api.takeMedicine();
  const double a = age(w, api.self());
  const int week = (w.today / kDaysPerWeek) % kWeeksPerYear;
  // Re-explore every year, not just once at 12: stories, graves, the archive.
  if (a >= 12 && week == 5) {
    const PersonId me = api.self().id;
    for (PersonId c : std::vector<PersonId>(w.contacts(me))) {
      const Opinion* o = w.opinion(me, c);
      if (o && o->familiarity >= 0.3) api.hearStoryFrom(c);
    }
    for (size_t i = 0; i < w.records.size(); ++i) {
      if (w.records[i].kind == RecordKind::Headstone) api.visitHeadstone(RecordId(i));
      else api.readRecord(RecordId(i));
    }
  }
  // Omens that need verbs.
  const Soul& s = w.soul(w.playerSoul);
  bool wantDiaries = false, wantEnemy = false;
  for (const auto& o : s.omens) {
    if (o.met) continue;
    const std::string& kind = w.cfg.rebirthChoice.omenPool[size_t(o.def)].kind;
    wantDiaries = wantDiaries || kind == "diaries";
    wantEnemy = wantEnemy || kind == "enemy";
  }
  if (wantDiaries && a >= 10) api.writeDiary("Today, again.");
  if (wantEnemy && a >= 16) {
    const auto& known = w.contacts(api.self().id);
    if (!known.empty()) {
      const PersonId t = known.front();
      if (w.person(t).alive()) api.insult(t);
    }
  }
  FamilyPolicy::takeTurn(api);
}

void FuzzPolicy::takeTurn(PlayerApi& api) {
  World& w = api.world();
  const int n = int(w.people.size());
  for (int i = 0; i < 6 && api.alive(); ++i) {
    // Two draws, two statements (never two draws in one expression).
    const int verb = w.rng.range(0, 13);
    const PersonId t = PersonId(w.rng.range(0, n - 1));
    const PersonId u = PersonId(w.rng.range(0, n - 1));
    const Soul& s = w.soul(w.playerSoul);
    switch (verb) {
      case 0: api.befriend(t); break;
      case 1: api.insult(t); break;
      case 2: api.flirt(t); break;
      case 3: api.sabotage(t, u); break;
      case 4: if (!w.facts.empty()) api.tellFact(t, FactId(u % int(w.facts.size()))); break;
      case 5: api.writeDiary("fuzz"); break;
      case 6: api.writeDeadLetter("fuzz", w.year() + int(u % 120) - 20); break;
      case 7: if (!w.records.empty()) api.readRecord(RecordId(u % int(w.records.size()))); break;
      case 8: api.hearStory(t, u); break;
      case 9: api.hearStoryFrom(t); break;
      case 10: if (!w.records.empty()) api.visitHeadstone(RecordId(u % int(w.records.size()))); break;
      case 11:
        if (!s.pastLifeFacts.empty())
          api.actOnPastLife(s.pastLifeFacts[size_t(u) % s.pastLifeFacts.size()], {t, u});
        break;
      case 12: api.takeMedicine(); break;
      default: { const Echoes e = api.echoes(); (void)e; const auto nb = api.notebook(); (void)nb; } break;
    }
  }
}

void FuzzPolicy::onDay(PlayerApi& api) {
  World& w = api.world();
  if (age(w, api.self()) < 14) return;
  const int roll = w.rng.range(0, 999);
  if (roll < 2) api.takeRisk("fuzz risk");
  else if (roll == 2) api.die("fuzz accident", false);
  else if (roll == 3) api.die("fuzz suicide", true);
}

bool FuzzPolicy::acceptsBond(const World& w, const Person& self, const Person& other) {
  return mix(uint64_t(w.today) * 31 + uint64_t(self.id) * 7 + uint64_t(other.id)) & 1;
}
bool FuzzPolicy::wantsChild(const World& w, const Person& self) {
  return mix(uint64_t(w.today) * 17 + uint64_t(self.id)) % 3 == 0;
}
int FuzzPolicy::chooseBirth(const World& w, const std::vector<PersonId>& m) {
  if (m.empty()) return -1;
  return int(mix(uint64_t(w.today)) % (m.size() + 1)) - 1; // -1 = leave it to fate
}

} // namespace qa
