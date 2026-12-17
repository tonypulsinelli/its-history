// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
//
// How a day is planned, in three passes over people in id order:
//   1. Commitments: sleep, sickness, the town's events (funerals, weddings,
//      new babies), work or school, church on the rest day.
//   2. Free time: each person fills the gaps with weighted choices (a meal at
//      the diner, errands, a stroll, the porch, a friend's kitchen). Social
//      choices invite a friend who is still free, or join friends already out,
//      which is how groups form.
//   3. Finishing: walking time between places, infants carried by a parent,
//      moods (a feud enemy in the same group makes for a sour face).
#include "ItsHistoryNPC/Planner.h"

#include "ItsHistoryNPC/Behaviour.h"
#include "Hash.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace ihnpc {

using namespace detail;

const DayPlan* TownDay::planOf(Id person) const {
  auto it = std::lower_bound(plans.begin(), plans.end(), person,
                             [](const DayPlan& p, Id id) { return p.person < id; });
  return (it != plans.end() && it->person == person) ? &*it : nullptr;
}

namespace {

struct Sched {
  const Person* p = nullptr;
  int wake = 0, bed = kMinutesPerDay;
  bool sick = false;
  Mood mood = Mood::Neutral;
  Id home = kNone;
  std::vector<Block> blocks; // commitments and free-time choices (not sleep/home filler)
};

struct Ctx {
  const Town& town;
  const Tuning& t;
  std::map<Id, const Place*> places;
  std::map<Id, size_t> who; // person id -> index in scheds
  std::vector<Sched> scheds;
  std::vector<Gathering> gatherings;
  bool restDay = false;
  Ctx(const Town& tw, const Tuning& tu) : town(tw), t(tu) {}

