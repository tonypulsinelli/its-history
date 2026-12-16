// IT'S HISTORY (a game by Apoth/TP) - plan a day for a real simulated town.
//   ihnpc_simday [--seed S] [--years Y] [--people N] [--at HH:MM]
// Runs the sim core (no player) for Y years, converts the town with
// Adapters/FromSim.h, plans the visual day and prints what the street looks like.
// Build with -DIHNPC_WITH_SIM=ON.
#include "FromSim.h"
#include "ItsHistory/Simulation.h"
#include "ItsHistoryNPC/Behaviour.h"
#include "ItsHistoryNPC/Planner.h"
#include "ItsHistoryNPC/Speech.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <map>
#include <string>

using namespace ihnpc;

int main(int argc, char** argv) {
  uint64_t seed = 1;
  int years = 30, show = 6;
  std::string at = "17:30";
  for (int i = 1; i + 1 < argc; i += 2) {
    std::string a = argv[i];
    if (a == "--seed") seed = std::strtoull(argv[i + 1], nullptr, 10);
    else if (a == "--years") years = std::atoi(argv[i + 1]);
    else if (a == "--people") show = std::atoi(argv[i + 1]);
    else if (a == "--at") at = argv[i + 1];
  }
  const int visualDaySimDays = 91; // UIHSettings::VisualDaySimDays default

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
  cal.season = fromsim::seasonOfWeek((w.today / ih::kDaysPerWeek) % ih::kWeeksPerYear);
  Town town = fromsim::town(w, tuning, cal, landmarks, w.today - visualDaySimDays, w.today + 1);
  int placed = applyLayout(town.places, layout);
  std::printf("Placed %d sim buildings from Data/Town lots, plus %zu landmarks\n", placed, landmarks.size());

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
    std::printf("\nConversations:\n");
    int said = 0, gossipSaid = 0, fallbacks = 0;
    std::map<std::string, int> kinds;
    for (size_t g = 0; g < day.gatherings.size(); ++g) {
      const Gathering& gath = day.gatherings[g];
      if (!tuning.chatFor(gath.act)) continue;
      for (int m = gath.start; m < gath.end; ++m) {
        const ChatTurn c = chatAt(day, town, tuning, int(g), m);
        if (c.turn < 0) break;
        if (m != c.start || c.topic == Talk::None) continue;
        const uint64_t salt = (uint64_t(uint32_t(day.dayIndex)) << 32) ^ (uint64_t(g) << 12) ^ uint64_t(c.turn);
        std::string line;
        Talk topic = c.topic;
        if (topic == Talk::Gossip) {
          const ih::FactId f = fromsim::gossipFact(w, c.speaker, c.listener, 4 * visualDaySimDays, salt);
          if (f != ih::kNone) line = sim.gossipLine(f, c.speaker);
          if (line.empty()) { topic = Talk::SmallTalk; ++fallbacks; } else ++gossipSaid;
        } else if (topic == Talk::Remember) {
          for (const TownEvent& e : town.events)
            if (e.kind == EventKind::Funeral && e.place == gath.place && e.subject != kNone && line.empty() &&
                e.startMin < gath.end && gath.start < e.startMin + e.durationMin) {
              const ih::FactId f = fromsim::deathFactOf(w, e.subject);
              if (f != ih::kNone) line = sim.gossipLine(f, c.speaker);
            }
        }
        if (topic == Talk::SmallTalk || topic == Talk::Congratulate) {
          const ih::Opinion* o = w.opinion(c.speaker, c.listener);
          const Band b = bandOf(tuning, o ? o->affinity : 0.0, o ? o->familiarity : 0.0, w.person(c.speaker).partner == c.listener,
                                w.closeKin(c.speaker, c.listener));
          const std::map<std::string, std::string> tok = {{"first", w.person(c.speaker).firstName},
                                                          {"other_first", w.person(c.listener).firstName}};
          // Answering whoever just spoke to them: a reply line.
          const ChatTurn prev = c.turn > 0 ? chatAt(day, town, tuning, int(g), c.start - 1) : ChatTurn();
          line = pickLine(bank, b, prev.listener == c.speaker && prev.topic != Talk::None, tok, salt);
        }
        ++kinds[std::string(toString(gath.act)) + "/" + toString(topic) + (line.empty() ? " (no words)" : "")];
        if (said >= 14 || (said % 3 != 0 && topic != Talk::Gossip && gath.act != Activity::Funeral)) { ++said; continue; }
        int hh = (c.start + 300) % 1440;
        std::printf("  %02d:%02d %-9s %s to %s (%s): %s\n", hh / 60, hh % 60, toString(gath.act), w.nameOf(c.speaker).c_str(),
                    w.nameOf(c.listener).c_str(), toString(topic), line.empty() ? "(no words)" : line.c_str());
        ++said;
      }
    }
    std::printf("  gossip told %d, gossip fell back to small talk %d; turns by kind:", gossipSaid, fallbacks);
    for (const auto& k : kinds) std::printf(" %s %d,", k.first.c_str(), k.second);
    std::printf("\n");
  }
  std::printf("\nTownDay hash %016llx\n", (unsigned long long)hashTownDay(day));
  return bad.empty() ? 0 : 1;
}
