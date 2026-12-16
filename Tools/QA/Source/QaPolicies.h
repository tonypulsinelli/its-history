#pragma once
// QA player policies: scripted players that stress the sim the way real
// players (and bored, curious or malicious ones) will. The studio's own
// policies (family, saboteur, ownfather, mixed) come from Runner/Policies.h.
#include "ItsHistory/Simulation.h"
#include "Policies.h"

#include <memory>
#include <string>
#include <vector>

namespace qa {

// Every policy name the sweep knows, studio policies first.
const std::vector<std::string>& allPolicies();
std::unique_ptr<ih::PlayerAgent> makeQaPolicy(const std::string& name);

// AFK player: never acts, refuses every bond and child.
class IdlePolicy : public ih::PlayerAgent {
public:
  bool acceptsBond(const ih::World&, const ih::Person&, const ih::Person&) override { return false; }
  bool wantsChild(const ih::World&, const ih::Person&) override { return false; }
};

// Says yes to everything: every bond, a child every week, befriends and
// flirts with whoever is around. Stresses births, households and housing.
class YesPolicy : public ih::PlayerAgent {
public:
  void takeTurn(ih::PlayerApi& api) override;
  bool acceptsBond(const ih::World&, const ih::Person& self, const ih::Person&) override { return self.partner == ih::kNone; }
  bool wantsChild(const ih::World&, const ih::Person&) override { return true; }
};

// Takes a risk every day from 16: the shortest legitimate lives.
class RiskPolicy : public ih::FamilyPolicy {
public:
  void onDay(ih::PlayerApi& api) override;
};

// Ends each life at 18 by choice. Loops and achievements must never reward it.
class SuicidePolicy : public ih::FamilyPolicy {
public:
  void onDay(ih::PlayerApi& api) override;
};

// A family life on medicine every week: the longest legitimate lives.
class MedicPolicy : public ih::FamilyPolicy {
public:
  void takeTurn(ih::PlayerApi& api) override;
};

// Completionist: chases its omens and every echo, writes every week.
class CompletionistPolicy : public ih::FamilyPolicy {
public:
  void takeTurn(ih::PlayerApi& api) override;
  bool wantsChild(const ih::World&, const ih::Person& self) override { return self.children.size() < 4; }
};

// Goes over the Falls on a dare from a friend at every chance from 16
// (Came Up Laughing), otherwise a family life.
class DarerPolicy : public ih::FamilyPolicy {
public:
  void onDay(ih::PlayerApi& api) override;
};

// Plays the gameplay levers hard: lives healthily, studies and works at full
// effort, sinks money into the house every season, quits a job now and then.
class StriverPolicy : public ih::FamilyPolicy {
public:
  void takeTurn(ih::PlayerApi& api) override;
};

// Random verbs with random (sometimes nonsense but in-range) arguments.
class FuzzPolicy : public ih::PlayerAgent {
public:
  void takeTurn(ih::PlayerApi& api) override;
  void onDay(ih::PlayerApi& api) override;
  bool acceptsBond(const ih::World& w, const ih::Person&, const ih::Person&) override;
  bool wantsChild(const ih::World& w, const ih::Person&) override;
  int chooseBirth(const ih::World& w, const std::vector<ih::PersonId>& m) override;
  int chooseLifeEvent(const ih::World& w, const ih::LifeEventOffer& offer) override;
  // Lets the fuzzer reach Simulation-level calls (building plans). Optional.
  ih::Simulation* sim_ = nullptr;
};

} // namespace qa
