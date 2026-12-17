#include "ItsHistory/Simulation.h"

#include "Systems.h"
#include "DetMath.h"
#include "NarrativeText.h"

#include <algorithm>
#include <cmath>

namespace ih {

Simulation::Simulation(const SimConfig& cfg, uint64_t seed)
    : world_(new World(cfg, seed)), api_(new PlayerApi(*this)) {}

Simulation::~Simulation() = default;

void Simulation::generateTown() { sys::generateTown(*world_); }

bool Simulation::loadNarrative(const NarrativeSources& src, std::string& error) {
  std::shared_ptr<NarrativeBank> bank(new NarrativeBank());
  if (!sys::loadNarrativeBank(*bank, src, world_->cfg, error)) return false;
  world_->narrative = bank;
  return true;
}

std::vector<std::pair<std::string, std::string>> Simulation::lifeEventGaps() const {
  std::vector<std::pair<std::string, std::string>> out;
  if (world_->narrative)
    for (const auto& e : world_->narrative->events)
      if (!e.live) out.emplace_back(e.id, e.notLiveWhy);
  return out;
}

std::vector<std::pair<std::string, std::string>> Simulation::achievementRuleGaps() const {
  std::vector<std::pair<std::string, std::string>> out;
  if (world_->narrative)
    for (const auto& r : world_->narrative->achievementRules)
      if (!r.live) out.emplace_back(r.name, r.notLiveWhy);
  return out;
}

int Simulation::achievementRuleCount() const {
  return world_->narrative ? int(world_->narrative->achievementRules.size()) : 0;
}

int Simulation::lifeEventCount() const { return world_->narrative ? int(world_->narrative->events.size()) : 0; }

std::string Simulation::gossipLine(FactId fact, PersonId teller) {
  std::string out;
  if (teller != kNone && (teller < 0 || teller >= PersonId(world_->people.size()))) teller = kNone;
  return sys::narrGossip(*world_, fact, teller, out) ? out : std::string();
}

SoulId Simulation::startRun(PlayerAgent* agent) {
  World& w = *world_;
  w.agent = agent;
  Soul s;
  s.id = SoulId(w.souls.size());
  w.souls.push_back(s);
  w.playerSoul = s.id;
  RebirthPlan plan;
  plan.active = true;
  plan.soul = s.id;
  plan.deathDay = w.today;
  plan.earliestBirth = w.today;
  plan.latestBirth = w.today + w.cfg.reincarnation.maxGapYears * kDaysPerYear;
  w.rebirth = plan;
  w.runState = RunState::Afterlife;
  resolveAfterlife();
  return s.id;
}

void Simulation::stepDay() {
  World& w = *world_;
  w.today += 1;
  sys::dailyLife(w);
  if (w.runState == RunState::Alive && w.agent && api_->alive()) w.agent->onDay(*api_);
  if (w.today % kDaysPerWeek == 0) weekly();
}

void Simulation::step() {
  do {
    stepDay();
  } while (world_->today % kDaysPerWeek != 0);
}

void Simulation::weekly() {
  World& w = *world_;
  if (w.today % w.playerActionPeriodDays() == 0) w.playerActionsUsed = 0; // SIM-34
  w.refreshLiving();
  if (w.runState == RunState::Alive && w.agent && api_->alive()) w.agent->takeTurn(*api_);
  sys::weeklyTownLife(w); // before the life events: this week's calendar and weather
  sys::weeklyLifeEvents(w);
  sys::weeklyOmens(w);
  sys::weeklyViolence(w);
  sys::weeklySocial(w);
  sys::weeklyEconomy(w);
  sys::weeklyBuildings(w);
  sys::deliverDeadLetters(w);
  sys::weeklyAfterlife(w);
  w.refreshLiving();
  if (w.today % kDaysPerYear == 0) {
    sys::yearlySocial(w);
    sys::heritageListing(w);
    sys::yearlyTown(w);
    sys::yearlyLegacy(w);
    sys::yearlyCulture(w);
    sys::yearlyRecognition(w);
    sys::yearlyAchievements(w);
    sys::updateWealthRank(w);
    if (w.playerSoul != kNone) sys::achievementHook(w, "yearly", w.soul(w.playerSoul).current, kNone);
    w.refreshLiving();
  }
  sys::checkExtinction(w);
}

void Simulation::stepYears(int years) {
  for (int i = 0; i < years * kWeeksPerYear; ++i) step();
}

bool Simulation::resolveAfterlife() {
  while (world_->runState == RunState::Afterlife) step();
  return world_->runState == RunState::Alive;
}

// --- PlayerApi -------------------------------------------------------------

World& PlayerApi::world() { return sim_.world(); }

Person& PlayerApi::self() {
  World& w = sim_.world();
  return w.person(w.soul(w.playerSoul).current);
}

bool PlayerApi::alive() const {
  const World& w = sim_.world();
  if (w.playerSoul == kNone) return false;
  const PersonId cur = w.soul(w.playerSoul).current;
  return cur != kNone && w.person(cur).alive();
}

int PlayerApi::actionsLeft() const {
  return std::max(0, sim_.world().cfg.player.actionsPerPeriod - sim_.world().playerActionsUsed);
}

int PlayerApi::actionsRefillInDays() const {
  const World& w = sim_.world();
  const Day period = w.playerActionPeriodDays();
  const Day into = ((w.today % period) + period) % period;
  return int(period - into);
}

bool PlayerApi::spend() {
  if (!alive() || actionsLeft() <= 0) return false;
  sim_.world().playerActionsUsed++;
  return true;
}

static bool validTarget(World& w, PersonId self, PersonId t) {
  return t >= 0 && t != self && t < PersonId(w.people.size()) && w.person(t).alive(); // QA-01: any negative id
}

bool PlayerApi::befriend(PersonId t) {
  World& w = world();
  if (!alive() || !validTarget(w, self().id, t) || !spend()) return false;
  sys::interact(w, self().id, t, w.cfg.social.affinityStep * 2.0);
  return true;
}

bool PlayerApi::insult(PersonId t) {
  World& w = world();
  if (!alive() || !validTarget(w, self().id, t) || !spend()) return false;
  const PersonId me = self().id;
  sys::interact(w, me, t, -w.cfg.social.affinityStep * 4.0);
  const FactId f = w.addFact(FactKind::Insult, 0.3, simLine("fact.insulted", {textPerson("name", me), textPerson("other", t)}),
                             w.nameOf(me) + " insulted " + w.nameOf(t), {me, t}, w.playerSoul);
  w.witness(f);
  w.soul(w.playerSoul).ledger.insults++;
  w.soul(w.playerSoul).life.insults++;
  return true;
}

bool PlayerApi::flirt(PersonId t) {
  World& w = world();
  if (!alive() || !validTarget(w, self().id, t) || !spend()) return false;
  const PersonId me = self().id;
  sys::interact(w, me, t, w.cfg.social.affinityStep);
  if (sys::romanticallyEligible(w, w.person(me), w.person(t))) {
    const auto& rc = w.cfg.romance;
    Opinion& mine = w.touch(me, t);
    Opinion& theirs = w.touch(t, me);
    mine.romance = sys::clamp01(mine.romance + rc.romanceStep * 2);
    if (theirs.affinity >= rc.attractionMinAffinity)
      theirs.romance = sys::clamp01(theirs.romance + rc.romanceStep * 2 * (0.5 + w.person(t).traits.romanticism));
    if (mine.romance >= rc.courtingThreshold && theirs.romance >= rc.courtingThreshold) {
      const uint64_t key = World::pairKey(me, t);
      if (!w.courtships.count(key)) w.courtships[key] = Courtship{w.today, kNone};
    }
  }
  return true;
}

bool PlayerApi::sabotage(PersonId a, PersonId b) {
  World& w = world();
  if (!alive()) return false;
  const PersonId me = self().id;
  if (!validTarget(w, me, a) || !validTarget(w, me, b) || a == b) return false;
  const Opinion* ka = w.opinion(me, a);
  const Opinion* kb = w.opinion(me, b);
  if ((!ka || ka->familiarity < 0.25) && (!kb || kb->familiarity < 0.25)) return false; // you must know them
  if (!spend()) return false;
  const auto& pc = w.cfg.player;
  const SoulId sid = w.playerSoul;
  World::SabotageHeat& heat = w.sabotageHeat[World::pairKey(a, b)];
  if (w.today - heat.last > kDaysPerYear) heat.repeats = 0;
  const double effect = 1.0 / (1.0 + heat.repeats * pc.sabotageRepeatResistance);
  heat.repeats++;
  heat.last = w.today;
  for (auto pr : {std::make_pair(a, b), std::make_pair(b, a)}) {
    Opinion& o = w.touch(pr.first, pr.second);
    o.romance = sys::clamp01(o.romance - pc.sabotageRomanceHit * effect);
    o.affinity = sys::clamp11(o.affinity - pc.sabotageAffinityHit * effect);
  }
  w.soul(sid).ledger.sabotages++;
  w.soul(sid).life.sabotages++;
  auto it = w.courtships.find(World::pairKey(a, b));
  if (it != w.courtships.end()) it->second.sabotagedBy = sid;
  if (w.person(a).partner == b) {
    const double aff = std::min(w.touch(a, b).affinity, w.touch(b, a).affinity);
    const double chance = (pc.sabotageBreakupChance + (aff < 0 ? 0.2 : 0.0)) * effect;
    if (w.rng.chance(chance)) sys::breakBond(w, a, b, sid, true);
  }
  // Getting caught: the victims learn who did it, and the town hears.
  const double sharp = (w.person(a).traits.intelligence + w.person(b).traits.intelligence) * 0.5;
  if (w.rng.chance(pc.sabotageCaughtBase * (0.5 + sharp))) {
    for (PersonId v : {a, b}) {
      Opinion& o = w.touch(v, me);
      o.affinity = sys::clamp11(o.affinity - 0.35);
      o.familiarity = sys::clamp01(o.familiarity + 0.1);
      w.touch(me, v);
    }
    const FactId f = w.addFact(FactKind::Sabotage, 0.6,
                               simLine("fact.caught_spreading_rumors",
                                       {textPerson("name", me), textPerson("other", a), textPerson("third", b)}),
                               w.nameOf(me) + " was caught spreading rumors about " + w.nameOf(a) + " and " + w.nameOf(b),
                               {me, a, b}, sid);
    w.witness(f);
  }
  return true;
}

bool PlayerApi::canDiscuss(FactId f) const {
  if (!alive()) return false;
  const World& w = sim_.world();
  return w.knows(w.soul(w.playerSoul).current, f);
}

bool PlayerApi::tellFact(PersonId t, FactId f) {
  World& w = world();
  if (!alive() || !validTarget(w, self().id, t) || !canDiscuss(f)) return false;
  if (!spend()) return false;
  w.learn(t, f, KnowledgeSource::Told);
  w.soul(w.playerSoul).life.factsTold++;
  w.soul(w.playerSoul).ledger.factsTold++;
  sys::interact(w, self().id, t, w.cfg.social.affinityStep * 0.5);
  // Setting the Record Straight: the teller of a wrong story about a past self
  // hears, from you, something about that self you read in a record.
  KnowledgeSource src = KnowledgeSource::Told;
  for (const auto& k : self().knowledge)
    if (k.fact == f) src = k.source;
  if (src == KnowledgeSource::Read || src == KnowledgeSource::PublicRecord) {
    Soul& s = w.soul(w.playerSoul);
    for (PersonId subject : w.fact(f).actors) {
      const uint64_t key = (uint64_t(uint32_t(t)) << 32) | uint32_t(subject);
      auto at = std::lower_bound(s.lifeWrongStories.begin(), s.lifeWrongStories.end(), key);
      if (at == s.lifeWrongStories.end() || *at != key) continue;
      s.lifeWrongStories.erase(at);
      s.life.recordsCorrected++;
      s.ledger.recordsCorrected++;
      break;
    }
  }
  return true;
}

bool PlayerApi::introduce(PersonId a, PersonId b) {
  World& w = world();
  const PersonId me = alive() ? self().id : kNone;
  if (me == kNone || a == b || !validTarget(w, me, a) || !validTarget(w, me, b)) return false;
  if (!w.person(a).present() || !w.person(b).present()) return false;
  // You can only introduce people you have met.
  if (!w.opinion(me, a) || !w.opinion(me, b)) return false;
  if (w.person(a).keepsToSelf || w.person(b).keepsToSelf) return false;
  // Already a couple, or already engaged: nothing to introduce.
  if (w.person(a).partner == b || w.person(b).partner == a) return false;
  for (const Wedding& wd : w.weddings)
    if ((wd.a == a && wd.b == b) || (wd.a == b && wd.b == a)) return false;
  if (!spend()) return false;
  sys::interact(w, a, b, w.cfg.social.affinityStep);
  auto& made = w.soul(w.playerSoul).lifeIntroductions;
  const uint64_t key = World::pairKey(a, b);
  auto at = std::lower_bound(made.begin(), made.end(), key);
  if (at == made.end() || *at != key) made.insert(at, key);
  return true;
}

RecordId PlayerApi::writeDiary(const std::string& text) {
  World& w = world();
  if (!alive()) return kNone;
  Person& me = self();
  if (me.household == kNone || w.household(me.household).home == kNone) return kNone;
  if (!spend()) return kNone;
  // A diary holds what you lived and chose to write down.
  std::vector<FactId> facts;
  for (size_t i = me.knowledge.size(); i-- > 0 && facts.size() < 12;) {
    const Fact& f = w.fact(me.knowledge[i].fact);
    if (me.knowledge[i].source == KnowledgeSource::Lived && f.significance >= 0.3) facts.push_back(f.id);
  }
  const FactId diaryFact = w.addFact(FactKind::Diary, 0.15, simLine("fact.kept_diary", {textPerson("name", me.id)}),
                                     w.nameOf(me.id) + " kept a diary", {me.id}, w.playerSoul);
  w.learn(me.id, diaryFact, KnowledgeSource::Lived);
  facts.push_back(diaryFact);
  w.soul(w.playerSoul).ledger.diariesWritten++;
  w.soul(w.playerSoul).life.diariesWritten++;
  return w.addRecord(RecordKind::Diary, me.id, me.id, w.household(me.household).home, text, facts);
}

RecordId PlayerApi::writeDeadLetter(const std::string& text, int deliverYear) {
  World& w = world();
  if (!alive() || !spend()) return kNone;
  const Person& me = self();
  std::vector<FactId> facts;
  for (const auto& k : me.knowledge) facts.push_back(k.fact);
  std::stable_sort(facts.begin(), facts.end(),
                   [&](FactId a, FactId b) { return w.fact(a).significance > w.fact(b).significance; });
  if (facts.size() > 20) facts.resize(20);
  const RecordId r = w.addRecord(RecordKind::DeadLetter, me.id, me.id, w.townHall, text, facts);
  // QA-04: clamp first, so a huge year can't overflow into a day in the past.
  const int64_t first = w.cfg.town.startYear, last = first + w.cfg.knowledge.deadLetterMaxYears;
  const int64_t year = std::min<int64_t>(std::max<int64_t>(deliverYear, first), last);
  w.record(r).deliverOn = Day((year - first) * kDaysPerYear);
  w.record(r).addressedSoul = w.playerSoul;
  return r;
}

bool PlayerApi::readRecord(RecordId id) {
  World& w = world();
  if (!alive() || id < 0 || id >= RecordId(w.records.size())) return false;
  const Record& r = w.record(id);
  if (r.destroyed || r.condition < w.cfg.knowledge.recordLegibleBelowCondition) return false;
  if (r.kind == RecordKind::DeadLetter && !r.delivered) return false; // sealed
  // Private papers in a house: only for whoever lives there, or anyone once it is abandoned.
  const BuildingId at = r.location;
  if (at != kNone && w.building(at).kind == BuildingKind::House) {
    const HouseholdId occ = w.building(at).occupant;
    if (occ != kNone && occ != self().household) return false;
  }
  if (id == w.soul(w.playerSoul).almanac) // SIM-26: this life's own Almanac
    for (auto& o : w.soul(w.playerSoul).omens) o.readInAlmanac = true;
  if (sys::isPastSelf(w, w.playerSoul, r.author)) // written by a hand that was once yours
    w.soul(w.playerSoul).life.pastRecordsRead++;
  const bool publicRecord = r.location == w.townHall || r.kind == RecordKind::Headstone;
  for (FactId f : r.facts)
    w.learn(self().id, f, publicRecord ? KnowledgeSource::PublicRecord : KnowledgeSource::Read);
  sys::HookCtx ctx;
  ctx.record = id;
  sys::achievementHook(w, "readRecord", self().id, w.record(id).subject, ctx);
  return true;
}

static bool validPerson(const World& w, PersonId p) { return p >= 0 && p < PersonId(w.people.size()); }

Story PlayerApi::tellStory(PersonId teller, size_t memoryIndex, bool volunteered) {
  World& w = world();
  Story s;
  if (!validPerson(w, teller) || memoryIndex >= w.person(teller).memories.size()) return s;
  const Memory m = w.person(teller).memories[memoryIndex];
  const PersonId subject = m.subject;
  s.exists = true;
  s.teller = teller;
  s.subject = subject;
  s.impression = m.impression;
  s.hops = m.hops;
  s.truth = w.reputation(subject);
  s.wrong = (s.impression >= 0) != (s.truth >= 0) && std::fabs(s.impression - s.truth) > 0.5;
  const char* verdict = m.impression > 0.5    ? "a saint"
                        : m.impression > 0.15 ? "a decent sort"
                        : m.impression > -0.15 ? "nobody special"
                        : m.impression > -0.5  ? "trouble"
                                               : "a monster";
  s.text = w.nameOf(teller) + " says " + w.nameOf(subject) + " was " + verdict;
  if (m.toldBy != kNone) s.text += " (as " + w.nameOf(m.toldBy) + " told it)";
  const PersonId me = self().id;
  std::string told;
  const bool authored = sys::narrStory(w, teller, me, m, volunteered, told);
  if (authored) s.text = told;
  // Hearing a story is a conversation: you get to know the teller.
  sys::interact(w, me, teller, 0.0);
  for (FactId f : m.facts) {
    if (!authored) s.text += ". " + w.fact(f).text;
    w.learn(me, f, KnowledgeSource::Told);
  }
  // The character now carries the story, one retelling further from the truth.
  bool had = false;
  for (const auto& mine : w.person(me).memories) had = had || mine.subject == subject;
  if (!had && subject != me) {
    Memory heard = m;
    heard.hops = m.hops + 1;
    heard.toldBy = teller;
    heard.strength = m.strength * w.cfg.knowledge.storyRetention;
    heard.formedOn = w.today;
    w.person(me).memories.push_back(heard);
  }
  if (sys::isPastSelf(w, w.playerSoul, subject)) {
    if (m.hops > 0) w.soul(w.playerSoul).life.pastStoriesHeard++; // from someone who never met you
    if (s.wrong) {
      sys::grant(w, w.playerSoul, "Wrong About Me");
      // Setting the Record Straight: remember who told it, until it's answered.
      auto& told = w.soul(w.playerSoul).lifeWrongStories;
      const uint64_t key = (uint64_t(uint32_t(teller)) << 32) | uint32_t(subject);
      auto at = std::lower_bound(told.begin(), told.end(), key);
      if (at == told.end() || *at != key) told.insert(at, key);
    }
  }
  sys::HookCtx ctx;
  ctx.storySubject = subject;
  ctx.storyTeller = teller;
  sys::achievementHook(w, "hearStory", self().id, teller, ctx);
  return s;
}

Story PlayerApi::hearStory(PersonId teller, PersonId subject) {
  World& w = world();
  if (!alive() || !validPerson(w, teller) || !validPerson(w, subject) || teller == self().id) return Story{};
  if (!w.person(teller).alive()) return Story{};
  // You can only ask about someone you have heard of in this life.
  const PersonId me = self().id;
  bool heardOf = false;
  for (const auto& k : self().knowledge) {
    const auto& actors = w.fact(k.fact).actors;
    if (std::find(actors.begin(), actors.end(), subject) != actors.end()) {
      heardOf = true;
      break;
    }
  }
  for (const auto& m : w.person(me).memories) heardOf = heardOf || m.subject == subject;
  if (!heardOf) return Story{};
  const auto& mems = w.person(teller).memories;
  for (size_t i = 0; i < mems.size(); ++i)
    if (mems[i].subject == subject) return tellStory(teller, i, false);
  return Story{};
}

Story PlayerApi::hearStoryFrom(PersonId teller) {
  World& w = world();
  if (!alive() || !validPerson(w, teller) || teller == self().id || !w.person(teller).alive()) return Story{};
  const auto& mems = w.person(teller).memories;
  if (mems.empty()) return Story{};
  size_t best = 0;
  for (size_t i = 1; i < mems.size(); ++i)
    if (mems[i].strength * (0.3 + std::fabs(mems[i].impression)) >
        mems[best].strength * (0.3 + std::fabs(mems[best].impression)))
      best = i;
  return tellStory(teller, best, true);
}

void PlayerApi::visitHeadstone(RecordId id) {
  World& w = world();
  if (!alive() || id < 0 || id >= RecordId(w.records.size())) return;
  const Record& r = w.record(id);
  if (r.kind != RecordKind::Headstone || r.destroyed) return;
  if (r.condition >= w.cfg.knowledge.recordLegibleBelowCondition)
    for (FactId f : r.facts) w.learn(self().id, f, KnowledgeSource::PublicRecord);
  if (sys::isPastSelf(w, w.playerSoul, r.subject)) {
    w.soul(w.playerSoul).life.pastHeadstonesVisited++;
    sys::grant(w, w.playerSoul, "Here Lies Me");
  }
  sys::HookCtx ctx;
  ctx.record = id;
  sys::achievementHook(w, "visitHeadstone", self().id, w.record(id).subject, ctx);
}

bool PlayerApi::actOnPastLife(FactId f, const std::vector<PersonId>& witnessesIn) {
  World& w = world();
  if (!alive() || f < 0 || f >= FactId(w.facts.size()) || canDiscuss(f)) return false; // using what you know is fine
  const Soul& s = w.soul(w.playerSoul);
  if (!std::binary_search(s.pastLifeFacts.begin(), s.pastLifeFacts.end(), f)) return false;
  // QA-03: a slip is an action like any other.
  if (!spend()) return false;
  Person& me = self();
  // QA-02: each witness counts once (and never yourself).
  std::vector<PersonId> witnesses;
  for (PersonId v : witnessesIn)
    if (validTarget(w, me.id, v) && std::find(witnesses.begin(), witnesses.end(), v) == witnesses.end())
      witnesses.push_back(v);
  // A crowd doesn't make one slip stranger than a few people would.
  const size_t counted = std::min<size_t>(std::max<size_t>(1, witnesses.size()),
                                          size_t(std::max(1, w.cfg.knowledge.slipMaxWitnessesCounted)));
  me.uncanny += w.cfg.knowledge.slipWitnessSuspicion * double(counted);
  const FactId slip = w.addFact(FactKind::Slip, 0.5, simLine("fact.slip", {textPerson("name", me.id)}),
                                w.nameOf(me.id) + " knew something they had no way of knowing",
                                {me.id}, w.playerSoul);
  w.witness(slip, witnesses);
  for (PersonId v : witnesses) {
    Opinion& o = w.touch(v, me.id);
    o.affinity = sys::clamp11(o.affinity + (w.person(v).traits.kindness > 0.6 ? 0.03 : -0.05));
    o.familiarity = sys::clamp01(o.familiarity + 0.05);
    w.touch(me.id, v);
  }
  w.soul(w.playerSoul).ledger.slips++;
  w.soul(w.playerSoul).life.slips++;
  if (self().uncanny >= 1.0) sys::grant(w, w.playerSoul, "Old Soul");
  sys::HookCtx ctx;
  ctx.witnesses = int(witnesses.size());
  sys::achievementHook(w, "actOnPastLife", self().id, witnesses.empty() ? kNone : witnesses[0], ctx);
  return true;
}

double PlayerApi::medicineCost() const {
  const World& w = sim_.world();
  const auto& hc = w.cfg.health;
  return hc.medicineCourseCost * (w.clinicOpen ? 1.0 : hc.noClinicMedicineCostFactor);
}

bool PlayerApi::takeMedicine() {
  if (!alive()) return false;
  World& w = world();
  const auto& hc = w.cfg.health;
  Person& me = self();
  if (me.medicineUntil != kNone && me.medicineUntil - w.today > hc.medicineRenewDays) return false; // still on a course
  const double cost = medicineCost();
  if (!std::isfinite(cost) || cost < 0.0) return false; // a broken config never pays the player
  if (me.household == kNone || me.household >= HouseholdId(w.households.size())) return false;
  Household& hh = w.household(me.household);
  if (hh.dissolved || hh.wealth < cost) return false;
  if (!spend()) return false;
  hh.wealth -= cost;
  me.medicineUntil = w.today + hc.playerMedicineDays;
  return true;
}

void PlayerApi::die(const std::string& cause, bool bySuicide) {
  if (!alive()) return;
  World& w = world();
  const PersonId me = self().id;
  sys::kill(w, me, cause, bySuicide ? DeathKind::Suicide : DeathKind::Accident);
  w.refreshLiving();
}

static double riskChanceFor(const World& w, double danger) {
  const double d = !(danger > 0.0) ? 0.0 : (danger > 1.0 ? 1.0 : danger); // NaN -> 0
  return w.cfg.health.deathChanceAtFullDanger * det::powi(d, std::max(1, w.cfg.health.riskDangerExponent));
}

static int riskCooldownLeft(const World& w) {
  if (w.playerRiskDay == kNone) return 0;
  const int left = w.playerRiskDay + std::max(1, w.cfg.health.riskCooldownDays) - w.today;
  return left > 0 ? left : 0;
}

int PlayerApi::riskCooldownDaysLeft() const { return riskCooldownLeft(sim_.world()); }

double PlayerApi::riskDeathChance(double danger) const { return riskChanceFor(sim_.world(), danger); }

// Who dared you, when the game doesn't say: your closest living friend of about
// your age (both ways at social.friendThreshold), or nobody. No dice.
static PersonId dareFriend(const World& w, PersonId me) {
  const double t = w.cfg.social.friendThreshold;
  const double myAge = w.person(me).ageYears(w.today);
  PersonId best = kNone;
  double bestAffinity = -2.0;
  for (PersonId c : w.contacts(me)) {
    const Person& o = w.person(c);
    if (c == me || !o.present() || std::fabs(o.ageYears(w.today) - myAge) > w.cfg.health.dareFriendMaxAgeGap) continue;
    const Opinion* mine = w.opinion(me, c);
    const Opinion* theirs = w.opinion(c, me);
    if (!mine || !theirs || mine->affinity < t || theirs->affinity < t) continue;
    if (mine->affinity > bestAffinity || (mine->affinity == bestAffinity && c < best)) {
      best = c;
      bestAffinity = mine->affinity;
    }
  }
  return best;
}

bool PlayerApi::takeRisk(const std::string& what, double danger, const std::string& place, PersonId daredBy) {
  if (!alive()) return false;
  World& w = world();
  if (riskCooldownLeft(w) > 0) return false; // one risk a season
  w.playerRiskDay = w.today;
  const PersonId me = self().id;
  // A dare at a place is remembered: who put you up to it, and where.
  if (!place.empty()) {
    // A darer the game names must be someone here and alive; otherwise nobody
    // (never a stand-in). Only when the game names nobody does the sim pick.
    if (daredBy == kNone) daredBy = dareFriend(w, me);
    else if (!validTarget(w, me, daredBy)) daredBy = kNone;
  } else {
    daredBy = kNone;
  }
  if (!w.rng.chance(riskChanceFor(w, danger))) {
    if (!place.empty()) {
      std::string where = place;
      std::replace(where.begin(), where.end(), '_', ' ');
      const TextRef ref =
          daredBy != kNone
              ? simLine("fact.dare_lived_dared", {textPerson("name", me), textKey("place", where), textPerson("other", daredBy)})
              : simLine("fact.dare_lived", {textPerson("name", me), textKey("place", where)});
      const FactId f = w.addFact(FactKind::Town, 0.3, ref,
                                 w.nameOf(me) + " took a dare at " + where +
                                     (daredBy != kNone ? " (" + w.nameOf(daredBy) + " dared them)" : "") + " and lived",
                                 daredBy != kNone ? std::vector<PersonId>{me, daredBy} : std::vector<PersonId>{me},
                                 w.playerSoul);
      w.witness(f);
    }
    return false;
  }
  if (!self().hasFlag("riskDeath")) self().flags.push_back("riskDeath"); // the player's own dare
  self().deathPlace = place;
  self().daredBy = daredBy;
  sys::kill(w, me, what, DeathKind::Accident);
  w.refreshLiving();
  return true;
}

void PlayerApi::setLifestyle(double healthScore) {
  if (!alive()) return;
  self().lifestyle = healthScore == healthScore ? sys::clamp01(healthScore) : 0.5; // NaN -> ordinary
}

void PlayerApi::keepToYourself(bool on) {
  if (!alive()) return;
  self().keepsToSelf = on;
}

bool PlayerApi::keepsToSelf() const {
  if (!alive()) return false;
  const World& w = sim_.world();
  return w.person(w.soul(w.playerSoul).current).keepsToSelf;
}

void PlayerApi::setEducationEffort(double m) {
  if (!alive()) return;
  const auto& k = world().cfg.career;
  if (!(m == m)) m = 1.0; // NaN -> ordinary
  self().educationEffort = m < k.educationEffortMin ? k.educationEffortMin : (m > k.educationEffortMax ? k.educationEffortMax : m);
}

void PlayerApi::setWorkPerformance(double perf) {
  if (!alive()) return;
  self().workPerformance = perf == perf ? sys::clamp01(perf) : -1.0; // NaN -> judged from traits
}

int PlayerApi::careerLevel() const {
  if (!alive()) return 0;
  const World& w = sim_.world();
  return sys::careerLevelOf(w, w.person(w.soul(w.playerSoul).current));
}

namespace {
// Pay `amount` from a household (negative = a refund). False, and nothing
// changes, if it is gone, the amount isn't finite, or it can't afford it.
bool spendFrom(World& w, HouseholdId id, double amount) {
  if (id < 0 || id >= HouseholdId(w.households.size()) || !std::isfinite(amount)) return false;
  Household& h = w.households[size_t(id)];
  if (h.dissolved || h.members.empty()) return false;
  if (amount > 0.0 && h.wealth < amount) return false;
  if (!std::isfinite(h.wealth - amount)) return false; // an absurd refund
  h.wealth -= amount;
  return true;
}
} // namespace

bool PlayerApi::spendOnBuilding(double amount) {
  if (!alive() || self().household == kNone) return false;
  return spendFrom(world(), self().household, amount);
}

bool Simulation::spendForHousehold(HouseholdId household, double amount) {
  return spendFrom(world(), household, amount);
}

bool PlayerApi::buyLot(BuildingId building, double price) {
  World& w = world();
  if (!alive() || self().household == kNone) return false;
  if (building < 0 || building >= BuildingId(w.buildings.size())) return false;
  if (!std::isfinite(price) || price < 0.0) price = w.cfg.economy.defaultLotPrice;
  Building& b = w.buildings[size_t(building)];
  if (b.kind != BuildingKind::House || b.occupant != kNone || b.owner != kNone) return false;
  if (sys::stageOf(w, b) != BuildingStage::EmptyLot) return false;
  const HouseholdId hh = self().household;
  if (w.households[size_t(hh)].wealth < price) return false;
  w.households[size_t(hh)].wealth -= price;
  w.treasury += price;
  b.owner = hh;
  const PersonId me = self().id;
  const FactId f = w.addFact(FactKind::Building, 0.3,
                             simLine("fact.bought_lot", {textPerson("name", me), textBuilding("place", int32_t(b.id))}),
                             w.nameOf(me) + " bought the empty lot at " + b.name, {me},
                             w.playerSoul);
  w.witness(f);
  w.addRecord(RecordKind::Deed, me, kNone, w.townHall,
              simLine("record.deed_lot",
                      {textBuilding("place", int32_t(b.id)), textPerson("name", me), textDay("year", w.today)}),
              "Deed: the lot at " + b.name + " to " + w.nameOf(me) + ", " + w.yearLabel() + ".", {f});
  return true;
}

bool PlayerApi::startBusiness(BuildingId building) {
  World& w = world();
  if (!alive() || self().household == kNone) return false;
  if (building < 0 || building >= BuildingId(w.buildings.size())) return false;
  if (self().ageYears(w.today) < w.cfg.population.adultAge) return false;
  Building& b = w.buildings[size_t(building)];
  if (b.kind != BuildingKind::Workplace || b.open || b.workplaceDef < 0) return false;
  const BuildingStage st = sys::stageOf(w, b);
  if (st == BuildingStage::Ruin || st == BuildingStage::EmptyLot) return false;
  const HouseholdId hh = self().household;
  const double cost = w.cfg.economy.startBusinessCost;
  if (w.households[size_t(hh)].wealth < cost) return false;
  if (!spend()) return false;
  w.households[size_t(hh)].wealth -= cost;
  w.treasury += cost;
  const PersonId me = self().id;
  b.open = true;
  b.foundedBy = me;
  b.foundedPopulation = w.population();
  Person& p = self();
  p.workplace = building;
  if (p.careerWorkplace != building) {
    p.careerWorkplace = building;
    p.careerLevel = 1; // the owner starts at the first rung like any hire
    p.careerSince = w.today;
  }
  const FactId f = w.addFact(FactKind::Town, 0.6,
                             simLine("fact.reopened_business", {textPerson("name", me), textBuilding("place", int32_t(b.id))}),
                             w.nameOf(me) + " opened " + b.name + " again", {me}, w.playerSoul);
  w.witness(f);
  return true;
}

bool PlayerApi::moveHome(BuildingId building) {
  World& w = world();
  if (!alive() || self().household == kNone) return false;
  if (building < 0 || building >= BuildingId(w.buildings.size())) return false;
  const HouseholdId hh = self().household;
  Building& b = w.buildings[size_t(building)];
  if (b.kind != BuildingKind::House || b.owner != hh || b.occupant != kNone) return false;
  sim_.markBuilt(building); // the player built it back, if it was down
  sys::moveHousehold(w, hh, building);
  return true;
}

HouseholdId Simulation::lotOwner(BuildingId building) const {
  const World& w = *world_;
  if (building < 0 || building >= BuildingId(w.buildings.size())) return kNone;
  const Building& b = w.buildings[size_t(building)];
  return b.owner != kNone ? b.owner : b.occupant;
}

void Simulation::markBuilt(BuildingId building) {
  World& w = *world_;
  if (building < 0 || building >= BuildingId(w.buildings.size())) return;
  Building& b = w.buildings[size_t(building)];
  const BuildingStage st = sys::stageOf(w, b);
  if (b.kind != BuildingKind::House || (st != BuildingStage::EmptyLot && st != BuildingStage::Ruin)) return;
  if (st == BuildingStage::EmptyLot) { // a new house on the lot: no longer the listed one (SIM-17)
    b.listed = false;
    b.listedOn = kNone;
  }
  b.condition = 100.0;
  b.builtOn = w.today;
}

std::string Simulation::buildingPlanText(BuildingId building) const {
  const World& w = *world_;
  if (building < 0 || building >= BuildingId(w.buildings.size())) return std::string();
  return w.buildings[size_t(building)].planText;
}

void Simulation::setBuildingPlanText(BuildingId building, const std::string& text) {
  World& w = *world_;
  if (building < 0 || building >= BuildingId(w.buildings.size()) || text.size() > kMaxBuildingPlanBytes) return;
  w.buildings[size_t(building)].planText = text;
}

RecordId PlayerApi::writeWill(const std::vector<WillClause>& clauses) {
  World& w = world();
  if (!alive() || actionsLeft() <= 0) return kNone;
  const PersonId me = self().id;
  if (self().ageYears(w.today) < w.cfg.population.adultAge) return kNone;
  std::vector<WillClause> will;
  if (!sys::checkWill(w, me, clauses, will) || !spend()) return kNone;
  return sys::fileWill(w, me, will);
}

bool PlayerApi::writeEpitaph(const std::string& text) {
  World& w = world();
  if (!alive()) return false;
  Person& me = self();
  if (me.ageYears(w.today) < w.cfg.population.elderAge) return false;
  if (text.size() > size_t(std::max(0, w.cfg.legacy.maxEpitaphChars))) return false;
  if (text.find_first_not_of(" \t\r\n") == std::string::npos) return false;
  me.epitaph = text;
  return true;
}

bool PlayerApi::applyForJob(BuildingId at) {
  if (!alive() || actionsLeft() <= 0) return false;
  if (!sys::applyForJob(world(), self().id, at)) return false;
  spend();
  return true;
}

bool PlayerApi::quitJob() {
  if (!alive() || self().workplace == kNone || !spend()) return false;
  World& w = world();
  Person& me = self();
  const BuildingId was = me.workplace;
  me.workplace = kNone;
  me.careerLevel = 0;
  me.careerWorkplace = kNone;
  me.jobBarredUntil = w.today + w.cfg.career.jobBarDays;
  const FactId f = w.addFact(FactKind::Town, 0.25,
                             simLine("fact.quit", {textPerson("name", me.id), textBuilding("place", int32_t(was))}),
                             w.nameOf(me.id) + " quit " + w.building(was).name, {me.id}, w.playerSoul);
  w.witness(f);
  return true;
}

std::vector<UnbornChild> PlayerApi::unbornChildren() const {
  std::vector<UnbornChild> out;
  if (!alive()) return out;
  const World& w = sim_.world();
  const PersonId me = w.soul(w.playerSoul).current;
  for (PersonId id : w.living) {
    const Person& p = w.person(id);
    if (p.pregnancyDue == kNone) continue;
    if (id == me || p.pregnancyFather == me) out.push_back(UnbornChild{id, p.pregnancyFather, p.pregnancyDue});
  }
  std::stable_sort(out.begin(), out.end(), [](const UnbornChild& a, const UnbornChild& b) { return a.dueDay < b.dueDay; });
  return out;
}

bool PlayerApi::takeRisk(const std::string& what) {
  return takeRisk(what, world().cfg.health.plainRiskDanger);
}

std::vector<NotebookEntry> PlayerApi::notebook() const {
  std::vector<NotebookEntry> out;
  const World& w = sim_.world();
  if (w.playerSoul == kNone) return out;
  const Soul& s = w.soul(w.playerSoul);
  const PersonId cur = s.current;
  if (cur != kNone)
    for (const auto& k : w.person(cur).knowledge) out.push_back({k.fact, true, k.source, w.fact(k.fact).text});
  for (FactId f : s.pastLifeFacts)
    if (cur == kNone || !w.knows(cur, f)) out.push_back({f, false, KnowledgeSource::Lived, w.fact(f).text});
  return out;
}

Echoes PlayerApi::echoes() const {
  Echoes e;
  const World& w = sim_.world();
  if (w.playerSoul == kNone) return e;
  const SoulId sid = w.playerSoul;
  const Soul& s = w.soul(sid);
  for (PersonId id : w.living)
    for (const auto& m : w.person(id).memories)
      if (sys::isPastSelf(w, sid, m.subject)) e.rememberers.push_back({id, m.subject, m.impression, m.strength, m.hops});
  for (const auto& r : w.records) {
    if (r.destroyed || r.condition < w.cfg.knowledge.recordLegibleBelowCondition) continue;
    if (!sys::isPastSelf(w, sid, r.subject) && !sys::isPastSelf(w, sid, r.author)) continue;
    (r.kind == RecordKind::Headstone ? e.headstones : e.records).push_back(r.id);
  }
  for (const auto& h : s.homes) {
    if (h.incarnation == s.current) continue;
    const Building& b = w.building(h.building);
    if (b.generation != h.generation || sys::stageOf(w, b) == BuildingStage::EmptyLot) continue;
    if (std::find(e.homes.begin(), e.homes.end(), h.building) == e.homes.end()) e.homes.push_back(h.building);
  }
  for (PersonId id : w.living)
    for (PersonId past : s.incarnations)
      if (past != s.current && w.isDescendantOf(id, past, 10)) {
        e.livingDescendants.push_back(id);
        break;
      }
  return e;
}

bool livesInPastHome(const World& w, SoulId soul) {
  if (soul < 0 || soul >= SoulId(w.souls.size())) return false;
  return sys::livesInPastHome(w, soul);
}

} // namespace ih
