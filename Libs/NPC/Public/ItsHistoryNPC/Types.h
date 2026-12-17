// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
// Plain data the day planner reads and writes. Engine-independent C++17:
// no engine headers, no exceptions, no RTTI, deterministic on every compiler.
//
// Ids are the sim's ids (person and building indices). The library never
// invents who someone is; it only decides where they are and what they do
// on screen, from the sim's facts.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ihnpc {

using Id = int32_t;
constexpr Id kNone = -1;

// A plan day runs from Tuning::dayStartMin (5 AM by default, matching the
// slice's visual day) for 24 hours. Minutes in a plan are counted from there.
constexpr int kMinutesPerDay = 1440;

// What a place is for. Workplaces from the sim map to a role by name
// (Tuning::placeNames); landmarks the level adds (church, park, bar) carry
// their role directly.
enum class Role : uint8_t {
  Home,
  School,
  Work,     // any workplace without a public face (farm, mill, newspaper, garage)
  Diner,
  Store,
  Church,
  Cemetery,
  TownHall,
  Clinic,
  Park,
  Bar,
  Street,   // out and about with no building: kNone place, near home
  Count
};

enum class Stage : uint8_t { Infant, Child, Teen, Adult, Elder, Count };

enum class Season : uint8_t { Spring, Summer, Autumn, Winter, Count };

enum class Activity : uint8_t {
  Sleep,
  AtHome,
  Travel,
  Work,
  School,
  Meal,      // eating out
  Errand,    // shopping
  Socialise, // meeting someone at a public place
  Visit,     // calling on someone at their home
  Stroll,
  Play,      // children outdoors
  Porch,     // sitting out front of home
  Yard,      // yard work, gardening, shovelling
  Worship,
  Funeral,
  Mourn,     // visiting a grave
  Wedding,
  Clinic,
  Carried,   // infants travel with a carer
  Count
};

enum class Mood : uint8_t { Neutral, Happy, Sad, Angry, Tired, Grieving, Elated, Count };

// What someone is saying. The game picks the words from Narrative's banks
// (interactions.json talk lines by Band, gossip.json through the sim).
enum class Talk : uint8_t { None, SmallTalk, Gossip, Remember, Greet, Condole, Congratulate, Farewell, Count };

// How two people stand, as Data/Narrative/interactions.json "bands" (first match wins).
enum class Band : uint8_t { Partner, Family, Enemy, Close, Friend, Acquaintance, Stranger, Count };

const char* toString(Talk t);
const char* toString(Band b);
bool parseTalk(const std::string& s, Talk& out);
const char* toString(Role r);
const char* toString(Stage s);
const char* toString(Season s);
const char* toString(Activity a);
const char* toString(Mood m);
bool parseRole(const std::string& s, Role& out);
bool parseStage(const std::string& s, Stage& out);
bool parseActivity(const std::string& s, Activity& out);
bool parseMood(const std::string& s, Mood& out);

// Bit set of stages, e.g. stageBit(Stage::Child) | stageBit(Stage::Teen).
using StageMask = uint8_t;
constexpr StageMask stageBit(Stage s) { return StageMask(1u << unsigned(s)); }
constexpr StageMask kAllStages = 0x1F;
std::string stageMaskToString(StageMask m); // "child|teen", "all"
bool parseStageMask(const std::string& s, StageMask& out);

struct Place {
  Id id = kNone;        // sim building id, or a landmark id the game assigns
  Role role = Role::Home;
  std::string name;
  double x = 0.0, y = 0.0; // metres, for walking times (game fills from the level)
  double z = 0.0;          // metres (landmark spots: the game stands people there)
  bool open = true;        // the sim's Building::open (closed shops have no staff)
  bool standing = true;    // false for ruins and empty lots: nobody goes there
};

// One person this one knows. Sorted by `other` (deterministic).
struct Tie {
  Id other = kNone;
  double affinity = 0.0;    // -1..1, from the sim's Opinion
  double familiarity = 0.0; // 0..1
  bool kin = false;         // close kin (parent, child, sibling, grandparent)
  bool feud = false;        // sworn enemies
};

struct Person {
  Id id = kNone;
  Stage stage = Stage::Adult;
  double age = 30.0;
  uint64_t seed = 0;     // the sim's stable per-person seed
  Id home = kNone;       // building id
  Id work = kNone;       // building id (the school for pupils)
  Id partner = kNone;
  bool pregnant = false;
  bool player = false;   // the player's own character: planned, never driven
  // Traits from the sim (0..1).
  double sociability = 0.5;
  double kindness = 0.5;
  double conscientiousness = 0.5;
  double frailty = 0.5;
  // Grief, 0 none .. 1 raw. The game fills it from the sim's memories of the dead.
  double grief = 0.0;
  Id grievingFor = kNone; // whose grave they visit
  std::vector<Tie> ties;  // sorted by `other`
};

