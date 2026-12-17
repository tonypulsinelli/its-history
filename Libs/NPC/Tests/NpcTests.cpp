// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library tests.
#include "ItsHistoryNPC/Behaviour.h"
#include "ItsHistoryNPC/Journeys.h"
#include "ItsHistoryNPC/Speech.h"
#include "ItsHistoryNPC/Streets.h"
#include "ItsHistoryNPC/Json.h"
#include "ItsHistoryNPC/Planner.h"
#include "ItsHistoryNPC/TownLayout.h"
#include "ItsHistoryNPC/Tuning.h"
#include "ItsHistoryNPC/Walkers.h"
#include "SyntheticTown.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>

using namespace ihnpc;

static int g_failed = 0, g_checks = 0;
#define CHECK(cond)                                                              \
  do {                                                                           \
    ++g_checks;                                                                  \
    if (!(cond)) { ++g_failed; std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
  } while (0)
#define CHECK_MSG(cond, msg)                                                     \
  do {                                                                           \
    ++g_checks;                                                                  \
    if (!(cond)) { ++g_failed; std::printf("  FAIL %s:%d: %s (%s)\n", __FILE__, __LINE__, #cond, std::string(msg).c_str()); } \
  } while (0)

static bool readFile(const std::string& path, std::string& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

static Town town(int households, uint64_t seed, int day, Season season, double rain, double snow) {
  Town t = synth::makeTown(households, seed, Tuning::defaults());
  t.cal.dayIndex = day;
  t.cal.weekday = day % 7;
  t.cal.season = season;
  t.cal.weather.rain = rain;
  t.cal.weather.snow = snow;
  return t;
}

static Id placeOf(const Town& t, Role r) {
  for (const Place& p : t.places) if (p.role == r) return p.id;
  return kNone;
}

static const Block& blockAt(const DayPlan& d, int minute) {
  for (const Block& b : d.blocks) if (minute >= b.start && minute < b.end) return b;
  return d.blocks.back();
}

static void testTuningFile() {
  std::printf("tuning file\n");
  const Tuning def = Tuning::defaults();
  std::string dumped = toJson(def);
  std::string file;
  CHECK_MSG(readFile(std::string(IHNPC_DATA_DIR) + "/NPC/townsfolk.json", file), "Data/NPC/townsfolk.json missing");
  CHECK_MSG(file == dumped, "Data/NPC/townsfolk.json is stale: run ihnpc_tool --dump-config Data/NPC/townsfolk.json");
  Tuning back;
  std::string err;
  CHECK_MSG(fromJson(dumped, back, err), err);
  CHECK(toJson(back) == dumped);
  // Edits take effect; mistakes are reported.
  std::string edited = dumped;
  size_t at = edited.find("\"maxGroup\": 5");
  CHECK(at != std::string::npos);
  edited.replace(at, 13, "\"maxGroup\": 7");
  CHECK(fromJson(edited, back, err) && back.maxGroup == 7);
  CHECK(!fromJson("{ \"maxGrup\": 3 }", back, err) && err.find("maxGrup") != std::string::npos);
  CHECK(!fromJson("{ \"idles\": [ { \"act\": \"Dance\" } ] }", back, err) && err.find("Dance") != std::string::npos);
  CHECK(!fromJson("{ \"maxGroup\": 3", back, err));
  CHECK(!fromJson("{ \"maxGroup\": 3.5 }", back, err));
  CHECK(!fromJson("{ \"restWeekday\": 9 }", back, err));
  CHECK(!fromJson("{ \"roles\": [ { \"role\": \"any\" } ] }", back, err));
  CHECK(!fromJson("{ \"roles\": [ { \"role\": \"Diner\", \"days\": \"111\" } ] }", back, err));
  CHECK(!fromJson("{ \"free\": [ { \"season\": [1, 1, \"x\", 1] } ] }", back, err));
  CHECK(fromJson("{ \"maxGroup\": 3 }", back, err) && back.maxGroup == 3 && back.idles.size() == def.idles.size());
}

static void testAnimIdsExist() {
  std::printf("animation ids exist in Data/Characters/animations.csv\n");
  std::string csv;
  CHECK(readFile(std::string(IHNPC_DATA_DIR) + "/Characters/animations.csv", csv));
  std::set<std::string> ids;
  std::istringstream in(csv);
  std::string line;
  std::getline(in, line); // header
  while (std::getline(in, line)) ids.insert(line.substr(0, line.find(',')));
  CHECK(ids.size() > 100);
  const Tuning t = Tuning::defaults();
  auto known = [&](const std::string& a) { return a.empty() || ids.count(a) > 0; };
  for (const IdleAnim& a : t.idles) CHECK_MSG(known(a.anim), a.anim);
  for (const WalkStyle& w : t.walks) CHECK_MSG(known(w.anim), w.anim);
  CHECK_MSG(known(t.hurryAnim), t.hurryAnim);
  for (const ReactionRule& r : t.reactions) { CHECK_MSG(known(r.anim), r.anim); CHECK_MSG(known(r.face), r.face); }
  for (const MoodFace& f : t.faces) CHECK_MSG(known(f.anim) && !f.anim.empty(), f.anim);
  for (const ChatTuning& c : t.chats) {
    CHECK_MSG(known(c.talkAnim) && known(c.gossipAnim) && known(c.listenAnim), c.talkAnim);
    CHECK_MSG(known(c.laughAnim) && known(c.gaspAnim), c.laughAnim);
  }
  CHECK(std::string(t.faceFor(Mood::Grieving)) == "emote_face_grief" && std::string(t.faceFor(Mood::Neutral)).empty());
  CHECK(known("carry_groceries") && known("social_greet_nod") && known("emote_face_grief") && known("loco_walk"));
}

static void testPlansTileTheDay() {
  std::printf("plans tile the day in every season and weather\n");
  const Tuning tu = Tuning::defaults();
  for (int day = 0; day < 14; ++day) {
    for (int s = 0; s < 4; ++s) {
      Town t = town(24 + day, uint64_t(100 + day), day, Season(s), (day % 3) * 0.45, s == 3 ? 0.7 : 0.0);
      TownDay d = planDay(t, tu);
      std::string bad = validate(d);
      CHECK_MSG(bad.empty(), bad);
      CHECK(d.plans.size() == t.people.size());
    }
  }
}

static void testDeterminism() {
  std::printf("determinism\n");
  const Tuning tu = Tuning::defaults();
  Town t = town(30, 1, 3, Season::Summer, 0.0, 0.0);
  TownDay a = planDay(t, tu);
  TownDay b = planDay(t, tu);
  CHECK(hashTownDay(a) == hashTownDay(b));
  // People given in a different order plan the same.
  Town r = t;
  std::reverse(r.people.begin(), r.people.end());
  CHECK(hashTownDay(planDay(r, tu)) == hashTownDay(a));
  // Fixed across compilers (GCC, Clang, MSVC must agree). Update only on purpose.
  uint64_t h = 0;
  for (int day = 0; day < 7; ++day) {
    Town x = town(30, 7, day, Season(day % 4), day == 2 ? 0.8 : 0.0, day == 3 ? 0.6 : 0.0);
    h ^= hashTownDay(planDay(x, tu)) + uint64_t(day);
  }
  std::printf("  week hash %016llx\n", (unsigned long long)h);
  CHECK_MSG(h == 0x6455856dcccab3a9ull, "the week hash changed: if on purpose, pin the new value here");
}

// Who is at school / work at 10 AM over `days` played days.
static void countAtTen(const Tuning& tu, int days, Season season, int& pupils, int& atSchool, int& workers, int& atWork, int& worship) {
  pupils = atSchool = workers = atWork = worship = 0;
  for (int day = 0; day < days; ++day) {
    Town t = town(30, 11, day, season, 0.0, 0.0);
    TownDay d = planDay(t, tu);
    const int ten = tu.planMinute(10.0), three = tu.planMinute(3.0);
    for (const Person& p : t.people) {
      const DayPlan* dp = d.planOf(p.id);
      CHECK(dp != nullptr);
      if (!dp) continue;
      for (const Block& b : dp->blocks) worship += b.act == Activity::Worship ? 1 : 0;
      const Block& night = blockAt(*dp, three);
      CHECK_MSG(night.act == Activity::Sleep, std::to_string(p.id) + " at 3 AM: " + toString(night.act));
      if (p.work == kNone) continue;
      Role r = Role::Work;
      for (const Place& pl : t.places) if (pl.id == p.work) r = pl.role;
      const Block& b = blockAt(*dp, ten);
      if (r == Role::School && (p.stage == Stage::Child || p.stage == Stage::Teen)) {
        ++pupils;
        atSchool += b.act == Activity::School ? 1 : 0;
      } else if ((r == Role::Work || r == Role::Store || r == Role::Clinic) && p.stage != Stage::Child) {
        ++workers;
        atWork += b.act == Activity::Work ? 1 : 0;
      }
    }
  }
}

static void testRoutines() {
  std::printf("work, school and sleep\n");
  int pupils, atSchool, workers, atWork, worship;
  // Default: a played day is a season, a working day every day (Gameplay's clock).
  Tuning tu = Tuning::defaults();
  CHECK(!tu.weekdays);
  countAtTen(tu, 7, Season::Autumn, pupils, atSchool, workers, atWork, worship);
  std::printf("  every played day: pupils at school 10 AM %d/%d, workers at work %d/%d, at the morning service %d\n",
              atSchool, pupils, atWork, workers, worship);
  CHECK(pupils > 20 && atSchool * 100 >= pupils * 90);
  CHECK(workers > 20 && atWork * 100 >= workers * 85);
  CHECK(worship >= 7); // a few of the devout every morning
  // A school break when Gameplay wants one.
  tu.schoolSeasons = "1011";
  countAtTen(tu, 3, Season::Summer, pupils, atSchool, workers, atWork, worship);
  CHECK(pupils > 0 && atSchool == 0);
  // With a 7-day week: school on weekdays 0..4, the rest day has church and no school.
  tu = Tuning::defaults();
  tu.weekdays = true;
  countAtTen(tu, 5, Season::Autumn, pupils, atSchool, workers, atWork, worship);
  CHECK(pupils > 20 && atSchool * 100 >= pupils * 90);
  Town t = town(30, 11, 6, Season::Autumn, 0.0, 0.0);
  TownDay d = planDay(t, tu);
  int church = 0;
  for (const DayPlan& p : d.plans) {
    for (const Block& b : p.blocks) {
      CHECK(b.act != Activity::School);
      church += b.act == Activity::Worship ? 1 : 0;
    }
  }
  CHECK(church >= 10);
}

static void testGatheringsAgree() {
  std::printf("gatherings: companions agree, no enemies invited, groups stay small\n");
  const Tuning tu = Tuning::defaults();
  for (int day = 0; day < 7; ++day) {
    Town t = town(30, 21, day, Season::Summer, 0.0, 0.0);
    TownDay d = planDay(t, tu);
    for (const DayPlan& p : d.plans) {
      const Person& me = t.people[size_t(p.person)];
      for (const Block& b : p.blocks) {
        if (b.with != kNone && b.act != Activity::Mourn && b.act != Activity::Carried && b.act != Activity::Travel) {
          const DayPlan* o = d.planOf(b.with);
          CHECK(o != nullptr);
          if (o) {
            const Block& ob = blockAt(*o, b.start + (b.end - b.start) / 2);
            CHECK_MSG(ob.gathering == b.gathering || ob.act == Activity::Travel,
                      std::to_string(p.person) + " and " + std::to_string(b.with) + " disagree");
          }
          for (const Tie& tie : me.ties) if (tie.other == b.with) CHECK(!tie.feud);
        }
        if (b.act == Activity::Socialise) {
          Role r = Role::Street;
          for (const Place& pl : t.places) if (pl.id == b.place) r = pl.role;
          if (r == Role::Bar) CHECK_MSG(me.stage == Stage::Adult || me.stage == Stage::Elder, "a teen at the bar");
        }
        if (b.gathering >= 0) {
          const Gathering& g = d.gatherings[size_t(b.gathering)];
          if (g.act == Activity::Socialise || g.act == Activity::Play || g.act == Activity::Stroll || g.act == Activity::Meal || g.act == Activity::Visit)
          {
            int standing = 0; // carried infants don't take a place in the circle
            for (Id m : g.members) standing += t.people[size_t(m)].stage == Stage::Infant ? 0 : 1;
            CHECK_MSG(standing <= tu.maxGroup, std::to_string(standing));
          }
          bool member = false;
          for (Id m : g.members) member = member || m == p.person;
          CHECK(member);
        }
      }
    }
  }
}

static void testInfantsAreCarried() {
  std::printf("infants are never out alone\n");
  const Tuning tu = Tuning::defaults();
  int outings = 0;
  for (int day = 0; day < 7; ++day) {
    Town t = town(40, 5, day, Season::Spring, 0.0, 0.0);
    TownDay d = planDay(t, tu);
    for (const Person& p : t.people) {
      if (p.stage != Stage::Infant) continue;
      const DayPlan* dp = d.planOf(p.id);
      for (size_t k = 0; k < dp->blocks.size(); ++k) {
        const Block& b = dp->blocks[k];
        // No teleporting: a change of place goes through a carried walk.
        if (k > 0 && dp->blocks[k - 1].place != b.place) {
          Id carer = b.with != kNone ? b.with : dp->blocks[k - 1].with;
          bool walked = carer != kNone && (whereabouts(d, t, tu, carer, b.start).act == Activity::Travel ||
                                           whereabouts(d, t, tu, carer, b.start - 1).act == Activity::Travel);
          CHECK_MSG(walked, "infant " + std::to_string(p.id) + " jumps at " + std::to_string(b.start));
        }
        if (b.act == Activity::Sleep || b.act == Activity::AtHome) { CHECK(b.place == p.home); continue; }
        CHECK(b.act == Activity::Carried);
        ++outings;
        CHECK(b.with != kNone);
        Whereabouts me = whereabouts(d, t, tu, p.id, b.start);
        Whereabouts carer = whereabouts(d, t, tu, b.with, b.start);
        CHECK_MSG(me.place == carer.place, "infant " + std::to_string(p.id) + " at " + std::to_string(b.start));
        CHECK(me.travelAlpha == carer.travelAlpha && me.outdoors == carer.outdoors);
        CHECK(std::string(me.anim).find("loco_") == std::string::npos); // carried, not crawling across town
      }
    }
  }
  std::printf("  %d carried outings\n", outings);
  CHECK(outings > 0);
}

static void testFuneral() {
  std::printf("a funeral: the family comes, grief shows\n");
  const Tuning tu = Tuning::defaults();
  Town t = town(30, 3, 2, Season::Autumn, 0.2, 0.0);
  Id dead = kNone;
  for (const Person& p : t.people) {
    int k = 0;
    for (const Tie& x : p.ties) k += x.kin ? 1 : 0;
    if (k >= 3 && dead == kNone) dead = p.id;
  }
  TownEvent e;
  e.kind = EventKind::Funeral;
  e.place = placeOf(t, Role::Cemetery);
  e.startMin = tu.planMinute(10.0);
  e.durationMin = 75;
  e.subject = dead;
  e.significance = 0.7;
  std::vector<Id> kin;
  for (const Tie& x : t.people[size_t(dead)].ties) if (x.kin) { kin.push_back(x.other); e.principals.push_back(x.other); }
  t.events.push_back(e);
  for (Id k : kin) { t.people[size_t(k)].grief = 0.9; t.people[size_t(k)].grievingFor = dead; }
  TownDay d = planDay(t, tu);
  int mourners = 0;
  for (const DayPlan& p : d.plans) {
    const Block& b = blockAt(p, e.startMin + 30);
    if (b.act == Activity::Funeral) ++mourners;
  }
  for (Id k : kin) {
    const DayPlan* p = d.planOf(k);
    if (t.people[size_t(k)].stage == Stage::Infant) continue;
    CHECK(blockAt(*p, e.startMin + 30).act == Activity::Funeral);
    CHECK(p->mood == Mood::Grieving);
    Whereabouts w = whereabouts(d, t, tu, k, e.startMin + 30);
    CHECK(w.outdoors);
    CHECK(std::strlen(w.anim) > 0);
  }
  std::printf("  %d mourners for %zu kin\n", mourners, kin.size());
  CHECK(mourners > int(kin.size()));
  // Condolences: from guests to the family (who may answer); never between kin.
  auto family = [&](Id who) {
    for (Id k : kin) if (k == who) return true;
    return false;
  };
  int condole = 0, answered = 0;
  for (const Gathering& g : d.gatherings) {
    if (g.act != Activity::Funeral) continue;
    CHECK(eventOf(t, g) != nullptr);
    for (const ChatTurn& c : g.chat) {
      if (c.topic != Talk::Condole) continue;
      const Id bereaved = c.reply ? c.speaker : c.listener;
      const Id guest = c.reply ? c.listener : c.speaker;
      CHECK_MSG(family(bereaved) && !family(guest), "condolences to the family, from a guest");
      condole += c.reply ? 0 : 1;
      answered += c.reply ? 1 : 0;
    }
  }
  std::printf("  %d condolences, %d answered\n", condole, answered);
  CHECK(condole > 0);
}

static void testWeather() {
  std::printf("weather and season empty the streets\n");
  const Tuning tu = Tuning::defaults();
  int summer = 0, winter = 0;
  for (int day = 0; day < 7; ++day) {
    Town a = town(30, 9, day, Season::Summer, 0.0, 0.0);
    Town b = town(30, 9, day, Season::Winter, 0.0, 0.8);
    TownDay da = planDay(a, tu), db = planDay(b, tu);
    for (int h = 8; h <= 20; h += 2) {
      int m = tu.planMinute(double(h));
      for (const Person& p : a.people) {
        summer += whereabouts(da, a, tu, p.id, m).outdoors ? 1 : 0;
        winter += whereabouts(db, b, tu, p.id, m).outdoors ? 1 : 0;
      }
    }
  }
  std::printf("  outdoor sightings: summer %d, snowy winter %d\n", summer, winter);
  CHECK(winter * 2 < summer);
}

static void testReactions() {
  std::printf("reactions to the player\n");
  const Tuning tu = Tuning::defaults();
  Person npc;
  npc.stage = Stage::Adult;
  npc.seed = 99;
  npc.sociability = 0.3;
  PlayerTie tie;
  CHECK(std::string(reactToPlayer(tu, npc, Mood::Neutral, tie, true, 1).kind) == "Ignore");
  tie.feud = true;
  Reaction r = reactToPlayer(tu, npc, Mood::Neutral, tie, true, 1);
  CHECK(std::string(r.kind) == "Avoid" && r.keepAway > 0.0);
  tie = PlayerTie();
  tie.remembersPastSelf = true;
  CHECK(std::string(reactToPlayer(tu, npc, Mood::Neutral, tie, true, 1).kind) == "Stare");
  npc.stage = Stage::Child;
  CHECK(std::string(reactToPlayer(tu, npc, Mood::Neutral, tie, true, 1).anim) == "life_uncanny_recognition_child");
  npc.stage = Stage::Adult;
  tie = PlayerTie();
  tie.affinity = 0.5;
  tie.familiarity = 0.5;
  std::string k = reactToPlayer(tu, npc, Mood::Neutral, tie, true, 1).kind;
  CHECK(k == "Wave");
  tie.affinity = -0.6;
  CHECK(std::string(reactToPlayer(tu, npc, Mood::Neutral, tie, true, 1).kind) == "Glare");
  tie.affinity = 0.05;
  tie.familiarity = 0.2;
  CHECK(std::string(reactToPlayer(tu, npc, Mood::Neutral, tie, true, 1).kind) == "Nod");
  // Grief mutes a wave.
  tie.affinity = 0.5;
  tie.familiarity = 0.5;
  r = reactToPlayer(tu, npc, Mood::Grieving, tie, true, 1);
  CHECK(std::string(r.anim) == "social_greet_nod" && !r.approach);
  // Approach only when free.
  tie.kin = true;
  tie.familiarity = 0.9;
  bool sawHug = false;
  for (uint64_t enc = 0; enc < 20; ++enc) {
    Reaction h = reactToPlayer(tu, npc, Mood::Neutral, tie, false, enc);
    if (std::string(h.kind) == "Hug") { sawHug = true; CHECK(!h.approach); }
  }
  CHECK(sawHug);
}

static void testChatter() {
  std::printf("conversations: one voice at a time, everyone agrees who it is\n");
  const Tuning tu = Tuning::defaults();
  int spokenTurns = 0, gossip = 0, quiet = 0, repeats = 0, turns = 0, replies = 0, pairs = 0, farewells = 0;
  for (int day = 0; day < 7; ++day) {
    Town t = town(30, 21, day, Season::Summer, 0.0, 0.0);
    t.people[3].player = true;
    TownDay d = planDay(t, tu);
    for (size_t g = 0; g < d.gatherings.size(); ++g) {
      const Gathering& gath = d.gatherings[g];
      if (!tu.chatFor(gath.act)) { CHECK(gath.chat.empty()); continue; }
      Id lastSpeaker = kNone;
      const ChatTurn* prev = nullptr;
      int talkers = 0;
      for (Id m : gath.members) talkers += (!t.people[size_t(m)].player && t.people[size_t(m)].stage != Stage::Infant) ? 1 : 0;
      for (const ChatTurn& c : gath.chat) {
        ++turns;
        CHECK(chatAt(d, int(g), c.start).turn == c.turn && chatAt(d, int(g), c.end - 1).turn == c.turn);
        if (c.topic == Talk::None) { ++quiet; prev = &c; continue; }
        ++spokenTurns;
        pairs += talkers == 2 ? 1 : 0;
        gossip += c.topic == Talk::Gossip ? 1 : 0;
        CHECK(c.speaker != c.listener);
        CHECK(!t.people[size_t(c.speaker)].player && t.people[size_t(c.speaker)].stage != Stage::Infant);
        CHECK(!t.people[size_t(c.listener)].player);
        repeats += c.speaker == lastSpeaker ? 1 : 0;
        lastSpeaker = c.speaker;
        if (c.topic == Talk::Farewell) {
          ++farewells;
          CHECK(!c.reply);
          bool lastSpoken = true;
          for (const ChatTurn& later : gath.chat) lastSpoken = lastSpoken && (later.turn <= c.turn || later.topic == Talk::None);
          CHECK_MSG(lastSpoken, "goodbye before the group's last words");
        }
        // A reply answers the opener just before it, to the one who said it.
        if (c.reply) {
          ++replies;
          CHECK(prev && prev->topic == c.topic && !prev->reply && prev->speaker == c.listener && prev->listener == c.speaker);
          CHECK(c.topic == Talk::SmallTalk || c.topic == Talk::Congratulate || c.topic == Talk::Condole);
        }
        // Both are there when the turn starts.
        for (Id who : {c.speaker, c.listener}) {
          const Block& b = blockAt(*d.planOf(who), c.start);
          CHECK_MSG(b.gathering == int(g) && b.act == gath.act, "a voice from someone who isn't there");
        }
        // Everyone present agrees who is talking.
        const int mid = (c.start + c.end) / 2;
        int speaking = 0;
        for (Id who : gath.members) {
          const DayPlan* p = d.planOf(who);
          if (!p || blockAt(*p, mid).gathering != int(g) || blockAt(*p, mid).act != gath.act) continue;
          const Whereabouts w = whereabouts(d, t, tu, who, mid);
          if (t.people[size_t(who)].stage == Stage::Infant || t.people[size_t(who)].player) { CHECK(!w.speaking); continue; }
          CHECK(w.talk == c.topic && w.speaker == c.speaker && w.reply == c.reply);
          speaking += w.speaking ? 1 : 0;
        }
        // The speaker talks unless they've already left (a turn is a few minutes).
        const Block& sb = blockAt(*d.planOf(c.speaker), mid);
        CHECK(speaking == ((sb.gathering == int(g) && sb.act == gath.act) ? 1 : 0));
        prev = &c;
      }
    }
  }
  std::printf("  %d turns: %d spoken (%d gossip, %d replies, %d in pairs), %d quiet, %d same voice twice running\n", turns, spokenTurns,
              gossip, replies, pairs, quiet, repeats);
  CHECK(spokenTurns > 50 && gossip > 0 && quiet > 0 && replies > 0 && pairs > 0);
  CHECK(repeats == 0); // nobody speaks two turns running, in pairs too
  std::printf("  %d goodbyes\n", farewells);
  CHECK(farewells > 0);
  // The conversation never changes the plan's hash.
  {
    Town t = town(30, 21, 2, Season::Summer, 0.0, 0.0);
    TownDay d = planDay(t, tu);
    const uint64_t h = hashTownDay(d);
    for (Gathering& g : d.gatherings) g.chat.clear();
    CHECK(hashTownDay(d) == h);
  }

  // Bands follow interactions.json.
  CHECK(bandOf(tu, 0.9, 0.9, true, false) == Band::Partner);
  CHECK(bandOf(tu, -0.9, 0.9, false, true) == Band::Family);
  CHECK(bandOf(tu, -0.5, 0.5, false, false) == Band::Enemy);
  CHECK(bandOf(tu, 0.8, 0.7, false, false) == Band::Close);
  CHECK(bandOf(tu, 0.5, 0.2, false, false) == Band::Friend);
  CHECK(bandOf(tu, 0.1, 0.2, false, false) == Band::Acquaintance);
  CHECK(bandOf(tu, 0.1, 0.05, false, false) == Band::Stranger);

  // Mourners and wedding guests.
  Person npc;
  npc.stage = Stage::Adult;
  npc.seed = 7;
  PlayerTie tie;
  tie.kin = true;
  tie.familiarity = 0.6;
  Reaction r = reactToPlayer(tu, npc, Mood::Grieving, tie, true, 3, Activity::Funeral);
  CHECK(std::string(r.anim) == "social_hug_long_comfort" && r.say == Talk::Condole && r.band == Band::Family);
  tie = PlayerTie();
  r = reactToPlayer(tu, npc, Mood::Grieving, tie, true, 3, Activity::Funeral);
  CHECK(std::string(r.kind) == "Glance" && r.say == Talk::None); // strangers at a funeral only look
  tie.feud = true;
  tie.familiarity = 0.6;
  r = reactToPlayer(tu, npc, Mood::Neutral, tie, true, 3, Activity::Wedding);
  CHECK(std::string(r.kind) == "Avoid" && r.say == Talk::None); // an enemy at a wedding keeps away
  tie = PlayerTie();
  tie.familiarity = 0.3;
  r = reactToPlayer(tu, npc, Mood::Neutral, tie, true, 3, Activity::Wedding);
  CHECK(std::string(r.kind) == "Wave" && r.say == Talk::Congratulate);
  tie.affinity = 0.5;
  tie.familiarity = 0.5;
  r = reactToPlayer(tu, npc, Mood::Neutral, tie, true, 1, Activity::Stroll);
  CHECK(std::string(r.kind) == "Wave" && r.say == Talk::Greet && r.band == Band::Friend);
}

static void testJourneys() {
  std::printf("journeys: who drives, cycles or walks\n");
  const Tuning tu = Tuning::defaults();
  Town t = town(30, 21, 2, Season::Summer, 0.0, 0.0);
  t.people[3].player = true;
  const TownDay d = planDay(t, tu);
  const std::vector<Journey> js = journeys(d, t, tu);
  int walks = 0, bikes = 0, drives = 0, travel = 0;
  for (const DayPlan& p : d.plans) {
    const Person& who = t.people[size_t(p.person)];
    if (who.player || who.stage == Stage::Infant) continue;
    for (const Block& b : p.blocks) travel += b.act == Activity::Travel ? 1 : 0;
  }
  CHECK(int(js.size()) == travel); // every travel block of everyone but the player and babies
  std::map<Id, std::set<Id>> driversOf; // home -> who drove
  for (size_t k = 0; k < js.size(); ++k) {
    const Journey& j = js[k];
    const Person& p = t.people[size_t(j.person)];
    CHECK(!p.player && p.stage != Stage::Infant);
    CHECK(j.departHour >= 0.0 && j.departHour < 24.0 && j.arriveMinute > j.departMinute);
    if (k) CHECK(js[k - 1].departMinute < j.departMinute || (js[k - 1].departMinute == j.departMinute && js[k - 1].person <= j.person));
    if (j.mode == TravelMode::Drive) {
      ++drives;
      CHECK(p.stage == Stage::Adult || p.stage == Stage::Elder);
      CHECK(p.age >= tu.journeys.minDriverAge);
      driversOf[p.home].insert(p.id);
    } else if (j.mode == TravelMode::Bike) {
      ++bikes;
      CHECK(p.stage == Stage::Child || p.stage == Stage::Teen);
      CHECK(j.metres >= tu.journeys.bikeOverMetres);
    } else {
      ++walks;
    }
  }
  for (const auto& h : driversOf) CHECK_MSG(h.second.size() == 1, "one car per household");
  std::printf("  %zu journeys: %d walked, %d cycled, %d driven\n", js.size(), walks, bikes, drives);
  CHECK(walks > 0);
  // Same input, same journeys.
  const std::vector<Journey> again = journeys(d, t, tu);
  CHECK(again.size() == js.size());
  for (size_t k = 0; k < js.size() && k < again.size(); ++k) CHECK(again[k].mode == js[k].mode && again[k].person == js[k].person);
  // Everyone drives when every trip is long enough and the car is free.
  Tuning eager = tu;
  eager.journeys.driveOverMetres = 0.0;
  int eagerDrives = 0;
  for (const Journey& j : journeys(d, t, eager)) eagerDrives += j.mode == TravelMode::Drive ? 1 : 0;
  CHECK(eagerDrives >= drives);
  // A household's driver drives every trip that goes somewhere once they hold the car; nobody past maxDriverAge drives.
  for (const Journey& j : js) {
    const Person& p = t.people[size_t(j.person)];
    if (j.mode == TravelMode::Drive) CHECK(p.age <= tu.journeys.maxDriverAge);
  }
  for (const auto& h : driversOf) {
    const Id driver = *h.second.begin();
    bool holds = false;
    for (const Journey& j : js) {
      if (j.person != driver) continue;
      holds = holds || j.mode == TravelMode::Drive;
      if (holds && j.metres > 0.0) CHECK_MSG(j.mode == TravelMode::Drive, "the driver keeps the car");
    }
  }
  // Every child or teen old enough cycles every long trip when the share is 1, never a short one.
  Tuning bikers = tu;
  bikers.journeys.bikeShare = 1.0;
  int cycled = 0;
  for (int seed = 0; seed < 4; ++seed) {
    Town bt = town(40, 30 + seed, 2, Season::Summer, 0.0, 0.0);
    const TownDay bd = planDay(bt, bikers);
    for (const Journey& j : journeys(bd, bt, bikers)) {
      const Person& p = bt.people[size_t(j.person)];
      const bool young = p.stage == Stage::Child || p.stage == Stage::Teen;
      const bool eligible = young && p.age >= bikers.journeys.minBikeAge && j.metres >= bikers.journeys.bikeOverMetres;
      CHECK(eligible == (j.mode == TravelMode::Bike));
      cycled += j.mode == TravelMode::Bike ? 1 : 0;
    }
  }
  CHECK_MSG(cycled > 0, "some children cycle");
  // Boarding: a driver who was outdoors just before walks journeyBoardMinutes first, else is in the car at once.
  {
    Tuning eager2 = tu;
    eager2.journeys.driveOverMetres = 0.0;
    int boarded = 0, walkedFirst = 0, alighted = 0;
    for (int seed = 0; seed < 4; ++seed) {
      Town bt = town(40, 50 + seed, 2, Season::Summer, 0.0, 0.0);
      const TownDay bd = planDay(bt, eager2);
      for (const Journey& j : journeys(bd, bt, eager2)) {
        CHECK(j.boardMinute >= j.departMinute && (j.boardMinute < j.arriveMinute || j.boardMinute == j.departMinute));
        CHECK(j.boardHour >= 0.0 && j.boardHour < 24.0 && j.alightHour >= 0.0 && j.alightHour < 24.0);
        CHECK(j.alightMinute >= j.boardMinute && j.alightMinute <= j.arriveMinute);
        if (j.mode != TravelMode::Drive) {
          CHECK(j.boardMinute == j.departMinute && j.carAt == kNone && j.alightMinute == j.arriveMinute);
          continue;
        }
        // Getting out: only where they'll stay outdoors (never a landmark or home for the night),
        // and the car keeps half of what's left after boarding at least.
        const bool outAfter = j.to != kNone && j.to < kLandmarkIdBase && j.arriveMinute < kMinutesPerDay &&
                              whereabouts(bd, bt, eager2, j.person, j.arriveMinute).outdoors;
        if (!outAfter) CHECK(j.alightMinute == j.arriveMinute);
        if (outAfter) {
          ++alighted;
          const int board = int(eager2.journeys.boardMinutes + 0.5);
          CHECK(j.alightMinute == j.arriveMinute - std::min(board, (j.arriveMinute - j.boardMinute) / 2));
          CHECK(j.alightMinute - j.boardMinute >= (j.arriveMinute - j.boardMinute + 1) / 2);
          if (j.alightMinute < j.arriveMinute) {
            CHECK(alighting(j, j.alightMinute) && !inCar(j, j.alightMinute) && !alighting(j, j.arriveMinute));
            if (j.alightMinute > j.boardMinute) CHECK(inCar(j, j.alightMinute - 1));
          }
        }
        CHECK(j.carAt == (j.from != kNone ? j.from : bt.people[size_t(j.person)].home));
        ++boarded;
        const bool wasOut = j.departMinute > 0 && j.carAt < kLandmarkIdBase &&
                            whereabouts(bd, bt, eager2, j.person, j.departMinute - 1).outdoors;
        if (!wasOut) { CHECK(j.boardMinute == j.departMinute); continue; }
        ++walkedFirst;
        const int board = int(eager2.journeys.boardMinutes + 0.5);
        CHECK(j.boardMinute == j.departMinute + std::min(board, (j.arriveMinute - j.departMinute) / 2));
        CHECK(j.arriveMinute - j.boardMinute >= (j.arriveMinute - j.departMinute + 1) / 2); // the car gets half at least
        if (j.boardMinute > j.departMinute) CHECK(boarding(j, j.departMinute) && !boarding(j, j.boardMinute));
        CHECK(!inCar(j, j.departMinute) || j.boardMinute == j.departMinute);
        CHECK(inCar(j, j.boardMinute));
      }
    }
    std::printf("  boarding: %d drives, %d walked to the car first, %d got out to walk the last bit\n", boarded, walkedFirst,
                alighted);
    CHECK(boarded > 0 && walkedFirst > 0 && alighted > 0);
    Tuning none = eager2;
    none.journeys.boardMinutes = 0.0;
    Town bt = town(40, 50, 2, Season::Summer, 0.0, 0.0);
    for (const Journey& j : journeys(planDay(bt, none), bt, none))
      CHECK(j.boardMinute == j.departMinute && j.alightMinute == j.arriveMinute);
  }
  // journeyAt finds each journey at every minute it covers, and nothing outside travel.
  const JourneyIndex idx = indexJourneys(js);
  for (const Journey& j : js) {
    CHECK(journeyAt(js, idx, j.person, j.departMinute) == &j);
    CHECK(journeyAt(js, idx, j.person, j.arriveMinute - 1) == &j);
    const Journey* after = journeyAt(js, idx, j.person, j.arriveMinute);
    CHECK(after != &j);
  }
  for (const DayPlan& p : d.plans)
    for (const Block& b : p.blocks)
      if (b.act != Activity::Travel && b.end > b.start) CHECK(journeyAt(js, idx, p.person, b.start) == nullptr);
  CHECK(journeyAt(js, idx, Id(999999), 600) == nullptr);
  std::printf("  with bikeShare 1: %d cycled\n", cycled);
}

static void testBadInput() {
  std::printf("bad input is refused or harmless\n");
  Tuning t;
  std::string err;
  // Hours out of a day, durations past a day, and absurd numbers are refused.
  CHECK(!fromJson("{\"dayStartHour\": -1e12}", t, err) && !err.empty());
  CHECK(!fromJson("{\"churchHour\": 1e300}", t, err));
  CHECK(!fromJson("{\"churchHours\": -2}", t, err));
  CHECK(!fromJson("{\"maxGroup\": 1e12}", t, err));
  CHECK(fromJson("{\"churchHour\": 9.5}", t, err) && t.churchHour == 9.5);
  // planMinute never overflows, whatever it's handed.
  Tuning d = Tuning::defaults();
  d.dayStartHour = -1e12;
  CHECK(d.planMinute(10.0) >= 0 && d.planMinute(10.0) < kMinutesPerDay);
  d = Tuning::defaults();
  CHECK(d.planMinute(1e300) == 0 && d.planMinute(-1e300) == 0);
  CHECK(d.planMinute(29.0) == d.planMinute(5.0)); // wraps
  // Events with no length, or outside the day, are skipped; repeated people plan once.
  Town town = ::town(4, 9, 1, Season::Summer, 0.0, 0.0);
  TownEvent e;
  e.kind = EventKind::Funeral;
  e.place = town.places[0].id;
  e.startMin = 300;
  e.durationMin = 0;
  e.principals.push_back(town.people[0].id);
  town.events.push_back(e);
  e.durationMin = -60;
  town.events.push_back(e);
  e.durationMin = 60;
  e.startMin = kMinutesPerDay + 10;
  town.events.push_back(e);
  e.startMin = 600;
  e.durationMin = 2147483647; // would overflow start + duration
  town.events.push_back(e);
  town.people.push_back(town.people[1]);
  const TownDay day = planDay(town, d);
  CHECK_MSG(validate(day).empty(), validate(day));
  CHECK(day.plans.size() == town.people.size() - 1);
}

static void testSpeech() {
  std::printf("speech: Narrative's talk lines by band, tokens filled or the line skipped\n");
  std::string text;
  CHECK(readFile(std::string(IHNPC_DATA_DIR) + "/Narrative/interactions.json", text));
  TalkBank bank;
  std::string err;
  CHECK_MSG(loadTalkBank(text, bank, err), err);
  for (size_t b = 0; b < size_t(Band::Count); ++b) CHECK_MSG(!bank.opener[b].empty(), toString(Band(b)));
  std::string out;
  CHECK(fillTokens("Hi, {other_first}. I'm {first}.", {{"first", "Ada"}, {"other_first", "Bo"}}, out) && out == "Hi, Bo. I'm Ada.");
  CHECK(!fillTokens("How's the {job}?", {{"first", "Ada"}}, out));
  CHECK(!fillTokens("broken {first", {{"first", "Ada"}}, out));
  const std::map<std::string, std::string> tok = {{"first", "Ada"}, {"other_first", "Bo"}};
  for (uint64_t salt = 0; salt < 50; ++salt) {
    for (size_t b = 0; b < size_t(Band::Count); ++b) {
      const std::string a = pickLine(bank, Band(b), false, tok, salt);
      CHECK(a == pickLine(bank, Band(b), false, tok, salt)); // the same turn says the same thing
      CHECK(a.find('{') == std::string::npos);
    }
  }
  // A reply with the opener's salt answers that opener (lines come in pairs).
  for (uint64_t salt = 0; salt < 40; ++salt) {
    const std::string o = pickLine(bank, Band::Family, false, tok, salt);
    const std::string r = pickLine(bank, Band::Family, true, tok, salt);
    for (size_t i = 0; i < bank.opener[size_t(Band::Family)].size(); ++i) {
      std::string oi;
      if (fillTokens(bank.opener[size_t(Band::Family)][i], tok, oi) && oi == o && i < bank.reply[size_t(Band::Family)].size()) {
        std::string ri;
        CHECK(fillTokens(bank.reply[size_t(Band::Family)][i], tok, ri) && ri == r);
      }
    }
  }
  TalkBank none;
  CHECK(!loadTalkBank("{\"interactions\": []}", none, err));
  CHECK(pickLine(none, Band::Friend, false, tok, 1).empty());
  // npc_lines.json: banks by feeling, child condolences, greeting asides.
  const Tuning tu = Tuning::defaults();
  NpcLines nl;
  CHECK(loadNpcLines("{\"banks\":{\"condolence\":{\"byBand\":{\"loved\":[\"Oh, {other_first}. {first} was the best of us.\"],"
                     "\"neutral\":[\"Sorry about {name}. {He_She} was kind.\", \"{job} line\"]},"
                     "\"byBandChild\":{\"loved\":[\"Oh, {other_first}. Little {first}.\"]}},"
                     "\"greeting\":{\"byBand\":{\"liked\":[\"Hey, {other_first}.\"]},"
                     "\"byTimeOfDay\":{\"morning\":[\"Morning!\"]},\"bySeason\":{\"winter\":[\"Cold one.\"]}}}}", nl, err));
  const std::map<std::string, std::string> about = {{"other_first", "Ann"}, {"first", "Bo"}, {"name", "Bo Vance"}, {"He_She", "He"}};
  CHECK(pickNpcLine(nl, LineKind::Condolence, Feeling::Loved, false, about, 3) == "Oh, Ann. Bo was the best of us.");
  CHECK(pickNpcLine(nl, LineKind::Condolence, Feeling::Loved, true, about, 3) == "Oh, Ann. Little Bo.");
  CHECK(pickNpcLine(nl, LineKind::Condolence, Feeling::Neutral, true, about, 3) == "Sorry about Bo Vance. He was kind."); // no child line: adult bank
  for (uint64_t salt = 0; salt < 20; ++salt) // never the line with a token nobody gave
    CHECK(pickNpcLine(nl, LineKind::Condolence, Feeling::Neutral, false, about, salt) == "Sorry about Bo Vance. He was kind.");
  CHECK(pickNpcLine(nl, LineKind::Farewell, Feeling::Liked, false, about, 1).empty());
  int asides = 0, hellos = 0;
  for (uint64_t salt = 0; salt < 1000; ++salt) {
    const std::string g = pickGreeting(nl, tu, Feeling::Liked, 8 * 60, Season::Winter, about, salt);
    asides += (g == "Morning!" || g == "Cold one.") ? 1 : 0;
    hellos += g == "Hey, Ann." ? 1 : 0;
  }
  CHECK(asides + hellos == 1000 && asides > 120 && asides < 280); // greetingAsideShare 0.2
  CHECK(feelingOf(tu, Band::Partner, 0.0) == Feeling::Loved && feelingOf(tu, Band::Enemy, -0.9) == Feeling::Hated);
  CHECK(feelingOf(tu, Band::Family, -0.6) == Feeling::Hated && feelingOf(tu, Band::Family, 0.2) == Feeling::Liked);
  CHECK(feelingOf(tu, Band::Family, 0.8) == Feeling::Loved && feelingOf(tu, Band::Partner, -0.5) == Feeling::Hated);
  CHECK(feelingOf(tu, Band::Stranger, -0.2) == Feeling::Disliked && feelingOf(tu, Band::Acquaintance, 0.1) == Feeling::Neutral);
  NpcLines empty;
  CHECK(!loadNpcLines("{\"banks\":{}}", empty, err));
  // The real banks load, when Narrative's file is here.
  std::string real;
  if (readFile(std::string(IHNPC_DATA_DIR) + "/Narrative/npc_lines.json", real)) {
    NpcLines rl;
    CHECK_MSG(loadNpcLines(real, rl, err), err);
    for (size_t f = 0; f < size_t(Feeling::Count); ++f) CHECK(!rl.byFeeling[size_t(LineKind::Condolence)][f].empty());
  }
}

// Does segment p-q cross the rectangle (centre c, half sizes hx along u, hy along v)?
static bool segmentHitsBox(const Pt& p, const Pt& q, double cx, double cy, double ux, double uy, double hx, double hy) {
  // Into box coordinates, then clip the segment against the box (Liang-Barsky).
  const double vx = -uy, vy = ux;
  const double px = (p.x - cx) * ux + (p.y - cy) * uy, py = (p.x - cx) * vx + (p.y - cy) * vy;
  const double qx = (q.x - cx) * ux + (q.y - cy) * uy, qy = (q.x - cx) * vx + (q.y - cy) * vy;
  double t0 = 0, t1 = 1;
  const double dx = qx - px, dy = qy - py;
  const double P[4] = {-dx, dx, -dy, dy}, Q[4] = {px + hx, hx - px, py + hy, hy - py};
  for (int k = 0; k < 4; ++k) {
    if (P[k] == 0) { if (Q[k] < 0) return false; continue; }
    const double r = Q[k] / P[k];
    if (P[k] < 0) { if (r > t1) return false; if (r > t0) t0 = r; }
    else { if (r < t0) return false; if (r < t1) t1 = r; }
  }
  return t0 < t1;
}

// The first Travel block from `from` to `to` in someone's plan (its length in minutes, or -1).
static int travelLength(const TownDay& d, Id person, Id from, Id to) {
  for (const DayPlan& p : d.plans) {
    if (p.person != person) continue;
    for (const Block& b : p.blocks)
      if (b.act == Activity::Travel && b.from == from && b.place == to) return b.end - b.start;
  }
  return -1;
}

static bool sameWalks(const std::vector<WalkDistance>& x, const std::vector<WalkDistance>& y) {
  if (x.size() != y.size()) return false;
  for (size_t k = 0; k < x.size(); ++k)
    if (x[k].a != y[k].a || x[k].b != y[k].b || x[k].metres != y[k].metres) return false;
  return true;
}

static void testStreetWalkTimes() {
  std::printf("streets: with a street graph, walks are timed by the real route\n");
  const Tuning tu = Tuning::defaults();
  StreetGraph g;
  std::string err;
  // An L of streets, 600 m each way: the route goes round the corner.
  CHECK(loadStreets("{\"nodes\":[{\"id\":0,\"location\":[0,0,0]},{\"id\":1,\"location\":[60000,0,0]},{\"id\":2,\"location\":[60000,60000,0]}],"
                    "\"edges\":[{\"from\":0,\"to\":1,\"width\":800,\"sidewalk\":200},{\"from\":1,\"to\":2,\"width\":800,\"sidewalk\":200}]}", g, err));
  Town t;
  auto place = [&](Id id, Role r, double x, double y, bool standing) {
    Place p; p.id = id; p.role = r; p.x = x; p.y = y; p.standing = standing; t.places.push_back(p);
  };
  const Id church = kLandmarkIdBase + 1;
  place(church, Role::Church, 300, -12, true); // a landmark (the game's ids)
  place(7, Role::Home, 10, 8, true);
  place(12, Role::Work, 608, 590, true);       // round the corner from home
  place(3, Role::Store, 590, 12, true);
  place(5, Role::Home, 300, 8, true);          // nobody lives here: not filled
  place(9, Role::Store, 400, 12, false);       // a ruin: nobody goes there, not filled
  Person p; p.id = 1; p.home = 7; p.work = 12; p.seed = 11; t.people.push_back(p);
  const double straight = std::sqrt(598.0 * 598.0 + 582.0 * 582.0) * tu.detour;
  const double speed = tu.rhythmFor(Stage::Adult).walkSpeed * 60.0;
  CHECK(walkMetres(t, tu, 7, 12) == straight); // no graph yet
  const TownDay before = planDay(t, tu);
  const int walkBefore = travelLength(before, 1, 7, 12);
  CHECK(walkBefore > 0);

  // Filled: 3, 7, 12 and the church, sorted by (a, b); never 5 or 9.
  CHECK(fillWalkDistances(t, g, tu) == 6);
  const Id want[6][2] = {{3, 7}, {3, 12}, {3, church}, {7, 12}, {7, church}, {12, church}};
  auto door = [&](Id id) {
    for (const Place& q : t.places) if (q.id == id) return Pt{q.x, q.y, q.z};
    return Pt{};
  };
  for (size_t k = 0; k < 6 && k < t.walks.size(); ++k) {
    CHECK(t.walks[k].a == want[k][0] && t.walks[k].b == want[k][1]);
    CHECK(t.walks[k].metres == routeLength(walkRoute(g, tu, door(t.walks[k].a), door(t.walks[k].b))));
  }
  for (const WalkDistance& w : t.walks) CHECK(w.a != 5 && w.b != 5 && w.a != 9 && w.b != 9);
  const double real = routeLength(walkRoute(g, tu, Pt{10, 8, 0}, Pt{608, 590, 0}));
  CHECK(real > straight); // round the corner is longer than the planner's guess
  // A mid-table pair (row 3), either way round.
  CHECK(walkMetres(t, tu, 12, 7) == t.walks[3].metres && walkMetres(t, tu, 7, 12) == real);
  CHECK(walkMetres(t, tu, church, 3) == t.walks[2].metres);
  CHECK(travelMinutes(t, tu, 7, 12, Stage::Adult) == int(real / speed + 0.5));
  CHECK(travelMinutes(t, tu, 7, 12, Stage::Adult) > int(straight / speed + 0.5));
  // The plan's walk to work grows with the streets.
  const TownDay after = planDay(t, tu);
  CHECK(validate(after).empty());
  const int walkAfter = travelLength(after, 1, 7, 12);
  CHECK(walkAfter > walkBefore);
  // Unfilled pairs keep the straight line x detour.
  CHECK(walkMetres(t, tu, 7, 5) == (300.0 - 10.0) * tu.detour);
  CHECK(walkMetres(t, tu, 7, 9) == std::sqrt(390.0 * 390.0 + 4.0 * 4.0) * tu.detour);
  CHECK(walkMetres(t, tu, 7, 99) < 0); // unknown place
  // A repeated id: the first place wins, in the table and outside it.
  Town dup = t;
  dup.places.push_back(dup.places[2]); // another 12, far away
  dup.places.back().x = 5000.0;
  CHECK(fillWalkDistances(dup, g, tu) == 6 && sameWalks(dup.walks, t.walks));
  dup.places.push_back(dup.places[4]); // another 5 (not filled)
  dup.places.back().x = 5000.0;
  CHECK(walkMetres(dup, tu, 7, 5) == (300.0 - 10.0) * tu.detour);
  // No graph: no table.
  Town bare = t;
  CHECK(fillWalkDistances(bare, StreetGraph(), tu) == 0 && bare.walks.empty());
  CHECK(walkMetres(bare, tu, 7, 12) == straight);
}

static void testStreetWalkCache() {
  std::printf("streets: the walk cache fills the same table, and re-routes moved doors\n");
  const Tuning tu = Tuning::defaults();
  StreetGraph g;
  std::string err;
  CHECK(loadStreets("{\"nodes\":[{\"id\":0,\"location\":[0,0,0]},{\"id\":1,\"location\":[60000,0,0]},{\"id\":2,\"location\":[60000,60000,0]}],"
                    "\"edges\":[{\"from\":0,\"to\":1,\"width\":800,\"sidewalk\":200},{\"from\":1,\"to\":2,\"width\":800,\"sidewalk\":200}]}", g, err));
  Town t = synth::makeTown(12, 5, tu);
  WalkCache cache;
  Town fresh = t;
  const int n = fillWalkDistances(fresh, g, tu);
  CHECK(n > 20);
  CHECK(fillWalkDistances(t, g, tu, &cache) == n && sameWalks(t.walks, fresh.walks)); // cold
  CHECK(cache.pairs.size() == size_t(n));
  CHECK(fillWalkDistances(t, g, tu, &cache) == n && sameWalks(t.walks, fresh.walks)); // warm
  // Move one door: its pairs are routed again, the rest are kept.
  const Id moved = t.walks[0].a;
  std::map<std::pair<Id, Id>, double> old;
  for (const auto& e : cache.pairs) old[e.first] = e.second.metres;
  for (Place& p : t.places) if (p.id == moved) { p.x += 250.0; p.y += 400.0; break; }
  fresh = t;
  fillWalkDistances(fresh, g, tu);
  CHECK(fillWalkDistances(t, g, tu, &cache) == n && sameWalks(t.walks, fresh.walks));
  int changed = 0, kept = 0;
  for (const auto& e : cache.pairs) {
    const bool touches = e.first.first == moved || e.first.second == moved;
    if (e.second.metres != old[e.first]) { ++changed; CHECK(touches); }
    if (!touches) { ++kept; CHECK(e.second.metres == old[e.first]); }
  }
  CHECK(changed > 0 && kept > 0);
  // Someone moves out of a house nobody else uses: its pairs leave the cache.
  Id left = kNone;
  for (Person& p : t.people) if (p.home != kNone) { left = p.home; break; }
  for (Person& p : t.people) if (p.home == left) p.home = kNone;
  bool usedElsewhere = false;
  for (const Person& p : t.people) usedElsewhere = usedElsewhere || p.work == left;
  fresh = t;
  const int m = fillWalkDistances(fresh, g, tu);
  CHECK(fillWalkDistances(t, g, tu, &cache) == m && sameWalks(t.walks, fresh.walks));
  CHECK(cache.pairs.size() == size_t(m));
  if (!usedElsewhere) CHECK(m < n);
  // No graph: the table empties and the cache is left alone.
  CHECK(fillWalkDistances(t, StreetGraph(), tu, &cache) == 0 && t.walks.empty() && cache.pairs.size() == size_t(m));
}

static void testStreetWalkHash() {
  std::printf("streets: a synthetic town on a street grid plans the same everywhere\n");
  const Tuning tu = Tuning::defaults();
  // Two east-west streets and four north-south ones over the synthetic town (cm).
  StreetGraph g;
  std::string err;
  CHECK(loadStreets("{\"nodes\":["
                    "{\"id\":0,\"location\":[-10000,0,0]},{\"id\":1,\"location\":[30000,0,0]},{\"id\":2,\"location\":[60000,0,0]},{\"id\":3,\"location\":[90000,0,0]},"
                    "{\"id\":4,\"location\":[-10000,40000,0]},{\"id\":5,\"location\":[30000,40000,0]},{\"id\":6,\"location\":[60000,40000,0]},{\"id\":7,\"location\":[90000,40000,0]},"
                    "{\"id\":8,\"location\":[-10000,-15000,0]},{\"id\":9,\"location\":[30000,-15000,0]}],"
                    "\"edges\":[{\"from\":0,\"to\":1},{\"from\":1,\"to\":2},{\"from\":2,\"to\":3},"
                    "{\"from\":4,\"to\":5},{\"from\":5,\"to\":6},{\"from\":6,\"to\":7},"
                    "{\"from\":0,\"to\":4},{\"from\":1,\"to\":5},{\"from\":2,\"to\":6},{\"from\":3,\"to\":7},"
                    "{\"from\":8,\"to\":0},{\"from\":9,\"to\":1},{\"from\":8,\"to\":9}]}", g, err));
  CHECK_MSG(err.empty(), err);
  Town t = town(30, 7, 1, Season::Summer, 0.0, 0.0);
  const uint64_t plain = hashTownDay(planDay(t, tu));
  CHECK(fillWalkDistances(t, g, tu) > 0);
  const TownDay d = planDay(t, tu);
  CHECK_MSG(validate(d).empty(), validate(d));
  const uint64_t h = hashTownDay(d);
  CHECK(h != plain); // the streets change the day
  // Fixed across compilers (GCC, Clang, MSVC must agree). Update only on purpose.
  std::printf("  street day hash %016llx\n", (unsigned long long)h);
  CHECK_MSG(h == 0x6f77857a0c20f286ull, "the street day hash changed: if on purpose, pin the new value here");
}

static void testStreets() {
  std::printf("streets: routes keep to the pavement, never through a house\n");
  const Tuning tu = Tuning::defaults();
  // A plain street along +X with lanes either side.
  {
    StreetGraph g;
    std::string err;
    CHECK(loadStreets("{\"nodes\":[{\"id\":0,\"location\":[0,0,0]},{\"id\":1,\"location\":[10000,0,0]},{\"id\":2,\"location\":[10000,10000,0]}],"
                      "\"edges\":[{\"from\":0,\"to\":1,\"width\":800,\"sidewalk\":200},{\"from\":1,\"to\":2,\"width\":800,\"sidewalk\":200}]}", g, err));
    CHECK(g.edges.size() == 2 && g.nodeEdges[1].size() == 2);
    Pt a{10, 8, 0}, b{60, 8, 0}, c{60, -8, 0};
    std::vector<Pt> r = walkRoute(g, tu, a, b);
    CHECK(r.front().x == a.x && r.back().x == b.x);
    for (size_t k = 1; k + 1 < r.size(); ++k) CHECK_MSG(r[k].y > 4.0, "walks on its own side, off the road"); // kerb at 4 m
    r = walkRoute(g, tu, a, c); // crosses once, near the end
    int crossings = 0;
    for (size_t k = 0; k + 1 < r.size(); ++k) crossings += (r[k].y > 0) != (r[k + 1].y > 0) ? 1 : 0;
    CHECK(crossings == 1);
    CHECK(r[r.size() - 3].x > 55.0); // the crossing is at the goal, not at the start
    // Round the corner onto the second street.
    Pt d{108, 50, 0};
    r = walkRoute(g, tu, a, d);
    CHECK(routeLength(r) < 10 + 90 + 50 + 20);
    for (size_t k = 1; k + 1 < r.size(); ++k) {
      // Never cuts across the block inside the corner (x < 95, y > 5).
      CHECK_MSG(!(r[k].x < 95.0 && r[k].y > 15.0), "cut the corner");
    }
    const Pt mid = pointAlong(r, 0.5);
    CHECK(mid.x >= 0 && mid.x <= 120);
    // Next door: straight over.
    CHECK(walkRoute(g, tu, a, Pt{15, 8, 0}).size() == 2);
    Pt pv;
    CHECK(pavementNear(g, tu, Pt{30, 20, 0}, 2.0, pv));
    CHECK(pv.y > 4.0 && pv.y < 6.0 && pv.x > 31.0 && pv.x < 33.0);
    CHECK(!pavementNear(g, tu, Pt{30, 500, 0}, 2.0, pv)); // nowhere near a street
  }
  // A sharp junction (a 160 degree turn): the corner must not shoot down the street.
  {
    StreetGraph g;
    std::string err;
    CHECK(loadStreets("{\"nodes\":[{\"id\":0,\"location\":[0,0,0]},{\"id\":1,\"location\":[10000,0,0]},{\"id\":2,\"location\":[0,3600,0]}],"
                      "\"edges\":[{\"from\":0,\"to\":1,\"width\":800,\"sidewalk\":200},{\"from\":1,\"to\":2,\"width\":800,\"sidewalk\":200}]}", g, err));
    for (int side = -1; side <= 1; side += 2) {
      const std::vector<Pt> r = walkRoute(g, tu, Pt{20, 8.0 * side, 0}, Pt{30, 36.0 * 0.7 + 8.0 * side, 0});
      double far = 0;
      for (const Pt& q : r) far = q.x > far ? q.x : far;
      CHECK_MSG(far < 100.0 + 3.0 * 5.0 + 1.0, "sharp corner overshoots the junction");
    }
  }
  // The real town: door to door between houses never passes through another house.
  std::string roads, lots;
  CHECK(readFile(std::string(IHNPC_DATA_DIR) + "/Town/roads.json", roads));
  CHECK(readFile(std::string(IHNPC_DATA_DIR) + "/Town/lots.json", lots));
  StreetGraph g;
  std::string err;
  CHECK_MSG(loadStreets(roads, g, err), err);
  JsonValue root;
  CHECK(parseJson(lots, root, err));
  struct Box { double cx, cy, ux, uy, hx, hy; Pt door; };
  std::vector<Box> boxes;
  for (const JsonValue& l : root.get("lots")->array) {
    const JsonValue* tr = l.get("transform");
    const JsonValue* fp = l.get("footprint");
    if (!tr || !fp || fp->type != JsonValue::Type::Array) continue;
    const JsonValue* loc = tr->get("location");
    const JsonValue* yaw = tr->get("yaw");
    Box b;
    b.cx = loc->array[0].number / 100.0;
    b.cy = loc->array[1].number / 100.0;
    const double rad = (yaw ? yaw->number : 0.0) * 3.14159265358979 / 180.0;
    b.ux = std::cos(rad); b.uy = std::sin(rad);       // local +X (frontage)
    b.hx = fp->array[0].number / 200.0 - 0.3;          // a little inside the walls
    b.hy = fp->array[1].number / 200.0 - 0.3;
    // Door on local -Y: centre - v * depth/2, v = (-uy, ux).
    b.door = Pt{b.cx + b.uy * (b.hy + 0.3), b.cy - b.ux * (b.hy + 0.3), 0};
    boxes.push_back(b);
  }
  CHECK(boxes.size() > 200);
  int routes = 0, hits = 0, onStreets = 0;
  double walked = 0, straight = 0;
  for (size_t i = 0; i < boxes.size(); i += 7) {
    for (size_t j = 3; j < boxes.size(); j += 29) {
      if (i == j) continue;
      const std::vector<Pt> r = walkRoute(g, tu, boxes[i].door, boxes[j].door);
      ++routes;
      onStreets += r.size() > 2 ? 1 : 0;
      walked += routeLength(r);
      straight += std::sqrt((boxes[i].door.x - boxes[j].door.x) * (boxes[i].door.x - boxes[j].door.x) +
                            (boxes[i].door.y - boxes[j].door.y) * (boxes[i].door.y - boxes[j].door.y));
      for (size_t k = 0; k + 1 < r.size(); ++k) {
        for (size_t h = 0; h < boxes.size(); ++h) {
          if ((k == 0 && h == i) || (k + 2 == r.size() && h == j)) continue; // leaving and entering their own door
          const Box& b = boxes[h];
          if (segmentHitsBox(r[k], r[k + 1], b.cx, b.cy, b.ux, b.uy, b.hx, b.hy)) ++hits;
        }
      }
    }
  }
  std::printf("  %d routes (%d on the streets), %d pass through a house; walked %.0f m vs %.0f m straight\n", routes, onStreets, hits,
              walked, straight);
  CHECK(routes > 200 && onStreets * 10 > routes * 9);
  CHECK(hits * 100 < routes); // well under one in a hundred (corners of houses that stand right at a junction)
}

static void testFormation() {
  std::printf("formations\n");
  const Tuning tu = Tuning::defaults();
  for (int n = 2; n <= 12; ++n) {
    for (int i = 0; i < n; ++i) {
      Slot a = formationSlot(tu, n, i);
      double r2 = a.x * a.x + a.y * a.y;
      CHECK(r2 > 0.2);
      CHECK(a.faceX * a.x + a.faceY * a.y < 0.0); // faces the centre
      for (int j = 0; j < i; ++j) {
        Slot b = formationSlot(tu, n, j);
        double dx = a.x - b.x, dy = a.y - b.y;
        CHECK_MSG(dx * dx + dy * dy > 0.15, std::to_string(n) + ":" + std::to_string(i) + "," + std::to_string(j));
      }
    }
  }
  Slot none = formationSlot(tu, 1, 0);
  CHECK(none.x == 0.0 && none.y == 0.0);
}

static void testWalks() {
  std::printf("walk styles\n");
  const Tuning tu = Tuning::defaults();
  CHECK(walkStyle(tu, Stage::Adult, Mood::Grieving, 40, 0.2)->anim == "loco_walk_sad");
  CHECK(walkStyle(tu, Stage::Elder, Mood::Neutral, 82, 0.8)->anim == "loco_elder_shuffle_cane");
  CHECK(walkStyle(tu, Stage::Elder, Mood::Neutral, 66, 0.8)->anim == "loco_elder_walk");
  CHECK(walkStyle(tu, Stage::Adult, Mood::Neutral, 30, 0.2)->anim == "loco_walk");
  CHECK(walkStyle(tu, Stage::Infant, Mood::Neutral, 0.5, 0.2)->anim == "loco_crawl");
}

static void testJson() {
  std::printf("json reader\n");
  JsonValue v;
  std::string err;
  CHECK(parseJson("{\"a\": [1, 2.5, -3e2], \"b\": {\"c\": \"x\\\"y\"}, \"d\": true, \"e\": null}", v, err));
  CHECK(v.get("a") && v.get("a")->array.size() == 3 && v.get("a")->array[2].number == -300.0);
  CHECK(v.get("b")->get("c")->string == "x\"y");
  CHECK(!parseJson("{\"a\": }", v, err) && err.find("line 1") != std::string::npos);
  CHECK(!parseJson("[1, 2", v, err));
  CHECK(!parseJson("[1.2.3]", v, err));
  CHECK(!parseJson("[-]", v, err));
  CHECK(!parseJson("[1e]", v, err));
  CHECK(!parseJson("[\"\\uZZZZ\"]", v, err));
  CHECK(!parseJson("[\"a\nb\"]", v, err));
  CHECK(parseJson("[\"\\u00e9\"]", v, err) && v.array[0].string == "\xc3\xa9");
  CHECK(formatNumber(0.1234567890123) == "0.1234567890123");
  CHECK(formatNumber(0.1) == "0.1" && formatNumber(5) == "5" && formatNumber(-2.25) == "-2.25");
}

static void testTownLayout() {
  std::printf("town layout from Data/Town\n");
  std::string lots, plan, levels, err;
  const std::string dir = std::string(IHNPC_DATA_DIR) + "/Town/";
  CHECK(readFile(dir + "lots.json", lots) && readFile(dir + "town_plan.json", plan) && readFile(dir + "levels.json", levels));
  const Tuning tu = Tuning::defaults();
  TownLayout layout;
  CHECK_MSG(loadTownLayout(lots, plan, levels, tu, layout, err), err);
  // The sim's institutions and workplaces, by their sim names.
  for (const char* n : {"Diner", "Corner Store", "Clinic", "Lumber Mill", "Hollow Creek Farms", "Cemetery", "Town Hall", "Schoolhouse"})
    CHECK_MSG(layout.byName.count(n) == 1, n);
  CHECK(layout.byName.size() > 100); // houses by address
  // Church, bar and the Falls as landmarks with roles.
  std::set<Role> roles;
  for (const Place& p : layout.landmarks) { roles.insert(p.role); CHECK(p.id >= kLandmarkIdBase); }
  CHECK(roles.count(Role::Church) && roles.count(Role::Bar) && roles.count(Role::Park));
  // Real distances make the farm a long walk and the diner a short one.
  Town t;
  Place home; home.id = 0; home.name = "2 Church Lane"; t.places.push_back(home);
  Place farm; farm.id = 1; farm.name = "Hollow Creek Farms"; t.places.push_back(farm);
  Place diner; diner.id = 2; diner.name = "Diner"; t.places.push_back(diner);
  CHECK(applyLayout(t.places, layout) == 3);
  CHECK(travelMinutes(t, tu, 0, 1, Stage::Adult) > travelMinutes(t, tu, 0, 2, Stage::Adult));
  CHECK(!loadTownLayout("{", plan, levels, tu, layout, err) && err.find("lots.json") != std::string::npos);
}

// Distance from (x, y) to a route, and how far along it the nearest point is.
static double routeDist(const std::vector<Pt>& r, double x, double y, double* along = nullptr) {
  double best = 1e300, run = 0, at = 0;
  for (size_t k = 0; k + 1 < r.size(); ++k) {
    const double vx = r[k + 1].x - r[k].x, vy = r[k + 1].y - r[k].y;
    const double l2 = vx * vx + vy * vy, l = std::sqrt(l2);
    double u = l2 > 0 ? ((x - r[k].x) * vx + (y - r[k].y) * vy) / l2 : 0.0;
    u = u < 0 ? 0 : u > 1 ? 1 : u;
    const double dx = x - (r[k].x + vx * u), dy = y - (r[k].y + vy * u);
    const double d = std::sqrt(dx * dx + dy * dy);
    if (d < best) { best = d; at = run + l * u; }
    run += l;
  }
  if (r.size() == 1) best = std::sqrt((x - r[0].x) * (x - r[0].x) + (y - r[0].y) * (y - r[0].y));
  if (along) *along = at;
  return best;
}

// The route the director walks for a journey (RouteProvider: exactly its ends).
static std::vector<Pt> walkerRoute(const TownDay& d, const Town& t, const StreetGraph& g, const Tuning& tu, const Journey& j,
                                   bool alight = false) {
  Pt a, b;
  if (!walkerEnds(d, t, g, tu, j, a, b, alight)) return {};
  std::vector<Pt> r = walkRoute(g, tu, a, b);
  r.front() = a;
  if (r.size() < 2) r.push_back(b); else r.back() = b;
  return r;
}

// Checks every walker of a day against its journey and route; returns how many were seen.
static int checkWalkers(const TownDay& d, const Town& t, const StreetGraph& g, const Tuning& tu, int& onRoad, int& journeysSeen) {
  const std::vector<Journey> js = journeys(d, t, tu);
  WalkerCache cache;
  int seen = 0;
  onRoad = 0;
  std::set<size_t> used;
  std::map<size_t, double> lastAlong; // journey walk (2 x journey + getting out) -> last arc length
  for (int m = 0; m < kMinutesPerDay; m += 3) {
    const std::vector<Walker> ws = walkersAt(d, t, g, tu, js, m, &cache);
    int expect = 0;
    for (const Journey& j : js) expect += !inCar(j, m) && m >= j.departMinute && m < j.arriveMinute ? 1 : 0;
    CHECK_MSG(int(ws.size()) == expect, "every walker, cyclist and driver walking to the car out now, nobody else");
    for (size_t k = 0; k < ws.size(); ++k) {
      const Walker& w = ws[k];
      if (k) CHECK(ws[k - 1].person < w.person);
      CHECK(w.journey < js.size());
      const Journey& j = js[w.journey];
      CHECK(j.person == w.person && w.mode != TravelMode::Drive && !inCar(j, m));
      CHECK(w.mode == (j.mode == TravelMode::Drive ? TravelMode::Walk : j.mode)); // walking to the car
      CHECK(m >= j.departMinute && m < j.arriveMinute);
      const Person& p = t.people[size_t(w.person)];
      CHECK(!p.player && p.stage != Stage::Infant);
      const Whereabouts wh = whereabouts(d, t, tu, w.person, m);
      // Walking back to the car runs from setting off to boarding, getting out from alighting to
      // arriving; any other walk is the planned one.
      const bool out = alighting(j, m);
      const double wantAlpha = boarding(j, m) ? double(m - j.departMinute) / double(j.boardMinute - j.departMinute)
                               : out      ? double(m - j.alightMinute) / double(j.arriveMinute - j.alightMinute)
                                          : wh.travelAlpha;
      CHECK(wh.act == Activity::Travel && wh.outdoors && std::fabs(wantAlpha - w.alpha) < 1e-12);
      CHECK(std::fabs(w.headingX * w.headingX + w.headingY * w.headingY - 1.0) < 1e-9);
      const std::vector<Pt> r = walkerRoute(d, t, g, tu, j, out);
      double along = 0;
      CHECK_MSG(!r.empty() && routeDist(r, w.x, w.y, &along) < 1e-6, "on the walk's route");
      const Pt exact = pointAlong(r, w.alpha);
      CHECK(exact.x == w.x && exact.y == w.y);
      const size_t walkKey = 2 * w.journey + (out ? 1 : 0);
      auto it = lastAlong.find(walkKey);
      if (it != lastAlong.end()) CHECK_MSG(along >= it->second - 1e-6, "moves from start to end");
      lastAlong[walkKey] = along;
      if (w.onRoad) {
        ++onRoad;
        bool inside = false;
        for (const StreetGraph::Edge& e : g.edges) {
          if (e.pedestrianOnly) continue;
          std::vector<Pt> c = e.shape;
          inside = inside || routeDist(c, w.x, w.y) < e.halfWidth;
        }
        CHECK(inside);
      }
      used.insert(w.journey);
      ++seen;
    }
  }
  journeysSeen = int(used.size());
  return seen;
}

static void testYearDay() {
  std::printf("year-long played day (GPL-14): seasons pass inside the day\n");
  Calendar c;
  c.season = Season::Autumn;
  CHECK(seasonAt(c, 0) == Season::Autumn && seasonAt(c, 1439) == Season::Autumn); // 0 = one season all day
  c.simDaysPerDay = 364;
  c.firstYearDay = 0;
  CHECK(seasonAt(c, 0) == Season::Spring && seasonAt(c, 359) == Season::Spring);
  CHECK(seasonAt(c, 360) == Season::Summer && seasonAt(c, 720) == Season::Autumn);
  CHECK(seasonAt(c, 1080) == Season::Winter && seasonAt(c, 1439) == Season::Winter);
  CHECK(seasonAt(c, -5) == Season::Spring && seasonAt(c, 99999) == Season::Winter); // clamped to the day
  c.simDaysPerDay = 91; // the old played day: one season, whichever the day starts in
  c.firstYearDay = 182;
  CHECK(seasonAt(c, 0) == Season::Autumn && seasonAt(c, 1439) == Season::Autumn);
  c.firstYearDay = 273;
  CHECK(seasonAt(c, 1439) == Season::Winter);
  // Evenings are autumn (dark from 18:00), not spring (19:30): fewer strolls and games
  // start between the two than on a day that's spring throughout.
  const Tuning tu = Tuning::defaults();
  const int from = tu.planMinute(18.0), to = tu.planMinute(19.5);
  int spring = 0, year = 0;
  for (int seed = 0; seed < 6; ++seed) {
    Town a = town(40, 300 + seed, 3, Season::Spring, 0.0, 0.0);
    Town b = a;
    b.cal.simDaysPerDay = 364;
    b.cal.firstYearDay = 0;
    CHECK(seasonAt(b.cal, 0) == Season::Spring);
    auto count = [&](const Town& t) {
      int n = 0;
      for (const DayPlan& p : planDay(t, tu).plans)
        for (const Block& bl : p.blocks)
          if ((bl.act == Activity::Stroll || bl.act == Activity::Play || bl.act == Activity::Yard) && bl.start >= from && bl.start < to) ++n;
      return n;
    };
    spring += count(a);
    year += count(b);
    CHECK(planDay(b, tu).plans.size() == planDay(a, tu).plans.size());
  }
  std::printf("  outdoor free time starting 18:00-19:30: %d on a spring day, %d with autumn evenings\n", spring, year);
  CHECK(year < spring);
  // Seasonal school breaks go by the season when school opens (spring at 08:00).
  Tuning off = tu;
  off.schoolSeasons = "0111";
  Town y = town(40, 310, 3, Season::Spring, 0.0, 0.0);
  y.cal.simDaysPerDay = 364;
  int atSchool = 0;
  for (const DayPlan& p : planDay(y, off).plans)
    for (const Block& bl : p.blocks) atSchool += bl.act == Activity::School ? 1 : 0;
  CHECK(atSchool == 0);
  y.cal.firstYearDay = 91 * 2 + 10; // a played day from mid-autumn: still autumn at 08:00 (45 sim days on), so school's in
  CHECK(seasonAt(y.cal, tu.planMinute(8.0)) == Season::Autumn);
  atSchool = 0;
  for (const DayPlan& p : planDay(y, off).plans)
    for (const Block& bl : p.blocks) atSchool += bl.act == Activity::School ? 1 : 0;
  CHECK(atSchool > 0);
}

static void testWeatherNight() {
  std::printf("weather and night: fewer out after dark, umbrellas and hurrying in rain, lit-window house states\n");
  const Tuning tu = Tuning::defaults();
  Tuning light = tu;
  for (FreeActivity& f : light.free) f.darkMul = 1.0;
  // Free time outdoors that starts after dark thins out.
  auto outdoorAfterDark = [](const TownDay& d, const Town& t, const Tuning& tt) {
    int n = 0;
    for (const DayPlan& p : d.plans)
      for (const Block& b : p.blocks) {
        const bool outside = b.act == Activity::Stroll || b.act == Activity::Play || b.act == Activity::Yard ||
                             (b.act == Activity::Socialise && b.place != kNone &&
                              whereabouts(d, t, tt, p.person, b.start).outdoors);
        double h = tt.dayStartHour + b.start / 60.0;
        if (h >= 24.0) h -= 24.0;
        if (outside && (h >= tt.darkHour.v[size_t(t.cal.season)] || h < tt.dayStartHour)) ++n;
      }
    return n;
  };
  int withDark = 0, without = 0;
  for (int seed = 0; seed < 6; ++seed)
    for (Season se : {Season::Summer, Season::Winter}) {
      Town t = town(40, 70 + seed, 2, se, 0.0, 0.0);
      withDark += outdoorAfterDark(planDay(t, tu), t, tu);
      without += outdoorAfterDark(planDay(t, light), t, light);
    }
  std::printf("  outdoor free time starting after dark: %d (was %d without the dark rule)\n", withDark, without);
  CHECK(without > 0 && withDark < without);
  // Umbrellas and hurrying.
  for (double rain : {0.0, 0.6, 1.0}) {
    Town t = town(40, 90, 2, Season::Autumn, rain, 0.0);
    const TownDay d = planDay(t, tu);
    int umbrellas = 0, teensUp = 0, hurried = 0;
    for (const Person& p : t.people) {
      const bool can = p.stage != Stage::Infant && p.stage != Stage::Child;
      const bool has = carriesUmbrella(t, tu, p);
      CHECK(!has || (can && rain >= tu.umbrellaRain));
      CHECK(has == carriesUmbrella(t, tu, p)); // same all day
      if (can) { ++teensUp; umbrellas += has; }
      for (int m = 0; m < kMinutesPerDay; m += 5) {
        const Whereabouts w = whereabouts(d, t, tu, p.id, m);
        if (!w.planned) continue;
        const bool shown = std::string(w.prop) == "umbrella";
        CHECK(shown == (has && w.outdoors && w.act != Activity::Carried));
        const bool hurry = w.act == Activity::Travel && std::string(w.anim) == tu.hurryAnim;
        if (hurry) {
          ++hurried;
          CHECK(rain >= tu.hurryRain && !has && p.stage != Stage::Elder && p.stage != Stage::Infant);
          CHECK(w.walkSpeedMul == tu.hurrySpeedMul);
        }
      }
    }
    std::printf("  rain %.1f: %d of %d teens and up carry umbrellas, %d hurried walk-minutes\n", rain, umbrellas, teensUp, hurried);
    if (rain >= tu.umbrellaRain) CHECK(umbrellas > teensUp / 2 && umbrellas < teensUp);
    else CHECK(umbrellas == 0);
    if (rain >= tu.hurryRain) CHECK(hurried > 0);
    else CHECK(hurried == 0);
  }
  // House states agree with peopleAt; night homes are asleep, midday ones emptier.
  Town t = town(40, 95, 2, Season::Winter, 0.0, 0.0);
  t.people[4].player = true;
  const TownDay d = planDay(t, tu);
  int homes = 0;
  for (const Place& pl : t.places) homes += pl.role == Role::Home;
  int occNight = 0, asleepNight = 0, occNoon = 0;
  for (int minute : {tu.planMinute(3.0), tu.planMinute(12.0), tu.planMinute(19.0)}) {
    const std::vector<HouseState> hs = houseStates(d, t, tu, minute);
    CHECK(int(hs.size()) == homes);
    for (size_t k = 0; k < hs.size(); ++k) {
      const HouseState& h = hs[k];
      if (k) CHECK(hs[k - 1].house < h.house);
      CHECK(h.occupants == int(peopleAt(d, t, tu, h.house, minute).size()));
      CHECK(h.asleep >= 0 && h.asleep <= h.occupants);
      CHECK(h.allAsleep() == (h.occupants > 0 && h.asleep == h.occupants));
      if (minute == tu.planMinute(3.0)) { occNight += h.occupied(); asleepNight += h.allAsleep(); }
      if (minute == tu.planMinute(12.0)) occNoon += h.occupied();
    }
  }
  std::printf("  homes %d: at 03:00 %d occupied (%d all asleep), at noon %d occupied\n", homes, occNight, asleepNight, occNoon);
  CHECK(occNight > 0 && asleepNight * 10 >= occNight * 9); // nearly every home is asleep at 3 AM
  CHECK(occNoon < occNight);
}

static void testPeopleAt() {
  std::printf("peopleAt: who is in a building right now, indoors or not\n");
  const Tuning tu = Tuning::defaults();
  Town t = town(30, 23, 2, Season::Winter, 0.0, 0.0);
  t.people[2].player = true;
  const TownDay d = planDay(t, tu);
  // A baby is never placed while the one carrying them is still on the way.
  int carriedOnTheWay = 0;
  for (int minute = 0; minute < 1440; minute += 7) {
    for (const Person& p : t.people) {
      if (p.stage != Stage::Infant) continue;
      const Whereabouts w = whereabouts(d, t, tu, p.id, minute);
      if (w.act != Activity::Carried || w.with == kNone) continue;
      if (whereabouts(d, t, tu, w.with, minute).act != Activity::Travel) continue;
      ++carriedOnTheWay;
      CHECK_MSG(placeOf(d, t, tu, p.id, minute) == kNone, "carried baby is on the way, not there yet");
      const std::vector<Id> there = peopleAt(d, t, tu, w.place, minute);
      CHECK(std::find(there.begin(), there.end(), p.id) == there.end());
    }
  }
  CHECK(carriedOnTheWay > 0); // the case is exercised
  for (int minute : {0, 120, 300, 480, 720, 1000, 1300}) {
    std::map<Id, std::vector<Id>> byPlace;
    size_t placed = 0;
    for (const Person& p : t.people) {
      const Id at = placeOf(d, t, tu, p.id, minute);
      if (p.player) { CHECK(at == kNone); continue; }
      const Whereabouts w = whereabouts(d, t, tu, p.id, minute);
      const bool carriedAlong = w.act == Activity::Carried && w.with != kNone &&
                                whereabouts(d, t, tu, w.with, minute).act == Activity::Travel;
      CHECK(at == (!w.planned || w.act == Activity::Travel || carriedAlong ? kNone : w.place));
      if (at != kNone) { byPlace[at].push_back(p.id); ++placed; }
    }
    size_t listed = 0;
    for (const Place& pl : t.places) {
      const std::vector<Id> here = peopleAt(d, t, tu, pl.id, minute);
      CHECK(std::is_sorted(here.begin(), here.end()));
      std::vector<Id> want = byPlace[pl.id];
      std::sort(want.begin(), want.end());
      CHECK(here == want);
      listed += here.size();
    }
    CHECK(listed == placed); // every placed person is somewhere listed
  }
  // In the small hours (03:00) households are home, infants with them.
  int infantsHome = 0;
  for (const Person& p : t.people) {
    if (p.player || p.home == kNone) continue;
    const std::vector<Id> home = peopleAt(d, t, tu, p.home, tu.planMinute(3.0));
    const bool there = std::find(home.begin(), home.end(), p.id) != home.end();
    CHECK_MSG(there, "asleep at home at 03:00");
    if (p.stage == Stage::Infant && there) ++infantsHome;
  }
  CHECK(peopleAt(d, t, tu, kNone, 600).empty());
  std::printf("  infants home at night: %d\n", infantsHome);
}

static void testWalkers() {
  std::printf("walkers: who is out walking or cycling, and where\n");
  Tuning tu = Tuning::defaults();
  tu.journeys.bikeShare = 1.0; // some cyclists to see
  Town t = town(40, 30, 2, Season::Summer, 0.0, 0.0);
  t.people[3].player = true;
  // Streets through the synthetic town: three east-west, three north-south.
  StreetGraph g;
  std::string err;
  CHECK(loadStreets("{\"nodes\":[{\"id\":0,\"location\":[-5000,-10000,0]},{\"id\":1,\"location\":[40000,-10000,0]},{\"id\":2,\"location\":[80000,-10000,0]},"
                    "{\"id\":3,\"location\":[-5000,0,0]},{\"id\":4,\"location\":[40000,0,0]},{\"id\":5,\"location\":[80000,0,0]},"
                    "{\"id\":6,\"location\":[-5000,10000,0]},{\"id\":7,\"location\":[40000,10000,0]},{\"id\":8,\"location\":[80000,10000,0]}],"
                    "\"edges\":[{\"from\":0,\"to\":1},{\"from\":1,\"to\":2},{\"from\":3,\"to\":4},{\"from\":4,\"to\":5},{\"from\":6,\"to\":7},{\"from\":7,\"to\":8},"
                    "{\"from\":0,\"to\":3},{\"from\":3,\"to\":6},{\"from\":1,\"to\":4},{\"from\":4,\"to\":7},{\"from\":2,\"to\":5},{\"from\":5,\"to\":8}]}",
                    g, err));
  const TownDay d = planDay(t, tu);
  const std::vector<Journey> js = journeys(d, t, tu);
  int onRoad = 0, used = 0;
  const int seen = checkWalkers(d, t, g, tu, onRoad, used);
  int bikes = 0, walks = 0;
  for (const Journey& j : js) { bikes += j.mode == TravelMode::Bike; walks += j.mode == TravelMode::Walk; }
  std::printf("  synthetic town: %d walker sightings over %d journeys (%d walk, %d bike), %d crossing a road\n", seen, used, walks, bikes, onRoad);
  CHECK(seen > 100 && onRoad > 0 && onRoad < seen);
  // Cyclists show up, drivers never do.
  bool sawBike = false;
  for (int m = 0; m < kMinutesPerDay && !sawBike; m += 3)
    for (const Walker& w : walkersAt(d, t, g, tu, js, m)) sawBike = sawBike || w.mode == TravelMode::Bike;
  CHECK(bikes > 0 && sawBike);
  Tuning eager = tu;
  eager.journeys.driveOverMetres = 0.0;
  const std::vector<Journey> ejs = journeys(d, t, eager);
  int drivers = 0;
  for (const Journey& j : ejs) drivers += j.mode == TravelMode::Drive;
  CHECK(drivers > 0);
  int eagerSeen = 0, gotOut = 0;
  for (int m = 0; m < kMinutesPerDay; m += 3)
    for (const Walker& w : walkersAt(d, t, g, eager, ejs, m)) {
      ++eagerSeen;
      const Journey& j = ejs[w.journey];
      CHECK(!inCar(j, m)); // a driver only shows while walking to or from the car
      CHECK(w.mode != TravelMode::Drive);
      if (alighting(j, m)) {
        ++gotOut;
        CHECK(std::fabs(w.alpha - double(m - j.alightMinute) / double(j.arriveMinute - j.alightMinute)) < 1e-12);
      }
    }
  std::printf("  eager drivers: %d walker sightings, %d getting out of the car\n", eagerSeen, gotOut);
  CHECK(eagerSeen < seen && gotOut > 0);
  // Start at the walk's start, end near its end.
  for (size_t k = 0; k < js.size(); ++k) {
    const Journey& j = js[k];
    if (j.mode == TravelMode::Drive || j.metres < 50.0) continue;
    const std::vector<Pt> r = walkerRoute(d, t, g, tu, j);
    const std::vector<Walker> first = walkersAt(d, t, g, tu, js, j.departMinute);
    const std::vector<Walker> last = walkersAt(d, t, g, tu, js, j.arriveMinute - 1);
    for (const Walker& w : first) if (w.journey == k) CHECK(w.x == r.front().x && w.y == r.front().y && w.alpha == 0.0);
    for (const Walker& w : last)
      if (w.journey == k) {
        const double step = routeLength(r) / double(j.arriveMinute - j.departMinute);
        const double dx = w.x - r.back().x, dy = w.y - r.back().y;
        CHECK(std::sqrt(dx * dx + dy * dy) <= step + 1e-6);
      }
  }
  // Deterministic: with or without a cache, again and again.
  WalkerCache c1, c2;
  for (int m = 0; m < kMinutesPerDay; m += 37) {
    const std::vector<Walker> a = walkersAt(d, t, g, tu, js, m, &c1);
    const std::vector<Walker> b = walkersAt(d, t, g, tu, js, m);
    const std::vector<Walker> b2 = walkersAt(d, t, g, tu, js, m, &c2);
    CHECK(a.size() == b.size() && a.size() == b2.size());
    for (size_t k = 0; k < a.size() && k < b.size() && k < b2.size(); ++k) {
      CHECK(a[k].person == b[k].person && a[k].x == b[k].x && a[k].y == b[k].y && a[k].z == b[k].z && a[k].onRoad == b[k].onRoad);
      CHECK(a[k].headingX == b2[k].headingX && a[k].headingY == b2[k].headingY && a[k].journey == b2[k].journey);
    }
  }
  // A new day's journeys rebuild the cache by themselves.
  Town t2 = town(40, 30, 3, Season::Summer, 0.0, 0.0);
  const TownDay d2 = planDay(t2, tu);
  const std::vector<Journey> js2 = journeys(d2, t2, tu);
  for (int m = 0; m < kMinutesPerDay; m += 41) {
    const std::vector<Walker> a = walkersAt(d2, t2, g, tu, js2, m, &c1);
    const std::vector<Walker> b = walkersAt(d2, t2, g, tu, js2, m);
    CHECK(a.size() == b.size());
    for (size_t k = 0; k < a.size() && k < b.size(); ++k) CHECK(a[k].x == b[k].x && a[k].y == b[k].y);
  }
  // Nobody out in the small hours.
  CHECK(walkersAt(d, t, g, tu, js, tu.planMinute(2.0)).empty());
  CHECK(walkersAt(d, t, g, tu, js, tu.planMinute(3.5)).empty());
  // No street graph: the straight line, never on a road.
  const StreetGraph none;
  for (const Walker& w : walkersAt(d, t, none, tu, js, tu.planMinute(8.0))) CHECK(!w.onRoad);

  // Across the street: off the road at the ends, on it half way.
  {
    StreetGraph s;
    CHECK(loadStreets("{\"nodes\":[{\"id\":0,\"location\":[-20000,0,0]},{\"id\":1,\"location\":[20000,0,0]}],"
                      "\"edges\":[{\"from\":0,\"to\":1,\"width\":800,\"sidewalk\":200}]}", s, err));
    Town x;
    x.cal.dayIndex = 5;
    Place a, b;
    a.id = 0; a.name = "A"; a.x = -60; a.y = 12;
    b.id = 1; b.name = "B"; b.x = 60; b.y = -12; b.role = Role::Store;
    x.places = {a, b};
    Person p;
    p.id = 0; p.home = 0; p.age = 40; p.seed = 9;
    x.people = {p};
    TownDay xd;
    xd.dayIndex = 5;
    DayPlan pl;
    pl.person = 0;
    Block home, walk, shop;
    home.start = 0; home.end = 300; home.act = Activity::AtHome; home.place = 0;
    walk.start = 300; walk.end = 340; walk.act = Activity::Travel; walk.from = 0; walk.place = 1;
    shop.start = 340; shop.end = kMinutesPerDay; shop.act = Activity::Errand; shop.place = 1;
    pl.blocks = {home, walk, shop};
    xd.plans = {pl};
    Tuning walkOnly = tu;
    walkOnly.journeys.driveOverMetres = 1e9;
    const std::vector<Journey> xj = journeys(xd, x, walkOnly);
    CHECK(xj.size() == 1);
    bool sawRoad = false, sawPavement = false;
    for (int m = 300; m < 340; ++m) {
      const std::vector<Walker> w = walkersAt(xd, x, s, walkOnly, xj, m);
      CHECK(w.size() == 1);
      if (w.empty()) continue;
      CHECK(w[0].onRoad == (std::fabs(w[0].y) < 4.0));
      sawRoad = sawRoad || w[0].onRoad;
      sawPavement = sawPavement || (!w[0].onRoad && std::fabs(w[0].y) < 6.5);
      CHECK(w[0].headingX > 0.0 || w[0].headingY < 0.0); // eastward, then across to the south side
    }
    CHECK(sawRoad && sawPavement);
    CHECK(walkersAt(xd, x, s, walkOnly, xj, 299).empty() && walkersAt(xd, x, s, walkOnly, xj, 340).empty());
    // The walk ends at the shop's door (they go in), and starts on the pavement near home.
    Pt from, to;
    CHECK(walkerEnds(xd, x, s, walkOnly, xj[0], from, to));
    CHECK(to.x == 60 && to.y == -12);
    CHECK(from.y > 4.0 && from.y < 6.0 && std::fabs(from.x + 60.0) <= 3.5 + 1e-9);
  }

  // The real town's streets, people at real lots.
  std::string roads, lots;
  CHECK(readFile(std::string(IHNPC_DATA_DIR) + "/Town/roads.json", roads));
  CHECK(readFile(std::string(IHNPC_DATA_DIR) + "/Town/lots.json", lots));
  StreetGraph rg;
  CHECK_MSG(loadStreets(roads, rg, err), err);
  JsonValue root;
  CHECK(parseJson(lots, root, err));
  std::vector<Pt> spots;
  if (const JsonValue* ls = root.get("lots"))
    for (const JsonValue& l : ls->array) {
      const JsonValue* tr = l.get("transform");
      const JsonValue* loc = tr ? tr->get("location") : nullptr;
      if (loc && loc->type == JsonValue::Type::Array && loc->array.size() >= 2)
        spots.push_back(Pt{loc->array[0].number / 100.0, loc->array[1].number / 100.0, 0});
    }
  CHECK(spots.size() > 100);
  Town rt = town(40, 33, 2, Season::Autumn, 0.0, 0.0);
  for (size_t k = 0; k < rt.places.size() && !spots.empty(); ++k) {
    const Pt& s = spots[(k * 7) % spots.size()];
    rt.places[k].x = s.x;
    rt.places[k].y = s.y;
  }
  const TownDay rd = planDay(rt, tu);
  const int rseen = checkWalkers(rd, rt, rg, tu, onRoad, used);
  std::printf("  real streets: %d walker sightings over %d journeys, %d crossing a road\n", rseen, used, onRoad);
  CHECK(rseen > 100 && onRoad > 0 && onRoad * 4 < rseen);
  CHECK(walkersAt(rd, rt, rg, tu, journeys(rd, rt, tu), tu.planMinute(2.5)).empty());
}

int main() {
  testJson();
  testTuningFile();
  testAnimIdsExist();
  testPlansTileTheDay();
  testDeterminism();
  testRoutines();
  testGatheringsAgree();
  testInfantsAreCarried();
  testFuneral();
  testWeather();
  testReactions();
  testChatter();
  testJourneys();
  testBadInput();
  testSpeech();
  testStreets();
  testWalkers();
  testPeopleAt();
  testWeatherNight();
  testYearDay();
  testStreetWalkTimes();
  testStreetWalkCache();
  testStreetWalkHash();
  testFormation();
  testWalks();
  testTownLayout();
  std::printf("\n%d checks, %d failed\n", g_checks, g_failed);
  return g_failed == 0 ? 0 : 1;
}
