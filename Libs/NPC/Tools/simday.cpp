// IT'S HISTORY (a game by Apoth/TP) - plan a day for a real simulated town.
//   ihnpc_simday [--seed S] [--years Y] [--people N] [--at HH:MM]
// Runs the sim core (no player) for Y years, converts the town with
// Adapters/FromSim.h, plans the visual day and prints what the street looks like.
// Build with -DIHNPC_WITH_SIM=ON.
#include "FromSim.h"
#include "ItsHistory/Simulation.h"
#include "ItsHistoryNPC/Behaviour.h"
#include "ItsHistoryNPC/Journeys.h"
#include "ItsHistoryNPC/Planner.h"
#include "ItsHistoryNPC/Speech.h"
#include "ItsHistoryNPC/Streets.h"
#include "ItsHistoryNPC/Walkers.h"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cstdlib>
#include <map>
#include <string>

using namespace ihnpc;

int main(int argc, char** argv) {
  uint64_t seed = 1;
  int years = 30, show = 6;
  std::string at = "17:30";
  int visualDaySimDays = 364; // UIHSettings::VisualDaySimDays (a sim year a played day since GPL-14)
  for (int i = 1; i + 1 < argc; i += 2) {
    std::string a = argv[i];
    if (a == "--seed") seed = std::strtoull(argv[i + 1], nullptr, 10);
    else if (a == "--years") years = std::atoi(argv[i + 1]);
    else if (a == "--people") show = std::atoi(argv[i + 1]);
    else if (a == "--at") at = argv[i + 1];
    else if (a == "--day-sim-days") visualDaySimDays = std::max(1, std::atoi(argv[i + 1]));
  }

  ih::SimConfig cfg;
  ih::Simulation sim(cfg, seed);
  sim.generateTown();
  sim.stepYears(years);
  const ih::World& w = sim.world();
  Tuning tuning = Tuning::defaults();
  fromsim::syncTuning(tuning, w);

  // Positions and landmarks from the Town studio's plan (Data/Town).
  auto read = [](const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
  };
  const std::string dir = std::string(IHNPC_DATA_DIR) + "/Town/";
  TownLayout layout;
  std::string err;
  if (!loadTownLayout(read(dir + "lots.json"), read(dir + "town_plan.json"), read(dir + "levels.json"), tuning, layout, err)) {
    std::fprintf(stderr, "can't read Data/Town: %s\n", err.c_str());
    return 1;
  }
  const std::vector<Place>& landmarks = layout.landmarks;
  Calendar cal;
  cal.dayIndex = w.today / visualDaySimDays;
  cal.weekday = cal.dayIndex % 7; // only used when tuning.weekdays is on
  // The played day that holds today, as the game's clock does; events from the
  // VisualDaySimDays ending today (the game plans at the day's start).
  fromsim::setPlayedDay(cal, ih::Day(cal.dayIndex) * visualDaySimDays, visualDaySimDays);
  Town town = fromsim::town(w, tuning, cal, landmarks, w.today - visualDaySimDays + 1, w.today + 1);
  int placed = applyLayout(town.places, layout);
  std::printf("Placed %d sim buildings from Data/Town lots, plus %zu landmarks\n", placed, landmarks.size());
  // Walks timed on the real streets (Data/Town/roads.json), as the game does.
  // No roads.json: walks stay straight x detour.
  StreetGraph streets;
  if (!loadStreets(read(dir + "roads.json"), streets, err)) {
    std::fprintf(stderr, "can't read Data/Town/roads.json (%s): walks timed without streets\n", err.c_str());
    streets = StreetGraph();
  }
  // Fill twice through one cache, as the game does day after day: the first fill
  // routes every pair (cold), the second only looks them up (warm).
  WalkCache walkCache;
  const auto t0 = std::chrono::steady_clock::now();
  const int walks = fillWalkDistances(town, streets, tuning, &walkCache);
  const auto t1 = std::chrono::steady_clock::now();
  const std::vector<WalkDistance> cold = town.walks;
  fillWalkDistances(town, streets, tuning, &walkCache);
  const auto t2 = std::chrono::steady_clock::now();
  bool same = cold.size() == town.walks.size();
  for (size_t k = 0; same && k < cold.size(); ++k)
    same = cold[k].a == town.walks[k].a && cold[k].b == town.walks[k].b && cold[k].metres == town.walks[k].metres;
  std::printf("Street walks: %d place pairs on %zu streets\n", walks, streets.edges.size());
  if (!same) std::printf("  BUG: cached street walks differ from a fresh fill\n");
  std::fprintf(stderr, "fillWalkDistances: cold %.2f ms, warm %.2f ms\n", // stderr: timings differ run to run
               std::chrono::duration<double, std::milli>(t1 - t0).count(), std::chrono::duration<double, std::milli>(t2 - t1).count());

  TownDay day = planDay(town, tuning);
  std::string bad = validate(day);
  std::printf("Seed %llu, %s (sim day %d), visual day %d, %s: %zu people, %zu places, %zu events, %zu gatherings%s\n",
              (unsigned long long)seed, w.yearLabel().c_str(), w.today, cal.dayIndex, toString(cal.season),
              town.people.size(), town.places.size(), town.events.size(), day.gatherings.size(),
              bad.empty() ? "" : (" INVALID: " + bad).c_str());
  for (const TownEvent& e : town.events) {
    int n = 0;
    for (const Gathering& g : day.gatherings)
      if (g.place == e.place && g.start == e.startMin) n = int(g.members.size());
    std::printf("  %s of %s: %d come\n", toString(e.kind), e.subject != kNone ? w.nameOf(e.subject).c_str() : w.nameOf(e.principals[0]).c_str(), n);
  }
  // Funerals are for the dead, and the widowed lead them.
  int wrong = 0;
  for (const TownEvent& e : town.events) {
    if (e.kind != EventKind::Funeral) continue;
    if (w.person(e.subject).deathDay == ih::kNone) { ++wrong; std::printf("  BUG: funeral for the living %s\n", w.nameOf(e.subject).c_str()); }
  }
  if (wrong) bad = "funeral for someone alive";
  int grieving = 0;
  for (const DayPlan& p : day.plans) grieving += p.mood == Mood::Grieving ? 1 : 0;
  std::printf("  grieving today: %d\n", grieving);

  for (const char* t : {"07:45", "10:00", "12:30", "17:30", "21:00", "02:00", at.c_str()}) {
    int hh = 0, mm = 0;
    std::sscanf(t, "%d:%d", &hh, &mm);
    int minute = tuning.planMinute(double(hh) + double(mm) / 60.0);
    std::map<std::string, int> all;
    int out = 0;
    for (const Person& p : town.people) {
      Whereabouts wh = whereabouts(day, town, tuning, p.id, minute);
      all[toString(wh.act)]++;
      out += wh.outdoors ? 1 : 0;
    }
    std::printf("  %s  outdoors %3d |", t, out);
    for (const auto& a : all) std::printf(" %s %d", a.first.c_str(), a.second);
    std::printf("\n");
  }
  int shown = 0;
  for (const DayPlan& d : day.plans) {
    if (shown >= show) break;
    const Person* pp = &town.people[0];
    for (const Person& q : town.people) if (q.id == d.person) pp = &q;
    const Person& p = *pp;
    if (p.stage == Stage::Infant || d.person % 7 != 0) continue;
    ++shown;
    std::printf("\n%s (%s, %.0f), mood %s\n", w.nameOf(p.id).c_str(), toString(p.stage), p.age, toString(d.mood));
    for (const Block& b : d.blocks) {
      if (b.act == Activity::Travel) continue;
      auto name = [&](Id id) -> std::string {
        if (id == kNone) return "the street";
        for (const Place& q : town.places) if (q.id == id) return q.role == Role::Home ? (q.name.empty() ? "a house" : q.name) : q.name;
        return "?";
      };
      int s = (b.start + 300) % 1440, e = (b.end + 300) % 1440;
      std::printf("  %02d:%02d-%02d:%02d %-9s %s%s\n", s / 60, s % 60, e / 60, e % 60, toString(b.act), name(b.place).c_str(),
                  b.with != kNone ? (" with " + w.nameOf(b.with)).c_str() : "");
    }
  }
  int wrongTalk = 0;
  // What they're saying (NPC-04): Narrative's talk lines; gossip and memories
  // of the dead through the sim's gossip bank (text only, never the history).
  {
    const std::string nar = std::string(IHNPC_DATA_DIR) + "/Narrative/";
    ih::NarrativeSources src;
    src.gossip = read(nar + "gossip.json");
    src.legacyTemplates = read(nar + "legacy_templates.json");
    std::string nerr;
    if (!sim.loadNarrative(src, nerr)) std::printf("\n(narrative not loaded: %s)\n", nerr.c_str());
    TalkBank bank;
    if (!loadTalkBank(read(nar + "interactions.json"), bank, nerr)) std::printf("(talk lines: %s)\n", nerr.c_str());
    NpcLines lines;
    if (!loadNpcLines(read(nar + "npc_lines.json"), lines, nerr)) std::printf("(npc lines: %s)\n", nerr.c_str());
    std::printf("\nConversations:\n");
    int said = 0, gossipSaid = 0, fallbacks = 0;
    std::map<std::string, int> kinds;
    for (size_t g = 0; g < day.gatherings.size(); ++g) {
      const Gathering& gath = day.gatherings[g];
      for (const ChatTurn& c : gath.chat) {
        if (c.topic == Talk::None) continue;
        const std::string line = fromsim::chatLine(sim, town, day, tuning, bank, lines, int(g), c, tuning.gossipSimDays);
        Talk topic = c.topic;
        if (topic == Talk::Gossip) {
          // chatLine falls back to small talk when there's nothing worth telling.
          const ih::FactId f = fromsim::gossipFact(w, c.speaker, c.listener, tuning.gossipSimDays, 0, gath.act != Activity::Wedding);
          if (f == ih::kNone) { topic = Talk::SmallTalk; ++fallbacks; } else ++gossipSaid;
        }
        ++kinds[std::string(toString(gath.act)) + "/" + toString(topic) + (c.reply ? " reply" : "") + (line.empty() ? " (no words)" : "")];
        const bool honour = topic == Talk::Condole || topic == Talk::Congratulate;
        if (line.find('{') != std::string::npos) { ++wrongTalk; std::printf("  BUG: unfilled token: %s\n", line.c_str()); }
        if (honour) {
          // Condolences go to the family, congratulations to the couple, from guests.
          const TownEvent* e = eventOf(town, gath);
          auto principal = [&](Id who) {
            if (!e) return false;
            for (Id p : e->principals) if (p == who) return true;
            return false;
          };
          const Id honoured = c.reply ? c.speaker : c.listener;
          const Id guest = c.reply ? c.listener : c.speaker;
          if (!principal(honoured) || principal(guest)) { ++wrongTalk; std::printf("  BUG: %s to the wrong person\n", toString(topic)); }
        }
        if (!honour && (said >= 16 || (said % 3 != 0 && topic != Talk::Gossip && !c.reply && gath.act != Activity::Funeral))) { ++said; continue; }
        int hh = (c.start + 300) % 1440;
        std::printf("  %02d:%02d %-9s %s to %s (%s%s): %s\n", hh / 60, hh % 60, toString(gath.act), w.nameOf(c.speaker).c_str(),
                    w.nameOf(c.listener).c_str(), toString(topic), c.reply ? ", reply" : "", line.empty() ? "(no words)" : line.c_str());
        ++said;
      }
    }
    // Self-checks on what may be said (the tool fails if any break).
    for (size_t g = 0; g < day.gatherings.size(); ++g) {
      for (const ChatTurn& c : day.gatherings[g].chat) {
        if (c.topic != Talk::Gossip) continue;
        for (uint64_t salt = 0; salt < 4; ++salt) {
          const ih::FactId f = fromsim::gossipFact(w, c.speaker, c.listener, tuning.gossipSimDays, salt);
          if (f == ih::kNone) continue;
          const ih::Fact& fact = w.fact(f);
          bool wrongFact = !w.knows(c.speaker, f) || fact.significance < w.cfg.knowledge.gossipMinSignificance;
          for (ih::PersonId a : fact.actors) wrongFact = wrongFact || a == c.listener || a == c.speaker;
          if (fact.kind == ih::FactKind::Death && fact.actors.size() != 1) wrongFact = true;
          if (fact.kind == ih::FactKind::Death || fact.kind == ih::FactKind::Killing)
            for (ih::PersonId a : fact.actors) wrongFact = wrongFact || w.closeKin(a, c.listener) || fromsim::lastPartnerOf(w, a) == c.listener;
          if (fact.kind == ih::FactKind::Death && w.person(fact.actors.back()).deathKind == ih::DeathKind::Suicide) wrongFact = true;
          if (wrongFact) { ++wrongTalk; std::printf("  BUG: gossip fact %d for %d -> %d\n", f, c.speaker, c.listener); }
        }
      }
    }
    // What guests would say to the family / couple if one of them were the player.
    int honours = 0, honourWords = 0;
    for (size_t g = 0; g < day.gatherings.size(); ++g) {
      const TownEvent* e = eventOf(town, day.gatherings[g]);
      if (!e) continue;
      const Talk say = e->kind == EventKind::Funeral ? Talk::Condole : Talk::Congratulate;
      for (Id honoured : e->principals) {
        for (Id npc : day.gatherings[g].members) {
          if (npc == honoured) continue;
          bool family = false;
          for (Id p : e->principals) family = family || p == npc;
          const std::string line = fromsim::honourLine(w, tuning, lines, town, day, int(g), say, npc, honoured, uint64_t(npc));
          if (family && !line.empty()) { ++wrongTalk; std::printf("  BUG: %s from family: %s\n", toString(say), line.c_str()); }
          if (line.find('{') != std::string::npos) { ++wrongTalk; std::printf("  BUG: unfilled token: %s\n", line.c_str()); }
          if (!family) { ++honours; honourWords += line.empty() ? 0 : 1; }
          if (!family && honours <= 3 && !line.empty())
            std::printf("  to %s, %s says: %s\n", w.nameOf(honoured).c_str(), w.nameOf(npc).c_str(), line.c_str());
        }
      }
    }
    std::printf("  guests' words to the family or couple: %d of %d\n", honourWords, honours);
    for (const TownEvent& e : town.events)
      if (e.kind == EventKind::Funeral && e.subject != kNone && fromsim::deathFactOf(w, e.subject) == ih::kNone) {
        ++wrongTalk;
        std::printf("  BUG: no death fact for the funeral of %s\n", w.nameOf(e.subject).c_str());
      }
    std::printf("  gossip told %d, gossip fell back to small talk %d; turns by kind:", gossipSaid, fallbacks);
    for (const auto& k : kinds) std::printf(" %s %d,", k.first.c_str(), k.second);
    std::printf("\n");
  }
  {
    // Who walks, cycles or drives (Vehicles' trips come from the Drive ones).
    int byMode[int(TravelMode::Count)] = {};
    double km = 0;
    for (const Journey& j : journeys(day, town, tuning)) { ++byMode[int(j.mode)]; km += j.metres / 1000.0; }
    std::printf("  journeys: %d walked, %d cycled, %d driven, %.1f km in all\n", byMode[int(TravelMode::Walk)],
                byMode[int(TravelMode::Bike)], byMode[int(TravelMode::Drive)], km);
  }
  {
    // Who is on foot or on a bike on the streets (Vehicles' cars yield to them), and how many are crossing.
    StreetGraph roads;
    std::string serr;
    if (!loadStreets(read(dir + "roads.json"), roads, serr)) std::printf("  (roads.json: %s)\n", serr.c_str());
    const std::vector<Journey> js = journeys(day, town, tuning);
    WalkerCache cache;
    std::printf("  walkers:");
    for (int hh : {8, 12, 17}) {
      int n = 0, bikes = 0, road = 0;
      for (const Walker& wk : walkersAt(day, town, roads, tuning, js, tuning.planMinute(double(hh)), &cache)) {
        ++n;
        bikes += wk.mode == TravelMode::Bike ? 1 : 0;
        road += wk.onRoad ? 1 : 0;
      }
      std::printf(" %02d:00 %d (%d cycling, %d crossing)%s", hh, n, bikes, road, hh == 17 ? "\n" : ",");
    }
  }
  std::printf("\nTownDay hash %016llx\n", (unsigned long long)hashTownDay(day));
  return bad.empty() && wrongTalk == 0 ? 0 : 1;
}
