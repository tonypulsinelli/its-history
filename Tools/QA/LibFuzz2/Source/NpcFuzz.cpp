// Libs/NPC driver: day planner, whereabouts, chats, reactions, formations,
// streets, speech banks, the tuning file and the sim adapter, fed edge inputs
// (It's History, a game by Apoth/TP).
#include "Common.h"

#include "ItsHistoryNPC/Behaviour.h"
#include "ItsHistoryNPC/Json.h"
#include "ItsHistoryNPC/Planner.h"
#include "ItsHistoryNPC/Speech.h"
#include "ItsHistoryNPC/Streets.h"
#include "ItsHistoryNPC/TownLayout.h"
#include "ItsHistoryNPC/Tuning.h"
#include "SyntheticTown.h" // Libs/NPC/Tools (read-only)
#include "FromSim.h"       // Libs/NPC/Adapters (read-only)

#include "ItsHistory/Simulation.h"
#include "Policies.h"

#include <cmath>
#include <limits>
#include <set>

namespace qa {

using namespace ihnpc;

namespace {

bool finite(double v) { return v - v == 0.0; }

std::string townRepro(int households, uint64_t seed, const std::string& extra) {
  return "synth::makeTown(" + std::to_string(households) + ", " + std::to_string(seed) + ", defaults)" + extra +
         "; planDay(town, defaults)";
}

// Everything the planner promises about a TownDay built from `town`.
void checkDay(Report& r, const Town& town, const Tuning& t, const TownDay& day, const std::string& rp,
              const char* knownInvalid = nullptr) {
  // Filed findings that explain a broken day for this input.
  std::set<Id> ids;
  for (const Person& p : town.people) ids.insert(p.id);
  if (!knownInvalid && ids.size() != town.people.size()) knownInvalid = "NPC-Q2 duplicate person ids give two plans for one id";
  if (!knownInvalid)
    for (const TownEvent& e : town.events)
      if (e.durationMin <= 0) knownInvalid = "NPC-Q5 a TownEvent with durationMin <= 0 breaks the day (overlapping blocks, gathering end < start)";
  const std::string bad = validate(day);
  r.check(bad.empty(), "planDay output passes validate(): " + bad, rp, knownInvalid);
  for (size_t i = 1; i < day.plans.size(); ++i)
    r.check(day.plans[i - 1].person < day.plans[i].person, "plans sorted by person id, one each", rp, knownInvalid);
  r.check(day.plans.size() == ids.size(), "one plan per distinct person (" + std::to_string(day.plans.size()) + " plans, " +
          std::to_string(ids.size()) + " people)", rp, knownInvalid);
  for (const DayPlan& p : day.plans)
    for (const Block& b : p.blocks)
      if (b.gathering >= 0) r.check(size_t(b.gathering) < day.gatherings.size(), "block gathering index in range", rp);
  for (size_t g = 0; g < day.gatherings.size(); ++g) {
    const Gathering& gt = day.gatherings[g];
    r.check(gt.start <= gt.end, "gathering start <= end", rp, knownInvalid);
    for (size_t k = 1; k < gt.members.size(); ++k) r.check(gt.members[k - 1] < gt.members[k], "gathering members sorted, unique", rp);
    for (const ChatTurn& c : gt.chat) {
      if (c.topic == Talk::None) continue;
      r.check(c.speaker != c.listener, "nobody talks to themselves", rp + " gathering " + std::to_string(g));
      r.check(c.start >= gt.start && c.end <= gt.end && c.start < c.end, "chat turn inside its gathering", rp);
    }
  }
  // Whereabouts every 20 minutes for every planned person.
  for (const DayPlan& p : day.plans) {
    for (int minute = -40; minute < kMinutesPerDay + 40; minute += 20) {
      const Whereabouts w = whereabouts(day, town, t, p.person, minute);
      if (!w.planned) continue;
      r.check(w.travelAlpha >= 0.0 && w.travelAlpha <= 1.0, "travelAlpha in 0..1 (" + fmt(w.travelAlpha) + ")",
              rp + "; whereabouts(" + std::to_string(p.person) + ", " + std::to_string(minute) + ")");
      r.check(w.anim != nullptr, "anim never null", rp);
      r.check(w.walkSpeedMul > 0.0 && finite(w.walkSpeedMul), "walk speed positive", rp);
    }
  }
}

void tuningChecks(Report& r, Mix& m, int scale, Tuning& shipped) {
  const Tuning d = Tuning::defaults();
  std::string text, err;
  const std::string path = std::string(QA_REPO_DIR) + "/Data/NPC/townsfolk.json";
  r.check(readFile(path, text), "read Data/NPC/townsfolk.json", path);
  if (const bool qaOk = (fromJson(text, shipped, err)); true) r.check(qaOk, "shipped townsfolk.json loads: " + err, "fromJson(" + path + ")");
  r.check(toJson(shipped) == toJson(d), "Data/NPC/townsfolk.json equals Tuning::defaults() (regenerate with --dump-config)",
          "ihnpc_tool --dump-config | diff - Data/NPC/townsfolk.json");
  {
    Tuning t2;
    r.check(fromJson(toJson(d), t2, err) && toJson(t2) == toJson(d), "tuning JSON round trip", "fromJson(toJson(defaults()))");
  }
  const char* const fixed[] = {"", "{", "[]", "{\"maxGroup\":1}", "{\"restWeekday\":9}", "{\"schoolSeasons\":\"1\"}",
                               "{\"nope\":1}", "{\"maxGroup\":2.5}", "{\"maxGroup\":1e999}", "{\"dayStartHour\":\"x\"}",
                               "{\"a\":\"\\u00\"}", "\xEF\xBB\xBF{}"};
  for (const char* f : fixed) {
    Tuning t = d;
    const std::string before = toJson(t);
    if (!fromJson(f, t, err)) r.check(toJson(t) == before, "rejected tuning leaves the old one", f);
  }
  {
    std::string deep(100000, '[');
    Tuning t;
    r.check(!fromJson(deep, t, err), "deep nesting refused", "'[' x 100000");
  }
  // Mutations of the shipped file: anything accepted must still plan a valid day.
  int planned = 0;
  for (int i = 0; i < 150 * scale; ++i) {
    const std::string mt = m.mutate(text);
    Tuning t;
    if (!fromJson(mt, t, err)) continue;
    if (++planned > 40 * scale) continue;
    const Town town = synth::makeTown(12, 7, t);
    (void)planDay(town, t);
  }
  // Clock hours fromJson accepts must give a sound day: it checks weekday,
  // group size and strings, but no hour or duration range.
  struct Case { const char* json; const char* what; };
  const Case cases[] = {
      {"{\"dayStartHour\": -1e12}", "dayStartHour -1e12"},
      {"{\"dayStartHour\": 1e999}", "dayStartHour 1e999 (inf)"},
      {"{\"roles\":[{\"role\":\"School\",\"open\":1e300,\"close\":15,\"days\":\"1111100\"}]}", "a role opening at hour 1e300"},
  };
  for (const Case& c : cases) {
    Tuning t;
    if (!fromJson(c.json, t, err)) continue;
    const ProbeResult pr = probe([t] {
      const Town town = synth::makeTown(10, 3, t);
      const TownDay day = planDay(town, t);
      if (!validate(day).empty()) std::_Exit(3);
    }, 5000);
    r.check(pr == ProbeResult::Ok || pr == ProbeResult::Skipped,
            std::string("fromJson accepts ") + c.what + " and planDay then " + (pr == ProbeResult::Crashed ? "fails validate() or crashes" : toString(pr)),
            std::string("fromJson(R\"(") + c.json + ")\"); planDay(synth::makeTown(10,3,t), t)",
            "NPC-Q1 tuning hours are not range-checked (int overflow in planMinute, invalid plans)");
  }
}

void plannerChecks(Report& r, Mix& m, int scale, const Tuning& t) {
  const int towns = 150 * scale;
  for (int i = 0; i < towns; ++i) {
    const int households = m.range(0, 30);
    const uint64_t seed = m.next() % 100000;
    Town town = synth::makeTown(households, seed, t);
    std::string extra;
    town.cal.dayIndex = m.range(-1000, 100000);
    town.cal.weekday = m.chance(0.9) ? m.range(0, 6) : m.range(-5, 20);
    town.cal.season = Season(m.range(0, 3));
    town.cal.weather.rain = m.edgeDouble(0.0, 1.0);
    town.cal.weather.snow = m.edgeDouble(0.0, 1.0);
    town.cal.townSeed = m.next();
    extra += "; cal{day " + std::to_string(town.cal.dayIndex) + ", weekday " + std::to_string(town.cal.weekday) + ", season " +
             std::to_string(int(town.cal.season)) + ", rain " + fmt(town.cal.weather.rain) + ", snow " + fmt(town.cal.weather.snow) + "}";
    // Events at real and bogus places, with real and bogus people.
    const int events = m.range(0, 3);
    for (int e = 0; e < events; ++e) {
      TownEvent ev;
      ev.kind = EventKind(m.range(0, 3));
      ev.place = town.places.empty() ? kNone : town.places[size_t(m.next() % town.places.size())].id;
      if (m.chance(0.15)) ev.place = m.range(-3, 99999);
      ev.startMin = m.chance(0.9) ? m.range(0, kMinutesPerDay - 60) : m.range(-2000, 3000);
      ev.durationMin = m.chance(0.9) ? m.range(15, 180) : m.range(-100, 3000);
      ev.subject = town.people.empty() ? kNone : town.people[size_t(m.next() % town.people.size())].id;
      for (int k = m.range(0, 3); k > 0 && !town.people.empty(); --k)
        ev.principals.push_back(town.people[size_t(m.next() % town.people.size())].id);
      ev.significance = m.edgeDouble(0.0, 1.0);
      town.events.push_back(ev);
      extra += "; event{kind " + std::to_string(int(ev.kind)) + ", place " + std::to_string(ev.place) + ", start " +
               std::to_string(ev.startMin) + ", dur " + std::to_string(ev.durationMin) + "}";
    }
    for (Person& p : town.people) {
      if (m.chance(0.05)) p.grief = m.uniform(0.0, 1.0), p.grievingFor = town.people[size_t(m.next() % town.people.size())].id;
      if (m.chance(0.03)) p.pregnant = true;
      if (m.chance(0.02)) p.player = true;
    }
    const TownDay day = planDay(town, t);
    const std::string rp = townRepro(households, seed, extra);
    checkDay(r, town, t, day, rp);
    r.check(hashTownDay(planDay(town, t)) == hashTownDay(day), "planDay deterministic", rp);
    for (int k = 0; k < 20 && !town.people.empty(); ++k) {
      const Id a = town.people[size_t(m.next() % town.people.size())].id;
      const Id b = m.chance(0.8) ? town.places[size_t(m.next() % town.places.size())].id : m.range(-5, 99999);
      const int tm = travelMinutes(town, t, a % (int(town.places.size()) + 1), b, Stage(m.range(0, 4)));
      r.check(tm >= 0, "travel minutes >= 0", rp + "; travelMinutes");
    }
  }

  {
    Town town = synth::makeTown(6, 1, t);
    TownEvent e;
    e.kind = EventKind::Funeral;
    e.place = 0;
    e.startMin = 805;
    e.durationMin = 0;
    e.subject = 1;
    e.principals = {2, 3};
    town.events.push_back(e);
    checkDay(r, town, t, planDay(town, t), "synth::makeTown(6,1); events = {Funeral at place 0, startMin 805, durationMin 0, subject 1}");
  }
  // Odd towns: no places, duplicate person ids, missing homes, infants alone,
  // the out-of-range stage, NaN traits and ages, unsorted ties.
  {
    Town town;
    Person p;
    p.id = 0;
    town.people.push_back(p);
    checkDay(r, town, t, planDay(town, t), "Town with one adult and no places");
  }
  {
    Town town = synth::makeTown(4, 1, t);
    Person dup = town.people[0];
    town.people.push_back(dup);
    const TownDay day = planDay(town, t);
    checkDay(r, town, t, day, "synth::makeTown(4,1); people.push_back(people[0]) (a duplicate id)",
             "NPC-Q2 duplicate person ids give two plans for one id");
  }
  {
    // A household of two infants and nobody else: whoever carries them.
    Town town;
    Place home;
    home.id = 0;
    home.role = Role::Home;
    town.places.push_back(home);
    for (Id k = 0; k < 2; ++k) {
      Person b;
      b.id = k;
      b.stage = Stage::Infant;
      b.age = 0.5;
      b.home = 0;
      b.seed = uint64_t(k) + 1;
      town.people.push_back(b);
    }
    const Town tw = town;
    const Tuning tt = t;
    const ProbeResult pr = probe([tw, tt] {
      const TownDay day = planDay(tw, tt);
      for (int minute = 0; minute < kMinutesPerDay; minute += 15) (void)whereabouts(day, tw, tt, 0, minute);
    }, 5000);
    r.check(pr == ProbeResult::Ok || pr == ProbeResult::Skipped, std::string("two infants alone at home: plan + whereabouts ") + toString(pr),
            "Town{home 0; infants 0 and 1 at home 0}; planDay; whereabouts(0, every 15 min)");
    if (pr == ProbeResult::Ok) checkDay(r, town, t, planDay(town, t), "Town{two infants alone at home 0}");
  }
  for (int i = 0; i < 10 * scale; ++i) {
    const int hh = m.range(1, 10);
    const uint64_t tseed = m.next() % 1000;
    Town town = synth::makeTown(hh, tseed, t);
    for (Person& p : town.people) {
      if (m.chance(0.1)) p.home = m.range(-3, 500);
      if (m.chance(0.1)) p.work = m.range(-3, 500);
      if (m.chance(0.05)) p.partner = m.range(-3, 500);
      if (m.chance(0.05)) p.sociability = m.uniform(-2.0, 3.0);
      if (m.chance(0.05)) p.frailty = m.uniform(-2.0, 3.0);
      if (m.chance(0.05)) std::reverse(p.ties.begin(), p.ties.end());
    }
    for (Place& pl : town.places) {
      if (m.chance(0.1)) pl.open = false;
      if (m.chance(0.1)) pl.standing = false;
    }
    checkDay(r, town, t, planDay(town, t), "synth town with dangling home/work/partner ids, closed and ruined places");
  }
  {
    Town town = synth::makeTown(3, 2, t);
    town.people[0].conscientiousness = std::numeric_limits<double>::quiet_NaN();
    town.people[1].age = std::numeric_limits<double>::infinity();
    const Town tw = town;
    const Tuning tt = t;
    const ProbeResult pr = probe([tw, tt] {
      const TownDay day = planDay(tw, tt);
      if (!validate(day).empty()) std::_Exit(3);
    }, 5000);
    r.check(pr == ProbeResult::Ok || pr == ProbeResult::Skipped,
            std::string("a NaN conscientiousness / inf age: planDay ") + (pr == ProbeResult::Crashed ? "gives an invalid day" : toString(pr)),
            "synth::makeTown(3,2); people[0].conscientiousness = NAN; people[1].age = INFINITY; validate(planDay(...))");
  }
}

void behaviourChecks(Report& r, Mix& m, int scale, const Tuning& t) {
  for (int count = -2; count <= 40; ++count) {
    for (int index = -2; index <= count + 1; ++index) {
      const Slot s = formationSlot(t, count, index);
      if (count <= 1 || index < 0 || index >= count) {
        r.check(s.x == 0 && s.y == 0, "an out-of-range slot is the centre", "formationSlot(" + std::to_string(count) + "," + std::to_string(index) + ")");
        continue;
      }
      const double len = std::sqrt(s.faceX * s.faceX + s.faceY * s.faceY);
      r.check(std::fabs(len - 1.0) < 1e-6, "slot faces a unit vector", "formationSlot(" + std::to_string(count) + "," + std::to_string(index) + ")");
      r.check(std::fabs(s.x * s.faceX + s.y * s.faceY + std::sqrt(s.x * s.x + s.y * s.y)) < 1e-6, "slot faces the centre",
              "formationSlot(" + std::to_string(count) + "," + std::to_string(index) + ")");
    }
    // Nobody shares a spot.
    for (int a = 0; a < count; ++a)
      for (int b = a + 1; b < count; ++b) {
        const Slot sa = formationSlot(t, count, a), sb = formationSlot(t, count, b);
        r.check(std::fabs(sa.x - sb.x) > 1e-6 || std::fabs(sa.y - sb.y) > 1e-6, "two group members stand on one spot",
                "formationSlot(" + std::to_string(count) + ", " + std::to_string(a) + ") == formationSlot(" + std::to_string(count) +
                    ", " + std::to_string(b) + ")",
                "NPC-Q4 formationSlot puts two members on one spot");
      }
  }
  for (int i = 0; i < 20000 * scale; ++i) {
    Person npc;
    npc.stage = Stage(m.range(0, 4));
    npc.sociability = m.edgeDouble(0.0, 1.0);
    npc.seed = m.next();
    PlayerTie tie;
    tie.affinity = m.edgeDouble(-1.0, 1.0);
    tie.familiarity = m.edgeDouble(0.0, 1.0);
    tie.romance = m.edgeDouble(0.0, 1.0);
    tie.kin = m.chance(0.2);
    tie.feud = m.chance(0.1);
    tie.remembersPastSelf = m.chance(0.1);
    tie.uncanny = m.edgeDouble(0.0, 1.0);
    tie.partner = m.chance(0.05);
    const Mood mood = Mood(m.range(0, int(Mood::Count) - 1));
    const bool free = m.chance(0.5);
    const uint64_t enc = m.next();
    const Activity doing = Activity(m.range(0, int(Activity::Count)));
    const Reaction a = reactToPlayer(t, npc, mood, tie, free, enc, doing);
    const Reaction b = reactToPlayer(t, npc, mood, tie, free, enc, doing);
    r.check(a.rule == b.rule && a.anim == b.anim, "reactToPlayer deterministic", "reactToPlayer twice");
    r.check(a.kind && a.anim && a.face, "reaction strings never null", "reactToPlayer");
    if (a.approach) r.check(free, "approach only when free", "reactToPlayer(free=0)");
    r.check(int(a.band) < int(Band::Count), "band in range", "reactToPlayer");
    const Feeling f = feelingOf(t, a.band, tie.affinity);
    r.check(int(f) < int(Feeling::Count), "feeling in range", "feelingOf");
    const double wage = m.edgeDouble(0.0, 100.0);
    const double wfrail = m.edgeDouble(0.0, 1.0);
    const WalkStyle* ws = walkStyle(t, npc.stage, mood, wage, wfrail);
    if (ws) r.check(ws->speedMul > 0.0, "walk speed multiplier positive", "walkStyle");
    const Activity iact = Activity(m.range(0, int(Activity::Count) - 1));
    const Role irole = Role(m.range(0, int(Role::Count) - 1));
    const int iminute = m.range(-100, 3000);
    const char* idle = idleAnim(t, iact, irole, npc.stage, mood, npc.seed, iminute);
    r.check(idle != nullptr, "idleAnim never null", "idleAnim");
  }
  TownDay empty;
  r.check(chatAt(empty, 0, 10).turn == -1 && chatAt(empty, -5, 10).turn == -1, "chatAt on bogus gathering is no turn", "chatAt(empty, 0/-5)");
  Town none;
  r.check(!whereabouts(empty, none, t, 5, 100).planned, "whereabouts of an unplanned person is unplanned", "whereabouts(empty)");
}

void streetChecks(Report& r, Mix& m, int scale, const Tuning& t) {
  std::string roads, err;
  const std::string path = std::string(QA_REPO_DIR) + "/Data/Town/roads.json";
  r.check(readFile(path, roads), "read Data/Town/roads.json", path);
  StreetGraph g;
  if (const bool qaOk = (loadStreets(roads, g, err)); true) r.check(qaOk, "shipped roads.json loads: " + err, "loadStreets(" + path + ")");
  for (int i = 0; i < 60 * scale; ++i) {
    StreetGraph g2;
    if (loadStreets(m.mutate(roads), g2, err)) {
      for (const StreetGraph::Edge& e : g2.edges) {
        r.check(e.a >= 0 && size_t(e.a) < g2.nodes.size() && e.b >= 0 && size_t(e.b) < g2.nodes.size(), "edge node ids in range",
                "loadStreets(mutated roads.json)");
        r.check(e.shape.size() >= 2, "an edge shape has 2+ points", "loadStreets(mutated roads.json)");
      }
      Pt a, b;
      a.x = m.uniform(-500, 500); a.y = m.uniform(-500, 500);
      b.x = m.uniform(-500, 500); b.y = m.uniform(-500, 500);
      (void)walkRoute(g2, t, a, b);
    }
  }
  const char* const fixed[] = {"", "{}", "{\"nodes\":[],\"edges\":[]}",
                               "{\"nodes\":[{\"id\":0,\"location\":[0,0,0]}],\"edges\":[{\"from\":0,\"to\":7}]}",
                               "{\"nodes\":[{\"id\":0,\"location\":[0,0,0]},{\"id\":0,\"location\":[1,1,0]}],\"edges\":[{\"from\":0,\"to\":0}]}"};
  for (const char* f : fixed) {
    StreetGraph g2;
    (void)loadStreets(f, g2, err);
  }
  double minX = 1e300, maxX = -1e300, minY = 1e300, maxY = -1e300;
  for (const Pt& p : g.nodes) {
    minX = std::min(minX, p.x); maxX = std::max(maxX, p.x);
    minY = std::min(minY, p.y); maxY = std::max(maxY, p.y);
  }
  for (int i = 0; i < 800 * scale && !g.empty(); ++i) {
    Pt a, b;
    a.x = m.uniform(minX - 100, maxX + 100); a.y = m.uniform(minY - 100, maxY + 100);
    b.x = m.uniform(minX - 100, maxX + 100); b.y = m.uniform(minY - 100, maxY + 100);
    if (m.chance(0.03)) a.x = std::numeric_limits<double>::quiet_NaN();
    const std::string rp = "walkRoute(roads.json, (" + fmt(a.x) + "," + fmt(a.y) + ") -> (" + fmt(b.x) + "," + fmt(b.y) + "))";
    const std::vector<Pt> route = walkRoute(g, t, a, b);
    if (!finite(a.x)) continue;
    r.check(route.size() >= 2, "a route has a start and an end", rp);
    if (route.size() < 2) continue;
    r.check(route.front().x == a.x && route.front().y == a.y, "a route starts at `from`", rp);
    r.check(route.back().x == b.x && route.back().y == b.y, "a route ends at `to`", rp);
    const double len = routeLength(route);
    const double straight = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
    r.check(finite(len) && len + 1e-6 >= straight, "route length >= straight line", rp);
    for (double alpha : {-0.5, 0.0, 0.3, 1.0, 2.0}) {
      const Pt p = pointAlong(route, alpha);
      r.check(finite(p.x) && finite(p.y), "pointAlong finite", rp + " pointAlong(" + fmt(alpha) + ")");
    }
    Pt out;
    (void)pavementNear(g, t, a, m.uniform(-50, 50), out);
    r.check(finite(out.x) && finite(out.y), "pavementNear finite", rp);
    const StreetSnap s = snapToStreet(g, a.x, a.y);
    r.check(s.edge >= 0 && size_t(s.edge) < g.edges.size() && s.dist >= 0.0, "snap lands on an edge", rp);
  }
  r.check(pointAlong({}, 0.5).x == 0.0 && routeLength({}) == 0.0, "empty route is harmless", "pointAlong({}), routeLength({})");

  // Town layout from Data/Town.
  std::string lots, plan, levels;
  readFile(std::string(QA_REPO_DIR) + "/Data/Town/lots.json", lots);
  readFile(std::string(QA_REPO_DIR) + "/Data/Town/town_plan.json", plan);
  readFile(std::string(QA_REPO_DIR) + "/Data/Town/levels.json", levels);
  TownLayout layout;
  if (const bool qaOk = (loadTownLayout(lots, plan, levels, t, layout, err)); true) r.check(qaOk, "shipped town layout loads: " + err, "loadTownLayout(Data/Town)");
  for (const Place& p : layout.landmarks) r.check(p.id >= kLandmarkIdBase, "landmark ids from kLandmarkIdBase", "loadTownLayout");
  for (int i = 0; i < 60 * scale; ++i) {
    TownLayout l2;
    const int which = m.range(0, 2);
    (void)loadTownLayout(which == 0 ? m.mutate(lots) : lots, which == 1 ? m.mutate(plan) : plan, which == 2 ? m.mutate(levels) : levels, t, l2, err);
  }
}

void speechChecks(Report& r, Mix& m, int scale, const Tuning& t) {
  std::string inter, lines, err;
  readFile(std::string(QA_REPO_DIR) + "/Data/Narrative/interactions.json", inter);
  readFile(std::string(QA_REPO_DIR) + "/Data/Narrative/npc_lines.json", lines);
  TalkBank bank;
  NpcLines npc;
  if (const bool qaOk = (loadTalkBank(inter, bank, err)); true) r.check(qaOk, "interactions.json talk lines load: " + err, "loadTalkBank(interactions.json)");
  if (const bool qaOk = (loadNpcLines(lines, npc, err)); true) r.check(qaOk, "npc_lines.json loads: " + err, "loadNpcLines(npc_lines.json)");
  for (int i = 0; i < 100 * scale; ++i) {
    TalkBank b2;
    NpcLines n2;
    (void)loadTalkBank(m.mutate(inter), b2, err);
    (void)loadNpcLines(m.mutate(lines), n2, err);
  }
  const std::map<std::string, std::string> all = {
      {"first", "Mara"}, {"other_first", "Eli"}, {"name", "Mara Voss"}, {"dead", "Old Tom"}, {"dead_first", "Tom"},
      {"he", "she"}, {"him", "her"}, {"his", "her"}, {"He", "She"}, {"His", "Her"}, {"child", "Ada"}, {"they", "they"},
      {"them", "them"}, {"their", "their"}, {"They", "They"}, {"Their", "Their"}, {"partner", "Eli"}, {"place", "the diner"}};
  for (int i = 0; i < 20000 * scale; ++i) {
    const Band band = Band(m.range(0, int(Band::Count) - 1));
    const uint64_t salt = m.next();
    const bool reply = m.chance(0.5);
    const std::string a = pickLine(bank, band, reply, all, salt);
    r.check(a == pickLine(bank, band, reply, all, salt), "pickLine deterministic", "pickLine twice");
    r.check(a.find('{') == std::string::npos, "a picked talk line has no unfilled {token}: " + a, "pickLine(band " + std::to_string(int(band)) + ")");
    const LineKind kind = LineKind(m.range(0, int(LineKind::Count) - 1));
    const Feeling f = Feeling(m.range(0, int(Feeling::Count) - 1));
    const std::string b = pickNpcLine(npc, kind, f, m.chance(0.3), all, salt);
    r.check(b.find('{') == std::string::npos, "a picked npc line has no unfilled {token}: " + b,
            "pickNpcLine(kind " + std::to_string(int(kind)) + ", feeling " + std::to_string(int(f)) + ")");
    const int gminute = m.range(-200, 3000);
    const Season gseason = Season(m.range(0, 3));
    const std::string c = pickGreeting(npc, t, f, gminute, gseason, all, salt);
    r.check(c.find('{') == std::string::npos, "a greeting has no unfilled {token}: " + c, "pickGreeting");
  }
  std::string out = "keep";
  r.check(!fillTokens("Hi {first}", {}, out) && out == "keep", "fillTokens refuses a missing token and leaves out alone", "fillTokens(\"Hi {first}\", {})");
  (void)fillTokens("{{first}}", all, out);
  (void)fillTokens(std::string(5000, '{'), all, out);
  (void)pickLine(TalkBank(), Band::Friend, false, all, 1);
  (void)pickNpcLine(NpcLines(), LineKind::Greeting, Feeling::Liked, false, all, 1);
  (void)pickGreeting(NpcLines(), t, Feeling::Liked, 600, Season::Winter, all, 1);
}

void adapterChecks(Report& r, int scale, const Tuning& t0) {
  // A real town from the sim core, through Adapters/FromSim.h, planned for a day.
  for (uint64_t seed = 1; seed <= uint64_t(scale); ++seed) {
    ih::Simulation sim(ih::SimConfig{}, seed);
    sim.generateTown();
    ih::FamilyPolicy policy;
    sim.startRun(&policy);
    for (int w = 0; w < 52 * 6 && sim.state() == ih::RunState::Alive; ++w) sim.step();
    Tuning t = t0;
    fromsim::syncTuning(t, sim.world());
    for (int d = 0; d < 4; ++d) {
      Calendar cal;
      cal.dayIndex = d;
      cal.weekday = d % 7;
      cal.season = Season(d % 4);
      const Town town = fromsim::town(sim.world(), t, cal, {}, sim.world().today - 91, sim.world().today + 1);
      const TownDay day = planDay(town, t);
      checkDay(r, town, t, day, "Simulation(seed " + std::to_string(seed) + ") 6 years, FromSim town, planDay day " + std::to_string(d));
    }
  }
}

} // namespace

int runNpc(uint64_t seed, int scale) {
  Report r("npc");
  Mix m(seed ^ 0xBB67AE8584CAA73Bull);
  Tuning t = Tuning::defaults();
  tuningChecks(r, m, scale, t);
  plannerChecks(r, m, scale, t);
  behaviourChecks(r, m, scale, t);
  streetChecks(r, m, scale, t);
  speechChecks(r, m, scale, t);
  adapterChecks(r, scale, t);
  r.summary();
  return r.fails();
}

} // namespace qa