  const Place* place(Id id) const {
    auto it = places.find(id);
    return it == places.end() ? nullptr : it->second;
  }
  Sched* sched(Id person) {
    auto it = who.find(person);
    return it == who.end() ? nullptr : &scheds[it->second];
  }
  Role roleOf(Id id) const {
    const Place* pl = place(id);
    return pl ? pl->role : Role::Street;
  }
};

int roundTo5(double minutes) { return int(minutes / 5.0 + 0.5) * 5; }

bool overlaps(const Block& b, int s, int e) { return b.start < e && s < b.end; }

bool clashes(const Sched& s, int a, int b) {
  for (const Block& k : s.blocks) if (overlaps(k, a, b)) return true;
  return false;
}

bool isFree(const Sched& s, int a, int b) {
  if (a < s.wake || b > s.bed || a >= b) return false;
  return !clashes(s, a, b);
}

int minutes(double hours) { return int(hours * 60.0 + 0.5); }

// Blocks by start, ties by end, so every standard library orders them alike.
void sortBlocks(std::vector<Block>& v) {
  std::sort(v.begin(), v.end(), [](const Block& x, const Block& y) { return x.start != y.start ? x.start < y.start : x.end < y.end; });
}

// Add a block, keeping only the parts that don't collide with what's already there.
void addAround(Sched& s, Block b, int minBlock) {
  std::vector<Block> parts{b};
  for (const Block& k : s.blocks) {
    std::vector<Block> next;
    for (const Block& part : parts) {
      if (!overlaps(k, part.start, part.end)) { next.push_back(part); continue; }
      if (part.start < k.start) { Block l = part; l.end = k.start; next.push_back(l); }
      if (part.end > k.end) { Block r = part; r.start = k.end; next.push_back(r); }
    }
    parts.swap(next);
  }
  for (const Block& part : parts) if (part.end - part.start >= minBlock) s.blocks.push_back(part);
}

// Open today? Without weekdays every played day is a working day.
bool openOn(const Ctx& c, const RoleHours* h) {
  if (!h) return true; // roles without hours (Home, Street) are always open
  if (h->role == Role::School) {
    // The season when it opens (seasons pass inside a year-long played day).
    size_t s = size_t(seasonAt(c.town.cal, c.t.planMinute(h->open))) & 3u;
    if (s < c.t.schoolSeasons.size() && c.t.schoolSeasons[s] != '1') return false;
  }
  if (!c.t.weekdays) return true;
  const int weekday = c.town.cal.weekday;
  return weekday >= 0 && weekday < int(h->days.size()) && h->days[size_t(weekday)] == '1';
}

bool openAt(const Ctx& c, Role r, int a, int b) {
  const RoleHours* h = c.t.hoursFor(r);
  if (!h) return true;
  if (!openOn(c, h)) return false;
  int o = c.t.planMinute(h->open);
  int cl = c.t.planMinute(h->close);
  if (cl <= o) cl += kMinutesPerDay; // closes after midnight
  return a >= o && b <= cl;
}

bool usable(const Place* pl) { return pl && pl->standing && pl->open; }

const Tie* tieTo(const Person& p, Id other) {
  auto it = std::lower_bound(p.ties.begin(), p.ties.end(), other, [](const Tie& t, Id id) { return t.other < id; });
  return (it != p.ties.end() && it->other == other) ? &*it : nullptr;
}

bool isPrincipal(const TownEvent& e, Id id) {
  for (Id x : e.principals) if (x == id) return true;
  return false;
}

double lerp(double a, double b, double t) { return a + (b - a) * t; }

// The place of `role` this person uses: the nearest to home, ties broken by id.
Id pickPlace(const Ctx& c, Role role, const Sched& s) {
  const Place* home = c.place(s.home);
  Id best = kNone;
  double bestD = 0;
  for (const Place& pl : c.town.places) {
    if (pl.role != role || !usable(&pl)) continue;
    double dx = home ? pl.x - home->x : 0.0, dy = home ? pl.y - home->y : 0.0;
    double d = dx * dx + dy * dy;
    if (best == kNone || d < bestD || (d == bestD && pl.id < best)) { best = pl.id; bestD = d; }
  }
  return best;
}

// `room` > 0: only reuse a gathering that still has room for that many
// (social groups); 0: everyone at the same event shares one.
int gatheringFor(Ctx& c, Activity act, Id place, int start, int end, int room = 0) {
  for (size_t g = 0; g < c.gatherings.size(); ++g) {
    const Gathering& x = c.gatherings[g];
    if (room > 0 && int(x.members.size()) + room > c.t.maxGroup) continue;
    if (x.act == act && x.place == place && x.start == start && x.end == end) return int(g);
  }
  Gathering g;
  g.act = act; g.place = place; g.start = start; g.end = end;
  c.gatherings.push_back(g);
  return int(c.gatherings.size()) - 1;
}

void joinGathering(Ctx& c, int g, Id person) {
  std::vector<Id>& m = c.gatherings[size_t(g)].members;
  auto it = std::lower_bound(m.begin(), m.end(), person);
  if (it == m.end() || *it != person) m.insert(it, person);
}

bool grown(Stage s) { return s == Stage::Teen || s == Stage::Adult || s == Stage::Elder; }

// --- pass 1: commitments ------------------------------------------------------

void planSleep(Ctx& c, Sched& s) {
  const Person& p = *s.p;
  const StageRhythm& r = c.t.rhythmFor(p.stage);
  Roll roll(p.seed, uint64_t(c.town.cal.dayIndex), kSaltWake);
  double wj = roll.signedNext();
  double bj = roll.signedNext();
  double wake = r.wake + wj * r.wakeJitter - (p.conscientiousness - 0.5) * c.t.wakeConscientiousness;
  if (c.restDay) wake += r.restDayLie;
  double bed = r.bed + bj * r.bedJitter;
  s.wake = std::max(0, c.t.planMinute(wake));
  int b = int(bed * 60.0 + 0.5) - int(c.t.dayStartHour * 60.0 + 0.5);
  s.bed = std::min(kMinutesPerDay, std::max(s.wake + minutes(c.t.minAwakeHours), b));
}

void planSickness(Ctx& c, Sched& s) {
  const Person& p = *s.p;
  if (p.stage == Stage::Infant) return;
  Roll roll(p.seed, uint64_t(c.town.cal.dayIndex), kSaltSick);
  double chance = c.t.sickChance * (0.5 + p.frailty) * (p.stage == Stage::Elder ? 1.0 + c.t.sickElderBonus : 1.0);
  double r = roll.next();
  if (r >= chance) return;
  s.sick = true;
  double go = roll.next();
  if (go >= c.t.sickClinicChance) return;
  Id clinic = pickPlace(c, Role::Clinic, s);
  if (clinic == kNone) return;
  int start = std::max(s.wake + minutes(c.t.eventWakeMargin), c.t.planMinute(c.t.sickClinicHour));
  Block b;
  b.start = start; b.end = start + minutes(c.t.sickClinicHours); b.act = Activity::Clinic; b.place = clinic;
  if (isFree(s, b.start, b.end) && openAt(c, Role::Clinic, b.start, b.end)) s.blocks.push_back(b);
}

void planEvents(Ctx& c, Sched& s) {
  const Person& p = *s.p;
  for (size_t e = 0; e < c.town.events.size(); ++e) {
    const TownEvent& ev = c.town.events[e];
    const EventTuning* et = c.t.eventFor(ev.kind);
    if (!et || p.stage == Stage::Infant) continue;
    if (!eventInDay(ev)) continue; // not a real slot today
    const bool principal = isPrincipal(ev, p.id);
    bool go = principal;
    Roll roll(p.seed, uint64_t(c.town.cal.dayIndex) * 64u + e, kSaltEvent);
    double r = roll.next();
    if (!go) {
      // The closest tie to the subject or any principal decides.
      const Tie* best = tieTo(p, ev.subject);
      for (Id x : ev.principals) {
        const Tie* tt = tieTo(p, x);
        if (tt && (!best || tt->kin > best->kin || (tt->kin == best->kin && tt->affinity > best->affinity))) best = tt;
      }
      if (best && !best->feud) {
        if (best->kin) go = true;
        else if (best->affinity >= et->minAffinity && best->familiarity >= et->minFamiliarity) go = true;
        else if (best->familiarity >= et->minFamiliarity) go = r < et->acquaintance * ev.significance;
      }
      if (!go && et->everyone) go = r < et->everyoneChance;
    }
    if (!go || (s.sick && !principal)) continue;
    Block b;
    b.start = ev.startMin;
    b.end = ev.startMin + ev.durationMin;
    b.place = ev.place;
    switch (ev.kind) {
      case EventKind::Funeral: b.act = Activity::Funeral; break;
      case EventKind::Wedding: b.act = Activity::Wedding; break;
      case EventKind::Birth: b.act = principal ? Activity::AtHome : Activity::Visit; break;
      default: b.act = Activity::Socialise; break;
    }
    if (b.end > kMinutesPerDay || clashes(s, b.start, b.end)) continue;
    // Up early or late for it.
    if (b.start < s.wake) s.wake = std::max(0, b.start - minutes(c.t.eventWakeMargin));
    if (b.end > s.bed) s.bed = std::min(kMinutesPerDay, b.end + minutes(c.t.bedMargin));
    b.gathering = gatheringFor(c, b.act == Activity::AtHome ? Activity::Visit : b.act, ev.place, b.start, b.end);
    joinGathering(c, b.gathering, p.id);
    s.blocks.push_back(b);
  }
}

void planWork(Ctx& c, Sched& s) {
  const Person& p = *s.p;
  if (s.sick || p.work == kNone || p.stage == Stage::Infant) return;
  const Place* w = c.place(p.work);
  if (!usable(w)) return;
  const bool pupil = w->role == Role::School && (p.stage == Stage::Child || p.stage == Stage::Teen);
  if (!pupil && (p.stage == Stage::Child || p.age >= c.t.retireAge)) return;
  const RoleHours* h = c.t.hoursFor(w->role);
  if (!h || !openOn(c, h)) return;
  Roll roll(p.seed, uint64_t(c.town.cal.dayIndex), kSaltShift);
  double j = roll.signedNext();
  double startHour = h->open + (pupil ? 0.0 : j * h->shiftJitter);
  // Not planMinute: a shift starting before the day does (an early diner cook) is clamped, not wrapped.
  int start = int(startHour * 60.0 + 0.5) - int(c.t.dayStartHour * 60.0 + 0.5);
  int len = roundTo5(h->shiftHours * 60.0);
  Block b;
  b.start = std::max(0, start); // an early shift is trimmed to the day, not moved
  b.end = std::min(kMinutesPerDay, start + len);
  if (b.end - b.start < minutes(c.t.minBlockMinutes / 60.0)) return;
  b.act = pupil ? Activity::School : Activity::Work;
  b.place = p.work;
  // Get up in time for it; stay up after a late shift.
  int walk = travelMinutes(c.town, c.t, s.home, p.work, p.stage);
  const int up = minutes(c.t.workWakeMargin), late = minutes(c.t.bedMargin);
  if (b.start - walk - up < s.wake) s.wake = std::max(0, b.start - walk - up);
  if (b.end + walk + late > s.bed) s.bed = std::min(kMinutesPerDay, b.end + walk + late);
  // Lunch out on a long day shift.
  double lunch = roll.next();
  int ls = c.t.planMinute(c.t.lunchHour), le = ls + roundTo5(c.t.lunchHours * 60.0);
  Id diner = pickPlace(c, Role::Diner, s);
  if (!pupil && w->role != Role::Diner && len >= 360 && lunch < c.t.lunchOutChance && diner != kNone &&
      b.start + 120 <= ls && b.end >= le + 120) { // at least two hours of work either side
    Block m;
    m.start = ls; m.end = le; m.act = Activity::Meal; m.place = diner;
    Block a = b, z = b;
    a.end = ls;
    z.start = le;
    const int mb = minutes(c.t.minBlockMinutes / 60.0);
    addAround(s, a, mb);
    if (isFree(s, m.start, m.end)) s.blocks.push_back(m);
    addAround(s, z, mb);
    return;
  }
  addAround(s, b, minutes(c.t.minBlockMinutes / 60.0));
}

void planWorship(Ctx& c, Sched& s) {
  const Person& p = *s.p;
  const bool daily = !c.t.weekdays; // no week: a short morning service every played day
  if ((!c.restDay && !daily) || s.sick || p.stage == Stage::Infant) return;
  Id church = pickPlace(c, Role::Church, s);
  if (church == kNone) return;
  // Families go together: devotion is mostly the household's, a little the person's.
  double family = unitOf(hash3(uint64_t(int64_t(s.home)) + 7u, 0, kSaltFamily));
  double own = unitOf(hash3(p.seed, 0, kSaltDevotion));
  double devotion = family * c.t.familyDevotion + own * (1.0 - c.t.familyDevotion);
  double chance = c.t.churchBase + (p.stage == Stage::Elder ? c.t.churchElderBonus : 0.0) + p.grief * c.t.churchGriefBonus;
  if (daily) chance *= c.t.serviceScale;
  if (devotion >= chance) return;
  Block b;
  b.start = c.t.planMinute(daily ? c.t.serviceHour : c.t.churchHour);
  b.end = b.start + roundTo5((daily ? c.t.serviceHours : c.t.churchHours) * 60.0);
  b.act = Activity::Worship;
  b.place = church;
  if (clashes(s, b.start, b.end) || b.end > s.bed) return;
  if (b.start < s.wake) s.wake = std::max(0, b.start - minutes(c.t.eventWakeMargin) / 2); // up early for it
  b.gathering = gatheringFor(c, Activity::Worship, church, b.start, b.end);
  joinGathering(c, b.gathering, p.id);
  s.blocks.push_back(b);
}

void planPregnancy(Ctx& c, Sched& s) {
  const Person& p = *s.p;
  if (!p.pregnant || s.sick) return;
  Roll roll(p.seed, uint64_t(c.town.cal.dayIndex), kSaltPregnant);
  if (roll.next() >= c.t.pregnantClinicChance) return;
  Id clinic = pickPlace(c, Role::Clinic, s);
  if (clinic == kNone) return;
  Block b;
  b.start = c.t.planMinute(c.t.pregnantClinicHour);
  b.end = b.start + minutes(c.t.pregnantClinicHours);
  b.act = Activity::Clinic;
  b.place = clinic;
  if (isFree(s, b.start, b.end) && openAt(c, Role::Clinic, b.start, b.end)) s.blocks.push_back(b);
}

// --- pass 2: free time ----------------------------------------------------------

bool stageIn(StageMask m, Stage s) { return (m & stageBit(s)) != 0; }

// Is plan minute `m` after dark (Tuning::darkHour for the season, till dawn)?
bool darkAt(const Ctx& c, int m) {
  double h = c.t.dayStartHour + double(m) / 60.0;
  while (h >= 24.0) h -= 24.0;
  const double dark = c.t.darkHour.v[size_t(seasonAt(c.town.cal, m)) & 3u];
  return h >= dark || h < c.t.dayStartHour;
}

double weightOf(const Ctx& c, const FreeActivity& f, const Person& p, int startMinute) {
  double w = f.weight * f.season.v[size_t(seasonAt(c.town.cal, startMinute)) & 3u];
  if (darkAt(c, startMinute)) w *= f.darkMul;
  w *= lerp(1.0, f.rainMul, c.town.cal.weather.rain);
  w *= lerp(1.0, f.snowMul, c.town.cal.weather.snow);
  w *= 1.0 + f.sociability * (p.sociability - 0.5) * 2.0;
  w *= 1.0 + f.grief * p.grief;
  if (c.restDay) w *= f.restDayMul;
  return w > 0.0 ? w : 0.0;
}

// The friend to share an activity with: free for the whole stretch, not an enemy.
Id pickFriend(Ctx& c, const Sched& s, const FreeActivity& f, int a, int b, Roll& roll) {
  const Person& p = *s.p;
  Id best = kNone;
  double bestScore = 0.0;
  double preferPartner = roll.next();
  for (const Tie& t : p.ties) {
    if (t.feud || t.affinity <= 0.0) continue;
    Sched* o = c.sched(t.other);
    if (!o || o->p->player || o->sick || o->p->stage == Stage::Infant || !stageIn(f.stages, o->p->stage)) continue;
    // Children play with children; grown-ups don't invite children out.
    bool kidP = p.stage == Stage::Child, kidO = o->p->stage == Stage::Child;
    if (kidP != kidO) continue;
    if (!isFree(*o, a, b)) continue;
    double score = t.affinity * t.familiarity + (t.kin ? c.t.friendKinBonus : 0.0);
    if (score < c.t.friendMinScore) continue;
    double jitter = unitOf(hash3(p.seed, uint64_t(t.other) * 131u + uint64_t(c.town.cal.dayIndex), kSaltFriend));
    score += jitter * c.t.friendJitter;
    // Partners go first on most days, whatever the scores.
    bool first = t.other == p.partner && preferPartner < c.t.partnerShare;
    bool bestFirst = best != kNone && best == p.partner && preferPartner < c.t.partnerShare;
    if (best == kNone || (first && !bestFirst) || (first == bestFirst && score > bestScore)) { best = t.other; bestScore = score; }
  }
  return best;
}

// Friends already out somewhere this person could join: for as long as the
// friend is actually there.
// The free activity a gathering counts as, if this person may do it now.
int eligibleAs(const Ctx& c, const Gathering& x, const Person& p, const std::vector<int>& picks) {
  const Role role = c.roleOf(x.place);
  for (size_t k = 0; k < c.t.free.size(); ++k) {
    const FreeActivity& f = c.t.free[k];
    if (f.act != x.act || f.role != role || !(f.stages & stageBit(p.stage)) || picks[k] >= f.maxPerDay) continue;
    return int(k);
  }
  return -1;
}

bool tryJoin(Ctx& c, Sched& s, int a, int b, Roll& roll, std::vector<int>& picks) {
  const Person& p = *s.p;
  double r = roll.next();
  if (r >= c.t.joinChance) return false;
  const int window = minutes(c.t.joinWindowMinutes / 60.0);
  for (size_t g = 0; g < c.gatherings.size(); ++g) {
    const Gathering& x = c.gatherings[g];
    if (x.act != Activity::Socialise && x.act != Activity::Play && x.act != Activity::Stroll && x.act != Activity::Meal) continue;
    if (int(x.members.size()) >= c.t.maxGroup) continue;
    if (x.start > a + window || x.end < a + window) continue;
    const int as = eligibleAs(c, x, p, picks);
    if (as < 0) continue;
    bool enemyThere = false;
    Id friendId = kNone;
    int fs = 0, fe = 0;
    for (Id m : x.members) {
      const Tie* t = tieTo(p, m);
      if (!t) continue;
      if (t->feud) enemyThere = true;
      const Sched* o = c.sched(m);
      if (!o || o->p->stage == Stage::Infant || (o->p->stage == Stage::Child) != (p.stage == Stage::Child)) continue;
      if (friendId != kNone || t->affinity * t->familiarity < c.t.friendMinScore) continue;
      for (const Block& fb : o->blocks) {
        if (fb.gathering == int(g)) { friendId = m; fs = fb.start; fe = fb.end; break; }
      }
    }
    if (friendId == kNone || enemyThere) continue;
    int js = std::max(a, fs), je = std::min(b, fe);
    if (je - js < window || js > a + window || !isFree(s, js, je)) continue;
    if (c.roleOf(x.place) != Role::Street && !openAt(c, c.roleOf(x.place), js, je)) continue;
    Block k;
    k.start = js; k.end = je; k.act = x.act; k.place = x.place; k.gathering = int(g);
    k.with = friendId;
    joinGathering(c, int(g), p.id);
    s.blocks.push_back(k);
    ++picks[size_t(as)];
    return true;
  }
  return false;
}

void planFree(Ctx& c, Sched& s) {
  const Person& p = *s.p;
  if (p.stage == Stage::Infant) return;
  const int minFree = roundTo5(c.t.minFreeHours * 60.0);
  // Free stretches between commitments.
  std::vector<Block> sorted = s.blocks;
  sortBlocks(sorted);
  std::vector<std::pair<int, int>> gaps;
  int cur = s.wake;
  for (const Block& b : sorted) {
    if (b.start > cur) gaps.emplace_back(cur, std::min(b.start, s.bed));
    cur = std::max(cur, b.end);
  }
  if (s.bed > cur) gaps.emplace_back(cur, s.bed);

  Roll roll(p.seed, uint64_t(c.town.cal.dayIndex), kSaltFree);
  std::vector<int> picks(c.t.free.size(), 0);
  for (const auto& gap : gaps) {
    int t = gap.first;
    const int end = gap.second;
    // Leave a margin to walk to whatever comes next.
    while (end - t >= minFree) {
      if (tryJoin(c, s, t, end, roll, picks)) {
        int last = t;
        for (const Block& b : s.blocks) if (b.start >= t && b.start < end) last = std::max(last, b.end);
        t = last;
        continue;
      }
      // Weighted choice among what's possible now.
      double total = 0.0;
      std::vector<std::pair<size_t, double>> opts;
      for (size_t k = 0; k < c.t.free.size(); ++k) {
        const FreeActivity& f = c.t.free[k];
        if (!stageIn(f.stages, p.stage) || picks[k] >= f.maxPerDay) continue;
        int from = c.t.planMinute(f.fromHour);
        int to = c.t.planMinute(f.toHour);
        if (f.toHour - c.t.dayStartHour >= 24.0) to = kMinutesPerDay;
        if (t < from || t >= to) continue;
        if (f.act == Activity::Mourn && p.grievingFor == kNone && p.stage != Stage::Elder) continue;
        if ((f.role == Role::Home || f.act == Activity::Visit) && s.home == kNone && f.act != Activity::Visit) continue;
        if (f.role != Role::Home && f.role != Role::Street && pickPlace(c, f.role, s) == kNone) continue;
        double w = weightOf(c, f, p, t);
        if (w <= 0.0) continue;
        total += w;
        opts.emplace_back(k, w);
      }
      double pick = roll.next() * total;
      const FreeActivity* f = nullptr;
      for (const auto& o : opts) {
        if (pick < o.second) { f = &c.t.free[o.first]; ++picks[o.first]; break; }
        pick -= o.second;
      }
      if (!f && !opts.empty()) { f = &c.t.free[opts.back().first]; ++picks[opts.back().first]; }
      double d = roll.next();
      int len = f ? roundTo5((f->minHours + (f->maxHours - f->minHours) * d) * 60.0) : minFree;
      len = std::min(len, end - t);
      if (end - t - len < minFree) len = end - t; // don't leave a sliver
      if (!f || f->act == Activity::AtHome) { t += len; continue; } // home filler comes in pass 3

      Block b;
      b.start = t; b.end = t + len; b.act = f->act;
      if (f->role == Role::Home) b.place = s.home;
      else if (f->role == Role::Street) b.place = kNone;
      else b.place = pickPlace(c, f->role, s);
      if (f->role != Role::Home && f->role != Role::Street && !openAt(c, f->role, b.start, b.end)) { t += len; continue; }
      if (f->act == Activity::Mourn) b.with = p.grievingFor;

      if (f->companion) {
        Id fr = pickFriend(c, s, *f, b.start, b.end, roll);
        Sched* o = fr != kNone ? c.sched(fr) : nullptr;
        if (f->act == Activity::Visit) {
          // Calling on a friend: at their home, and they're home for it.
          if (!o || o->home == kNone || o->home == s.home) { t += len; continue; }
          b.place = o->home;
        }
        if (o) {
          b.with = fr;
          b.gathering = gatheringFor(c, f->act, b.place, b.start, b.end, 2);
          joinGathering(c, b.gathering, p.id);
          joinGathering(c, b.gathering, fr);
          Block ob = b;
          ob.with = p.id;
          if (f->act == Activity::Visit) ob.act = Activity::Visit; // hosting
          o->blocks.push_back(ob);
        } else if (f->act == Activity::Socialise && f->role == Role::Park) {
          b.act = Activity::Stroll; // nobody to meet: a walk in the park
        }
        if (!o && (f->act == Activity::Socialise || f->act == Activity::Meal || f->act == Activity::Stroll || f->act == Activity::Play) &&
            b.place != kNone) {
          // Out alone, but others may join.
          b.gathering = gatheringFor(c, b.act, b.place, b.start, b.end, 1);
          joinGathering(c, b.gathering, p.id);
        }
      }
      s.blocks.push_back(b);
      t = b.end;
    }
  }
}

// --- pass 3: finishing --------------------------------------------------------------

void fillAndTravel(Ctx& c, Sched& s) {
  const Person& p = *s.p;
  std::vector<Block>& v = s.blocks;
  sortBlocks(v);
  std::vector<Block> out;
  auto homeBlock = [&](int a, int b, Activity act) {
    Block h; h.start = a; h.end = b; h.act = act; h.place = s.home;
    return h;
  };
  int cur = 0;
  if (s.wake > 0) { out.push_back(homeBlock(0, s.wake, Activity::Sleep)); cur = s.wake; }
  for (const Block& b : v) {
    if (b.start > cur) out.push_back(homeBlock(cur, b.start, Activity::AtHome));
    Block k = b;
    k.start = std::max(k.start, cur);
    if (k.end > k.start) { out.push_back(k); cur = k.end; }
  }
  int bed = std::max(cur, s.bed);
  if (bed > cur) out.push_back(homeBlock(cur, bed, Activity::AtHome));
  if (bed < kMinutesPerDay) out.push_back(homeBlock(bed, kMinutesPerDay, Activity::Sleep));

  // Walking between places: taken from the end of the earlier stretch, or the
  // start of the later one when the earlier is too short.
  std::vector<Block> walked;
  for (size_t k = 0; k < out.size(); ++k) {
    if (!walked.empty()) {
      Block& prev = walked.back();
      Block next = out[k];
      Id a = prev.place == kNone ? s.home : prev.place;
      Id b = next.place == kNone ? s.home : next.place;
      bool move = prev.place != next.place;
      if (move) {
        int m = travelMinutes(c.town, c.t, a, b, p.stage);
        if (prev.place == kNone || next.place == kNone) m = int(c.t.travelMinMinutes + 0.5) + (a == b ? 0 : m / 2);
        const int slack = minutes(c.t.travelSlackMinutes / 60.0);
        int fromPrev = std::min(m, std::max(0, prev.end - prev.start - slack));
        int fromNext = std::min(m - fromPrev, std::max(0, next.end - next.start - slack));
        // Short stretches on both sides: eat into them rather than walk too fast.
        if (fromPrev + fromNext < m) fromPrev += std::min(m - fromPrev - fromNext, std::max(0, prev.end - prev.start - fromPrev - 1));
        if (fromPrev + fromNext < m) fromNext += std::min(m - fromPrev - fromNext, std::max(0, next.end - next.start - fromNext - 1));
        if (fromPrev + fromNext > 0) {
          Block tr;
          tr.act = Activity::Travel;
          tr.start = prev.end - fromPrev;
          tr.end = next.start + fromNext;
          tr.from = prev.place;
          tr.place = next.place;
          tr.with = (prev.with != kNone && prev.with == next.with) ? prev.with : kNone;
          prev.end = tr.start;
          next.start = tr.end;
          if (prev.end <= prev.start) walked.pop_back();
          walked.push_back(tr);
        }
        walked.push_back(next);
        continue;
      }
      walked.push_back(next);
      continue;
    }
    walked.push_back(out[k]);
  }
  // Merge neighbours that are the same thing.
  std::vector<Block> merged;
  for (const Block& b : walked) {
    if (b.end <= b.start) continue;
    if (!merged.empty()) {
      Block& m = merged.back();
      if (m.act == b.act && m.place == b.place && m.gathering == b.gathering && m.with == b.with && m.end == b.start) { m.end = b.end; continue; }
    }
    merged.push_back(b);
  }
  s.blocks.swap(merged);
}

// Infants go out with a parent: from the moment the parent leaves home for
// anything but work or school, until they're home again (or reach work, when
// the baby was dropped at home first: a lunch from work goes without them).
void carryInfant(Ctx& c, Sched& s) {
  const Person& p = *s.p;
  Id carers[2] = {kNone, kNone};
  int n = 0;
  for (const Tie& t : p.ties) {
    if (!t.kin || n >= 2) continue;
    Sched* o = c.sched(t.other);
    if (o && grown(o->p->stage) && o->home == s.home && !o->p->player) carers[n++] = t.other;
  }
  if (n == 0) return;
  const bool second = n == 2 && unitOf(hash3(p.seed, uint64_t(c.town.cal.dayIndex), kSaltFamily)) >= 0.5;
  Sched* carer = c.sched(carers[second ? 1 : 0]);
  if (!carer) return;
  const Id work = carer->p->work;
  std::vector<Block> mine;
  bool along = false;
  for (const Block& b : carer->blocks) {
    if (b.act == Activity::Travel && b.from == carer->home && b.place != work) along = true;
    if (b.act == Activity::Work || b.act == Activity::School || (b.act != Activity::Travel && b.place == carer->home)) along = false;
    if (b.act == Activity::Travel && work != kNone && b.place == work) along = false; // the baby stays home
    Block k;
    k.start = b.start; k.end = b.end;
    if (along) {
      k.act = Activity::Carried; k.place = b.place; k.from = b.from; k.with = carer->p->id; k.gathering = b.gathering;
    } else {
      k.act = (b.end <= s.wake || b.start >= s.bed) ? Activity::Sleep : Activity::AtHome;
      k.place = s.home;
    }
    if (b.act == Activity::Travel && b.place == carer->home) along = false; // home again after this walk
    mine.push_back(k);
  }
  std::vector<Block> merged;
  for (const Block& b : mine) {
    if (!merged.empty()) {
      Block& m = merged.back();
      if (m.act == b.act && m.place == b.place && m.from == b.from && m.with == b.with && m.gathering == b.gathering) { m.end = b.end; continue; }
    }
    merged.push_back(b);
  }
  for (Block& b : merged) if (b.gathering >= 0) joinGathering(c, b.gathering, p.id);
  s.blocks.swap(merged);
}

} // namespace

