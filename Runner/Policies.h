#pragma once
// Scripted stand-ins for a human player, used by the headless runner and tests.
#include "ItsHistory/Simulation.h"

#include <memory>
#include <string>

namespace ih {

// Lives a warm, ordinary life: friends, a partner, kids, a diary, a letter
// to the future. Explores past-life echoes once old enough.
class FamilyPolicy : public PlayerAgent {
public:
  void takeTurn(PlayerApi& api) override;
  bool acceptsBond(const World& w, const Person& self, const Person& other) override;
  bool wantsChild(const World& w, const Person& self) override;
protected:
  void explore(PlayerApi& api);
  PersonId exploredFor_ = kNone;
};

// Tony's "social dickhead": celibate, and breaks up every couple it can.
class SaboteurPolicy : public FamilyPolicy {
public:
  void takeTurn(PlayerApi& api) override;
  bool acceptsBond(const World&, const Person&, const Person&) override { return false; }
  bool wantsChild(const World&, const Person&) override { return false; }
};

// Tries to become their own father: as a man, find a partner, conceive, and
// die in the last weeks of the pregnancy. As a woman, lives a family life.
class OwnFatherPolicy : public FamilyPolicy {
public:
  void takeTurn(PlayerApi& api) override;
};

// Picks a different policy for each life.
class MixedPolicy : public PlayerAgent {
public:
  void takeTurn(PlayerApi& api) override;
  bool acceptsBond(const World& w, const Person& self, const Person& other) override;
  bool wantsChild(const World& w, const Person& self) override;
private:
  PlayerAgent& pick(const World& w);
  FamilyPolicy family_;
  SaboteurPolicy saboteur_;
  OwnFatherPolicy ownFather_;
};

std::unique_ptr<PlayerAgent> makePolicy(const std::string& name);

} // namespace ih
