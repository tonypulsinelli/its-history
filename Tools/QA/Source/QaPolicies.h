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
  explicit DarerPolicy(double fromAge = 16) : fromAge_(fromAge) {}
  void onDay(ih::PlayerApi& api) override;
private:
  double fromAge_;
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

// --- Achievement chasers (Narrative's QA-18/19 follow-up) -------------------
// Each plays toward one rare achievement so the sweep measures whether it is
// reachable at all; the sim still rolls every outcome.

// Your Own Grandchild: a family life; on the day a grandchild is born, a
// reckless dare (the sim decides if it kills).
class GrandparentPolicy : public ih::FamilyPolicy {
public:
  void onDay(ih::PlayerApi& api) override;
  bool wantsChild(const ih::World&, const ih::Person& self) override { return self.children.size() < 4; }
};

// Long Table: marries early and never stops wanting children.
class BigFamilyPolicy : public ih::FamilyPolicy {
public:
  bool wantsChild(const ih::World&, const ih::Person&) override { return true; }
};

// Unmarked: keeps to themself, never bonds or has children, lives as long as
// they can so everyone who knew them is gone first.
class HermitPolicy : public ih::PlayerAgent {
public:
  void takeTurn(ih::PlayerApi& api) override;
  // Turns the stone down when offered (elder_choose_epitaph's "_none" choice).
  int chooseLifeEvent(const ih::World& w, const ih::LifeEventOffer& offer) override;
  bool acceptsBond(const ih::World&, const ih::Person&, const ih::Person&) override { return false; }
  bool wantsChild(const ih::World&, const ih::Person&) override { return false; }
};

// Superstitious: the completionist plus extra friends, so every omen kind
// (friends, enemy, married, children, age, diaries, echoes) gets a push.
class OmensPolicy : public CompletionistPolicy {
public:
  void takeTurn(ih::PlayerApi& api) override;
};

// Wrong Door: chases omens, makes enemies on purpose, and with the choice
// picks the mother whose family hated a past self the most.
class GrudgePolicy : public OmensPolicy {
public:
  void takeTurn(ih::PlayerApi& api) override;
  int chooseBirth(const ih::World& w, const std::vector<ih::PersonId>& mothers) override;
};

// Family Tradition / Full Circle: every loop it can reach. As a man a reckless
// dare on each child's birth day (own_father); as a woman always wants
// children (own_mother is the sim's call); on a grandchild's birth day, the
// same dare (own_grandchild).
class LooperPolicy : public ih::FamilyPolicy {
public:
  void onDay(ih::PlayerApi& api) override;
  bool wantsChild(const ih::World&, const ih::Person&) override { return true; }
};

} // namespace qa