double walkMetres(const Town& town, const Tuning& t, Id from, Id to) {
  if (from == to) return 0.0;
  const Place* a = nullptr;
  const Place* b = nullptr;
  for (const Place& p : town.places) {
    if (p.id == from && !a) a = &p; // first place wins a repeated id, as in fillWalkDistances
    if (p.id == to && !b) b = &p;
  }
  if (!a || !b) return -1.0;
  if (!town.walks.empty()) {
    WalkDistance key;
    key.a = from < to ? from : to;
    key.b = from < to ? to : from;
    auto it = std::lower_bound(town.walks.begin(), town.walks.end(), key, [](const WalkDistance& x, const WalkDistance& y) {
      return x.a != y.a ? x.a < y.a : x.b < y.b;
    });
    if (it != town.walks.end() && it->a == key.a && it->b == key.b) return it->metres;
  }
  const double dx = a->x - b->x, dy = a->y - b->y;
  return std::sqrt(dx * dx + dy * dy) * t.detour;
}

int travelMinutes(const Town& town, const Tuning& t, Id from, Id to, Stage stage) {
  if (from == to) return 0;
  double m = t.travelMinMinutes;
  const double metres = walkMetres(town, t, from, to);
  if (metres >= 0.0) {
    double speed = t.rhythmFor(stage).walkSpeed;
    if (speed > 0.0) m = metres / (speed * 60.0);
  }
  if (m < t.travelMinMinutes) m = t.travelMinMinutes;
  if (m > t.travelMaxMinutes) m = t.travelMaxMinutes;
  return int(m + 0.5);
}