enum class EventKind : uint8_t { Funeral, Wedding, Birth, Festival, Count };
const char* toString(EventKind k);

// Something the whole town might turn out for today.
struct TownEvent {
  EventKind kind = EventKind::Funeral;
  Id place = kNone;          // cemetery, church, the family home...
  int startMin = 0;          // plan minutes
  int durationMin = 60;
  Id subject = kNone;        // the dead, the newborn
  std::vector<Id> principals; // the couple; the bereaved family; the parents
  double significance = 0.5; // 0..1, from the sim's fact
};

// A real slot within today's plan (bad data: no length, outside the day, or
// running past midnight is ignored everywhere).
inline bool eventInDay(const TownEvent& e) {
  return e.durationMin > 0 && e.startMin >= 0 && e.startMin < kMinutesPerDay && e.durationMin <= kMinutesPerDay - e.startMin;
}

struct Weather {
  double rain = 0.0;  // 0..1
  double snow = 0.0;  // 0..1
};

struct Calendar {
  int dayIndex = 0;   // the visual day (FIHDate::DayIndex)
  int weekday = 0;    // 0..6; Tuning::restWeekday is the day off
  uint64_t townSeed = 0; // the sim world's seed: different towns, different talk
  Season season = Season::Spring; // the season at dawn; the whole day unless simDaysPerDay is set
  // Seasons that pass inside the day (GPL-14: a played day is a sim year, spring
  // at dawn, winter late at night): plan minute m stands for sim day
  // firstYearDay + m * simDaysPerDay / kMinutesPerDay of the 364-day year, and
  // its season is that day's quarter (91 days each). 0 = cal.season all day.
  int simDaysPerDay = 0;
  int firstYearDay = 0; // 0..363: the year day at dawn (plan minute 0)
  Weather weather;
};

// The season at plan minute `minute` (see Calendar::simDaysPerDay).
Season seasonAt(const Calendar& cal, int minute);

// How far it really is to walk between two places, on the streets
// (fillWalkDistances in Streets.h). One entry per pair, either way round.
struct WalkDistance {
  Id a = kNone, b = kNone; // a < b
  double metres = 0.0;
};

// Everything the planner reads for one day.
struct Town {
  Calendar cal;
  std::vector<Place> places;   // any order; looked up by id
  std::vector<Person> people;  // any order; plans come back sorted by id
  std::vector<TownEvent> events;
  // Real walking distances, sorted by (a, b). Empty (no street graph): walks are
  // the straight line x Tuning::detour. Fill after places have their positions.
  std::vector<WalkDistance> walks;
};

// One stretch of someone's day. Blocks tile the whole plan day with no gaps.
struct Block {
  int start = 0, end = 0;   // plan minutes, [start, end)
  Activity act = Activity::AtHome;
  Id place = kNone;         // where (kNone = the street near home)
  Id from = kNone;          // Travel: where they set out from
  Id with = kNone;          // the companion they're with (first one)
  int32_t gathering = -1;   // index into TownDay::gatherings, or -1
};

struct DayPlan {
  Id person = kNone;
  Mood mood = Mood::Neutral;
  std::vector<Block> blocks;
};

// People doing the same thing at the same place together (a chat at the
// diner, a funeral, a class). The game clusters them with formationSlot().
// One turn of a group's conversation (Tuning::chats).
struct ChatTurn {
  Talk topic = Talk::None;  // None: nobody speaks this turn
  Id speaker = kNone, listener = kNone;
  int turn = -1;
  int start = 0, end = 0;   // plan minutes
  bool reply = false;       // answering the turn before: `listener` spoke it
  bool reacts = false;      // the listener laughs or gasps
};

struct Gathering {
  Activity act = Activity::Socialise;
  Id place = kNone;
  int start = 0, end = 0;
  std::vector<Id> members; // sorted
  std::vector<ChatTurn> chat; // its conversation, turn by turn (empty: none); not part of hashTownDay
};

struct TownDay {
  int dayIndex = 0;
  std::vector<DayPlan> plans;          // sorted by person id
  std::vector<Gathering> gatherings;
  const DayPlan* planOf(Id person) const; // nullptr if not planned
};

} // namespace ihnpc
