#pragma once
// The proof cases the dresser is judged by (a game by Apoth/TP). Owner: Interiors (INT).
// House A (INT-01), one house over three lives, so the three Wear looks also tell one story:
//   kept     - a young family; the player is their nine-year-old.
//   worn     - forty years on: the mother, widowed this spring, alone with her books.
//              The nine-year-old was one of the player's past lives (Echo).
//   derelict - years after her death: nobody lives here, the heirs took what they wanted.
// The other recipes (INT-04), filled the way Unreal fills a workplace (Interiors.md, "Workplaces"):
//   storefront kept     - the Corner Store, open; the grocer lives over the shop.
//   storefront worn     - the same recipe as the Newspaper office, open and tired; you once
//                         reported here (Echo).
//   storefront derelict - the same recipe as the Clinic, closed for years.
//   diner kept / worn   - the Diner open, then thirty years on with its owner grown old;
//                         you waited tables here once (Echo).
//   diner derelict      - the Diner closed for years: stools over, no coffee.
//   school kept         - the school full (you are one of its nine-year-olds); worn: fewer
//                         children, your initials in a desk lid (Echo); derelict: closed.
// More recipes (INT-09):
//   workshop kept       - the Lumber Mill, open: logs in, the saw running, sawdust round it.
//   workshop worn       - the same recipe as the Auto Shop, open and tired: oil on the floor, rags;
//                         you were a mechanic here once (Echo).
//   workshop derelict   - the Lumber Mill closed for years: the good timber taken, sawdust and leaves.
//   town_hall kept      - the clerks, the rates office and the mayor at work. The sim has no town hall
//                         staff yet (Interiors.md, "More recipes"): the proof fills them as Unreal will
//                         once it does. The registers are on the shelves.
//   town_hall worn      - fewer clerks, forty years of notices; your name is in a register (Echo).
//   town_hall derelict  - shut: dust on everything, notices on the floor, files spilled.
//   farmhouse kept      - Hollow Creek Farms in season: the hands at the long table, eggs, mud.
//   farmhouse worn      - the old manager and two hands; you worked the farm once (Echo).
//   farmhouse derelict  - the co-op gone: straw blown about, the feed sacks taken.
// Each case's file is <recipe>_<name>.json. House A's three come first and never change.
#include "ItsHistoryInteriors/Interiors.h"

#include <string>
#include <vector>