TownDay planDay(const Town& town, const Tuning& tuning) {
  Ctx c(town, tuning);
  c.restDay = tuning.weekdays && town.cal.weekday == tuning.restWeekday;
  for (const Place& p : town.places) c.places[p.id] = &p;
  std::vector<const Person*> order;
  for (const Person& p : town.people) order.push_back(&p);
  std::stable_sort(order.begin(), order.end(), [](const Person* a, const Person* b) { return a->id < b->id; });
  // A repeated person id plans once (the first in the town's list): one plan per person.
  order.erase(std::unique(order.begin(), order.end(), [](const Person* a, const Person* b) { return a->id == b->id; }), order.end());
  Id hall = kNone;
  for (const Place& p : town.places) if (p.role == Role::TownHall && (hall == kNone || p.id < hall)) hall = p.id;
  for (const Person* p : order) {
    Sched s;
    s.p = p;
    s.home = p->home != kNone ? p->home : hall; // lodgers spend home time near the town hall
    c.who[p->id] = c.scheds.size();
    c.scheds.push_back(s);
  }

  for (Sched& s : c.scheds) planSleep(c, s);
  for (Sched& s : c.scheds) planSickness(c, s);
  for (Sched& s : c.scheds) planEvents(c, s);
  for (Sched& s : c.scheds) planWork(c, s);
  for (Sched& s : c.scheds) planPregnancy(c, s);
  for (Sched& s : c.scheds) planWorship(c, s);
  for (Sched& s : c.scheds) planFree(c, s);
  for (Sched& s : c.scheds) if (s.p->stage != Stage::Infant) fillAndTravel(c, s);
  for (Sched& s : c.scheds) {
    if (s.p->stage != Stage::Infant) continue;
    fillAndTravel(c, s);
    carryInfant(c, s);
  }

  // Moods: the day's base mood, soured by an enemy in the same group.
  for (Sched& s : c.scheds) {
    s.mood = moodFor(town, tuning, *s.p, s.sick);
    if (s.mood != Mood::Neutral && s.mood != Mood::Happy) continue;
    bool enemy = false;
    for (const Block& b : s.blocks) {
      if (b.gathering < 0) continue;
      for (Id m : c.gatherings[size_t(b.gathering)].members) {
        const Tie* t = tieTo(*s.p, m);
        if (t && t->feud) enemy = true;
      }
    }
    if (enemy && unitOf(hash3(s.p->seed, uint64_t(town.cal.dayIndex), kSaltAngry)) < tuning.angryFeudChance) s.mood = Mood::Angry;
  }

  TownDay day;
  day.dayIndex = town.cal.dayIndex;
  day.gatherings = c.gatherings;
  for (Sched& s : c.scheds) {
    DayPlan plan;
    plan.person = s.p->id;
    plan.mood = s.mood;
    plan.blocks = s.blocks;
    day.plans.push_back(plan);
  }
  planChats(day, town, tuning);
  return day;
}

