#pragma once
// The three households INT-01 dresses House A for (a game by Apoth/TP). Owner: Interiors (INT).
// One house over three lives, so the three Wear looks also tell one story:
//   kept     - a young family; the player is their nine-year-old.
//   worn     - forty years on: the mother, widowed this spring, alone with her books.
//              The nine-year-old was one of the player's past lives (Echo).
//   derelict - years after her death: nobody lives here, the heirs took what they wanted.
#include "ItsHistoryInteriors/Interiors.h"

#include <string>
#include <vector>

namespace ihi {
namespace proof {

struct Case {
  std::string name;
  House house;
};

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
  return out;
}

} // namespace proof
} // namespace ihi
