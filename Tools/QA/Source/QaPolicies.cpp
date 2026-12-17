#include "QaPolicies.h"

#include <algorithm>
#include <limits>

using namespace ih;

namespace qa {

const std::vector<std::string>& allPolicies() {
  static const std::vector<std::string> names{"family", "saboteur", "ownfather", "heir", "mixed", "idle", "yes",
                                              "risk", "suicide", "medic", "completionist", "darer", "latedarer", "striver", "grandparent", "bigfamily", "hermit",
                                              "omens", "grudge", "looper", "fuzz"};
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
  if (name == "darer") return std::unique_ptr<PlayerAgent>(new DarerPolicy());
  if (name == "latedarer") return std::unique_ptr<PlayerAgent>(new DarerPolicy(61)); // Sim QA-16 (d781276): Came Up Laughing needs 61+
  if (name == "striver") return std::unique_ptr<PlayerAgent>(new StriverPolicy());
  if (name == "grandparent") return std::unique_ptr<PlayerAgent>(new GrandparentPolicy());
  if (name == "bigfamily") return std::unique_ptr<PlayerAgent>(new BigFamilyPolicy());
  if (name == "hermit") return std::unique_ptr<PlayerAgent>(new HermitPolicy());
  if (name == "omens") return std::unique_ptr<PlayerAgent>(new OmensPolicy());
  if (name == "grudge") return std::unique_ptr<PlayerAgent>(new GrudgePolicy());
  if (name == "looper") return std::unique_ptr<PlayerAgent>(new LooperPolicy());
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

void DarerPolicy::onDay(PlayerApi& api) {
  World& w = api.world();
  if (age(w, api.self()) < fromAge_ || api.riskCooldownDaysLeft() > 0) return;
  // The friend who dares you: the closest living contact.
  const PersonId me = api.self().id;
  PersonId darer = kNone;
  double best = -2;
  for (PersonId c : w.contacts(me)) {
    const Opinion* o = w.opinion(me, c);
    if (o && w.person(c).alive() && o->affinity > best) { best = o->affinity; darer = c; }
  }
  if (darer != kNone) api.takeRisk("Went over the Falls in a barrel", 1.0, "the_falls", darer);
}

void StriverPolicy::takeTurn(PlayerApi& api) {
  World& w = api.world();
  api.setLifestyle(1.0);
  api.setEducationEffort(10.0); // clamped by the sim
  api.setWorkPerformance(1.0);
  const int week = (w.today / kDaysPerWeek) % kWeeksPerYear;
  if (week % 13 == 0) api.spendOnBuilding(250.0);
  if (week == 30 && api.careerLevel() > 0 && api.self().ageYears(w.today) > 50) api.quitJob();
  FamilyPolicy::takeTurn(api);
}

// True if one of `me`'s children's children is born today.
static bool grandchildBornToday(const World& w, const Person& me) {
  for (PersonId c : me.children)
    for (PersonId g : w.person(c).children)
      if (w.person(g).birthDay == w.today) return true;
  return false;
}

void GrandparentPolicy::onDay(PlayerApi& api) {
  const World& w = api.world();
  if (api.riskCooldownDaysLeft() == 0 && grandchildBornToday(w, api.self()))
    api.takeRisk("Fell from the mill roof", 1.0); // may create a person: nothing held after
}

void HermitPolicy::takeTurn(PlayerApi& api) {
  if (!api.keepsToSelf()) api.keepToYourself(true); // SIM-22: townsfolk mostly leave you be
  api.takeMedicine();
  api.setLifestyle(1.0);
}

int HermitPolicy::chooseLifeEvent(const World& w, const LifeEventOffer& offer) {
  for (size_t i = 0; i < offer.choiceIds.size(); ++i) {
    const std::string& id = offer.choiceIds[i];
    if (offer.eventId == "elder_choose_epitaph" && id.size() > 5 && id.compare(id.size() - 5, 5, "_none") == 0)
      return int(i);
  }
  return PlayerAgent::chooseLifeEvent(w, offer);
}

void OmensPolicy::takeTurn(PlayerApi& api) {
  World& w = api.world();
  if (age(w, api.self()) >= 8) {
    // Two more friendly calls a week on the people you like most.
    const PersonId me = api.self().id;
    std::vector<std::pair<double, PersonId>> liked;
    for (PersonId c : w.contacts(me)) {
      const Opinion* o = w.opinion(me, c);
      if (o && w.person(c).alive()) liked.emplace_back(-o->affinity, c);
    }
    std::sort(liked.begin(), liked.end());
    for (size_t i = 0; i < liked.size() && i < 2; ++i) api.befriend(liked[i].second);
  }
  CompletionistPolicy::takeTurn(api);
}

void GrudgePolicy::takeTurn(PlayerApi& api) {
  World& w = api.world();
  if (age(w, api.self()) >= 14 && (w.today / kDaysPerWeek) % 4 == 0) {
    // Insult the contact you like least: enemies remember you for lives.
    const PersonId me = api.self().id;
    PersonId worst = kNone;
    double low = 2;
    for (PersonId c : w.contacts(me)) {
      const Opinion* o = w.opinion(me, c);
      if (o && w.person(c).alive() && !w.closeKin(me, c) && o->affinity < low) { low = o->affinity; worst = c; }
    }
    if (worst != kNone) api.insult(worst);
  }
  OmensPolicy::takeTurn(api);
}

int GrudgePolicy::chooseBirth(const World& w, const std::vector<PersonId>& mothers) {
  const Soul& s = w.soul(w.playerSoul);
  auto hate = [&](PersonId p) {
    double worst = 0;
    if (p == kNone) return worst;
    for (const Memory& m : w.person(p).memories)
      if (std::find(s.incarnations.begin(), s.incarnations.end(), m.subject) != s.incarnations.end())
        worst = std::min(worst, m.impression);
    return worst;
  };
  int best = 0;
  double bestHate = 0;
  for (size_t i = 0; i < mothers.size(); ++i) {
    const Person& m = w.person(mothers[i]);
    const double h = std::min(hate(m.id), hate(m.partner));
    if (h < bestHate) { bestHate = h; best = int(i); }
  }
  return best;
}

void LooperPolicy::onDay(PlayerApi& api) {
  const World& w = api.world();
  const Person& me = api.self();
  if (api.riskCooldownDaysLeft() > 0) return;
  bool due = grandchildBornToday(w, me);
  if (me.sex == Sex::Male)
    for (PersonId c : me.children) due = due || w.person(c).birthDay == w.today;
  if (due) api.takeRisk("Fell from the mill roof", 1.0); // may create a person: nothing held after
}

void FuzzPolicy::takeTurn(PlayerApi& api) {
  World& w = api.world();
  const int n = int(w.people.size());
  for (int i = 0; i < 6 && api.alive(); ++i) {
    // Two draws, two statements (never two draws in one expression).
    const int verb = w.rng.range(0, 21);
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
      case 14: {
        static const double odd[] = {0.0, 1.0, -1.0, 1e300, -1e300, 0.5, std::numeric_limits<double>::quiet_NaN(),
                                     std::numeric_limits<double>::infinity()};
        const double v = odd[size_t(u) % 8];
        switch (t % 4) {
          case 0: api.setLifestyle(v); break;
          case 1: api.setEducationEffort(v); break;
          case 2: api.setWorkPerformance(v); break;
          default: api.spendOnBuilding(v); break;
        }
        break;
      }
      case 15: api.quitJob(); break;
      case 16: {
        static const char* ids[] = {"first_child_born_in_house", "house_to_person", "savings_split", "savings_to_person",
                                    "to_enemy_nothing", "keepsake", "epitaph_request", "no_fuss", "bogus_clause"};
        std::vector<WillClause> will;
        will.push_back({ids[size_t(u) % 9], t, kNone});
        if (u % 3 == 0) will.push_back({ids[size_t(t) % 9], u, kNone});
        api.writeWill(will);
        break;
      }
      case 17: api.writeEpitaph(u % 5 == 0 ? std::string(5000, 'x') : (u % 5 == 1 ? std::string() : "Here, briefly.")); break;
      case 18: {
        static const char* places[] = {"the_falls", "quarry_lake", "", "nowhere"};
        const double danger = (u % 7 == 0) ? std::numeric_limits<double>::quiet_NaN() : double(u % 11) / 8.0 - 0.1;
        api.takeRisk("fuzz dare", danger, places[size_t(t) % 4], u % 2 ? t : kNone);
        break;
      }
      case 19: {
        const BuildingId b = BuildingId(int(u) % int(w.buildings.size() + 2) - 1);
        sim_ ? sim_->setBuildingPlanText(b, std::string(size_t(t) % 3000, 'p')) : void();
        break;
      }
      case 20: { const auto kids = api.unbornChildren(); (void)kids; (void)api.careerLevel(); (void)api.riskDeathChance(double(u) / 100.0); } break;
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
int FuzzPolicy::chooseLifeEvent(const World& w, const LifeEventOffer& offer) {
  const uint64_t r = mix(uint64_t(w.today) * 13 + offer.choiceIds.size());
  if (r % 5 == 0) return int(offer.choiceIds.size()) + 3; // out of range on purpose
  if (offer.choiceIds.empty()) return -1;
  return int(r % (offer.choiceIds.size() + 1)) - 1;
}

int FuzzPolicy::chooseBirth(const World& w, const std::vector<PersonId>& m) {
  if (m.empty()) return -1;
  return int(mix(uint64_t(w.today)) % (m.size() + 1)) - 1; // -1 = leave it to fate
}

} // namespace qa