uint64_t hashTownDay(const TownDay& d) {
  uint64_t h = mix(uint64_t(d.dayIndex) + 1u);
  auto add = [&h](uint64_t v) { h = mix(h ^ (v + 0x51ED27u)); };
  for (const DayPlan& p : d.plans) {
    add(uint64_t(int64_t(p.person)));
    add(uint64_t(p.mood));
    for (const Block& b : p.blocks) {
      add(uint64_t(b.start) << 32 | uint64_t(uint32_t(b.end)));
      add(uint64_t(b.act));
      add(uint64_t(int64_t(b.place)));
      add(uint64_t(int64_t(b.from)));
      add(uint64_t(int64_t(b.with)));
      add(uint64_t(int64_t(b.gathering)));
    }
  }
  for (const Gathering& g : d.gatherings) {
    add(uint64_t(g.act));
    add(uint64_t(int64_t(g.place)));
    for (Id m : g.members) add(uint64_t(int64_t(m)));
  }
  return h;
}

std::string validate(const TownDay& d) {
  for (size_t k = 1; k < d.plans.size(); ++k)
    if (d.plans[k - 1].person >= d.plans[k].person) return "plans are not sorted by person";
  for (const DayPlan& p : d.plans) {
    std::string who = "person " + std::to_string(p.person) + ": ";
    if (p.blocks.empty()) return who + "no blocks";
    if (p.blocks.front().start != 0) return who + "day doesn't start at 0";
    if (p.blocks.back().end != kMinutesPerDay) return who + "day doesn't end at 1440";
    for (size_t k = 0; k < p.blocks.size(); ++k) {
      const Block& b = p.blocks[k];
      if (b.end <= b.start) return who + "empty block at " + std::to_string(b.start);
      if (k && p.blocks[k - 1].end != b.start) return who + "gap or overlap at " + std::to_string(b.start);
      if (b.gathering >= int(d.gatherings.size())) return who + "bad gathering";
      if (b.act == Activity::Travel && b.from == b.place) return who + "travel to the same place at " + std::to_string(b.start);
    }
  }
  return {};
}

} // namespace ihnpc