namespace ihi {
namespace proof {

struct Case {
  std::string name;
  House house;
};

// A workplace's staff (or a school's pupils), as Unreal fills them.
inline Occupant worker(int age, const std::string& job, double conscientiousness = 0.5, double intelligence = 0.5,
                       double sociability = 0.5) {
  Occupant o;
  o.age = age;
  o.job = job;
  o.conscientiousness = conscientiousness;
  o.intelligence = intelligence;
  o.sociability = sociability;
  return o;
}

inline House workplace(const std::string& recipe, const std::string& job, int64_t building, double wear) {
  House h;
  h.recipe = recipe;
  h.buildingId = building;
  h.wear = wear;
  h.extraTags = {"workplace"};
  if (!job.empty()) h.extraTags.push_back("job_" + job);
  return h;
}

inline std::vector<Case> cases() {
  std::vector<Case> out;
  const int64_t kBuilding = 12; // a House A lot on Wren Street (any id works; it seeds the clutter)
  {
    House h;
    h.buildingId = kBuilding;
    h.wear = 12;
    h.married = true;
    h.wealth = 150;
    Occupant mum;
    mum.age = 34;
    mum.job = "Diner";
    mum.intelligence = 0.72;
    mum.conscientiousness = 0.55;
    mum.romanticism = 0.6;
    Occupant dad;
    dad.age = 36;
    dad.job = "Lumber Mill";
    dad.conscientiousness = 0.45;
    dad.lifestyle = 0.45;
    Occupant you;
    you.age = 9;
    you.player = true;
    you.intelligence = 0.6;
    Occupant sister;
    sister.age = 1;
    h.occupants = {mum, dad, you, sister};
    h.records = {RecordIn{301, "Letter", false, true}};
    out.push_back(Case{"kept", h});
  }
  {
    House h;
    h.buildingId = kBuilding;
    h.wear = 46;
    h.wealth = 55;
    h.daysSinceDeath = 120;
    h.hadChildren = true;
    h.pastSelf = true;
    Occupant mum;
    mum.age = 74;
    mum.intelligence = 0.72;
    mum.conscientiousness = 0.5;
    mum.lifestyle = 0.5;
    mum.education = 0.4;
    h.occupants = {mum};
    h.records = {RecordIn{412, "Diary", false, true}, RecordIn{301, "Letter", false, true}};
    out.push_back(Case{"worn", h});
  }
  {
    House h;
    h.buildingId = kBuilding;
    h.wear = 71;
    h.wealth = 0;
    h.hadChildren = true;
    h.pastSelf = true;
    h.records = {RecordIn{412, "Diary", false, false}, RecordIn{518, "DeadLetter", false, false},
                 RecordIn{77, "Deed", false, false}};
    h.lastTags = tagsFor(out.back().house, Tuning{}); // she was the last to live here
    out.push_back(Case{"derelict", h});
  }
  // --- storefront (INT-04): one recipe, three workplaces ---
  {
    House h = workplace("storefront", "corner_store", 40, 10);
    h.occupants = {worker(52, "Corner Store", 0.72, 0.5, 0.6), worker(19, "Corner Store", 0.45, 0.55, 0.7)};
    h.records = {RecordIn{902, "Deed", false, false}};
    out.push_back(Case{"kept", h});
  }
  {
    House h = workplace("storefront", "newspaper", 41, 44);
    Occupant editor = worker(58, "Newspaper", 0.5, 0.8, 0.5);
    editor.ambition = 0.75;
    editor.education = 0.8;
    h.occupants = {editor, worker(31, "Newspaper", 0.4, 0.66, 0.7), worker(45, "Newspaper", 0.55, 0.6, 0.4)};
    h.pastSelf = true; // you were a reporter here, a life ago
    h.records = {RecordIn{911, "Newspaper", false, false}, RecordIn{912, "Newspaper", false, false}};
    out.push_back(Case{"worn", h});
  }
  {
    House open = workplace("storefront", "clinic", 42, 30);
    Occupant doctor = worker(48, "Clinic", 0.7, 0.8, 0.5);
    doctor.education = 0.9;
    open.occupants = {doctor, worker(36, "Clinic", 0.65, 0.6, 0.6)};
    House h = workplace("storefront", "clinic", 42, 72); // closed: nobody works here any more
    h.lastTags = tagsFor(open, Tuning{});
    out.push_back(Case{"derelict", h});
  }
  // --- diner ---
  {
    House h = workplace("diner", "diner", 50, 8);
    h.occupants = {worker(47, "Diner", 0.6, 0.5, 0.5), worker(22, "Diner", 0.5, 0.5, 0.8),
                   worker(34, "Diner", 0.55, 0.72, 0.6)};
    out.push_back(Case{"kept", h});
  }
  {
    House h = workplace("diner", "diner", 50, 38);
    h.occupants = {worker(70, "Diner", 0.5, 0.5, 0.6), worker(51, "Diner", 0.35, 0.5, 0.4)};
    h.pastSelf = true; // you waited tables here as a teenager, a life ago
    out.push_back(Case{"worn", h});
  }
  {
    House h = workplace("diner", "diner", 50, 68); // closed for years
    h.lastTags = tagsFor(out.back().house, Tuning{});
    h.pastSelf = true;
    out.push_back(Case{"derelict", h});
  }
  // --- school ---
  {
    House h = workplace("school", "", 60, 15);
    for (int age = 5; age <= 17; ++age) h.occupants.push_back(worker(age, "", 0.5, 0.45 + 0.02 * age));
    h.occupants[4].player = true; // you, nine
    out.push_back(Case{"kept", h});
  }
  {
    House h = workplace("school", "", 60, 48);
    for (int age = 6; age <= 15; age += 1) h.occupants.push_back(worker(age, "", 0.45, 0.5));
    h.pastSelf = true; // you went to school here
    out.push_back(Case{"worn", h});
  }
  {
    House h = workplace("school", "", 60, 76); // closed: too few children
    h.lastTags = tagsFor(out.back().house, Tuning{});
    h.pastSelf = true;
    out.push_back(Case{"derelict", h});
  }
  // --- workshop (INT-09): the Lumber Mill and the Auto Shop ---
  {
    House h = workplace("workshop", "lumber_mill", 80, 14);
    h.occupants = {worker(51, "Lumber Mill", 0.6, 0.5, 0.5), worker(28, "Lumber Mill", 0.45, 0.5, 0.7),
                   worker(36, "Lumber Mill", 0.5, 0.55, 0.4), worker(19, "Lumber Mill", 0.4, 0.5, 0.6)};
    out.push_back(Case{"kept", h});
  }
  {
    House h = workplace("workshop", "auto_shop", 81, 47);
    h.occupants = {worker(56, "Auto Shop", 0.35, 0.55, 0.5), worker(24, "Auto Shop", 0.4, 0.6, 0.7)};
    h.pastSelf = true; // you were a mechanic here, a life ago
    out.push_back(Case{"worn", h});
  }
  {
    House open = workplace("workshop", "lumber_mill", 80, 30);
    open.occupants = {worker(58, "Lumber Mill", 0.6, 0.5, 0.5), worker(33, "Lumber Mill", 0.5, 0.5, 0.5)};
    House h = workplace("workshop", "lumber_mill", 80, 73); // the mill shut years ago
    h.lastTags = tagsFor(open, Tuning{});
    out.push_back(Case{"derelict", h});
  }
  // --- town hall ---
  {
    House h = workplace("town_hall", "", 90, 10);
    Occupant mayor = worker(61, "Town Hall", 0.7, 0.7, 0.8);
    mayor.ambition = 0.8;
    mayor.education = 0.75;
    h.occupants = {mayor, worker(44, "Town Hall", 0.75, 0.6, 0.5), worker(29, "Town Hall", 0.65, 0.6, 0.6)};
    h.records = {RecordIn{1001, "BirthRecord", false, false}, RecordIn{1002, "MarriageRecord", false, false},
                 RecordIn{1003, "DeathRecord", false, false}, RecordIn{1004, "Will", false, false},
                 RecordIn{1005, "Almanac", false, false}, RecordIn{1006, "Newspaper", false, false}};
    out.push_back(Case{"kept", h});
  }
  {
    House h = workplace("town_hall", "", 90, 42);
    h.occupants = {worker(57, "Town Hall", 0.5, 0.6, 0.5), worker(63, "Town Hall", 0.6, 0.5, 0.4)};
    h.pastSelf = true; // your name is in the register
    h.records = {RecordIn{1001, "BirthRecord", false, false}, RecordIn{1002, "MarriageRecord", false, false},
                 RecordIn{1003, "DeathRecord", false, false}, RecordIn{1004, "Will", false, false},
                 RecordIn{1005, "Almanac", false, false}, RecordIn{1007, "DeathRecord", false, false},
                 RecordIn{1008, "Deed", false, false}};
    out.push_back(Case{"worn", h});
  }
  {
    House h = workplace("town_hall", "", 90, 74); // shut
    h.lastTags = tagsFor(out.back().house, Tuning{});
    h.pastSelf = true;
    h.records = {RecordIn{1001, "BirthRecord", false, false}, RecordIn{1005, "Almanac", false, false},
                 RecordIn{1004, "Will", true, false}};
    out.push_back(Case{"derelict", h});
  }
  // --- farmhouse: Hollow Creek Farms ---
  {
    House h = workplace("farmhouse", "hollow_creek_farms", 100, 14);
    h.occupants = {worker(49, "Hollow Creek Farms", 0.65, 0.5, 0.5), worker(23, "Hollow Creek Farms", 0.45, 0.5, 0.7),
                   worker(31, "Hollow Creek Farms", 0.5, 0.5, 0.5), worker(19, "Hollow Creek Farms", 0.4, 0.5, 0.6)};
    out.push_back(Case{"kept", h});
  }
  {
    House h = workplace("farmhouse", "hollow_creek_farms", 100, 40);
    h.occupants = {worker(71, "Hollow Creek Farms", 0.55, 0.5, 0.4), worker(38, "Hollow Creek Farms", 0.35, 0.5, 0.5),
                   worker(26, "Hollow Creek Farms", 0.4, 0.5, 0.6)};
    h.pastSelf = true; // you worked the farm once
    out.push_back(Case{"worn", h});
  }
  {
    House h = workplace("farmhouse", "hollow_creek_farms", 100, 70); // the co-op folded
    h.lastTags = tagsFor(out.back().house, Tuning{});
    h.pastSelf = true;
    out.push_back(Case{"derelict", h});
  }
  return out;
}

} // namespace proof
} // namespace ihi
