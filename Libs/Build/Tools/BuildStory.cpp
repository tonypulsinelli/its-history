// Reads a run of build mode: one soul builds onto a house, dies, and comes
// back twice. Prints what each later life finds. Run with no arguments.
#include "ItsHistoryBuild/Catalog.h"
#include "ItsHistoryBuild/Edit.h"
#include "ItsHistoryBuild/History.h"
#include "ItsHistoryBuild/Plan.h"

#include <cstdio>
#include <fstream>
#include <sstream>

using namespace ihb;

static std::string readFile(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

static void act(Plan& p, const Catalog& c, const Rules& r, Builder& b, Action a, const char* what) {
  Verdict v = checkAction(p, c, r, b, a);
  if (v.refusal == Refusal::NeedsPermit) {
    std::printf("    permit filed for %s (fee %d, %d days)\n", what, v.permitFee, v.permitDays);
    b.wealth -= v.permitFee;
    b.permitGranted = true;
    v = apply(p, c, r, b, a);
    b.permitGranted = false;
  } else if (v.ok()) {
    v = apply(p, c, r, b, a);
  }
  if (v.ok()) {
    b.wealth -= v.cost;
    if (!a.mark.empty()) b.signatureUsed = true;
    std::printf("    %-34s cost %6.1f  wealth left %7.1f\n", what, v.cost, b.wealth);
  } else {
    std::printf("    %-34s refused: %s\n", what, refusalText(v.refusal));
  }
}

static void printEchoes(const Plan& p, const Catalog& c, SoulKey soul) {
  const auto echoes = recognise(p, c, soul);
  if (echoes.empty()) std::printf("    nothing here feels familiar\n");
  for (const Echo& e : echoes) {
    const PieceDef& d = c.pieces[size_t(c.find(e.def))];
    std::printf("    %3d  %s%s%s%s%s\n", e.strength, e.missing ? "(gone) " : "", d.label.c_str(),
                e.mark.empty() ? "" : " \"", e.mark.c_str(), e.mark.empty() ? "" : "\"");
  }
}

static void printFates(const std::vector<FateEvent>& ev, const Catalog& c) {
  for (const FateEvent& e : ev)
    std::printf("    %-10s %s\n", fateName(e.fate), c.pieces[size_t(c.find(e.def))].label.c_str());
}

int main() {
  Catalog cat;
  Rules rules;
  std::string err;
  if (!cat.parseCsv(readFile(std::string(IHB_DATA_DIR) + "/catalog.csv"), err) ||
      !rules.parseCsv(readFile(std::string(IHB_DATA_DIR) + "/rules.csv"), err)) {
    std::printf("data: %s\n", err.c_str());
    return 1;
  }
  // 2 Church Lane's parcel from Town's lots.json, with the house the town built.
  Plan p = startingPlan(lotFromParcel(2400.0, 3800.0, 7.4, "house"), cat, rules, 2, 2, 1, 0);

  std::printf("Life 1 (soul 7, age 34, owns the house at 2 Church Lane, an 8 x 12 cell lot)\n");
  Builder me;
  me.person = 101; me.soul = 7; me.ageYears = 34; me.wealth = 900; me.owns = true; me.today = 12000;
  act(p, cat, rules, me, Action::place("room", 5, 2), "a side room");
  act(p, cat, rules, me, Action::place("room_upper", 3, 1, 1), "an upstairs bedroom");
  act(p, cat, rules, me, Action::place("room_upper", 3, 2, 1), "a second upstairs room");
  act(p, cat, rules, me, Action::place("stairs", 3, 2, 0), "stairs");
  act(p, cat, rules, me, Action::place("window", 3, 1, 1, Side::S), "a window over the street");
  act(p, cat, rules, me, Action::place("pool_small", 4, 5), "a pool");
  act(p, cat, rules, me, Action::place("tree", 0, 11), "an oak sapling");
  act(p, cat, rules, me, Action::place("piano", 5 * kSubPerCell, 2 * kSubPerCell), "an upright piano");
  act(p, cat, rules, me, Action::place("tv_crt", 4 * kSubPerCell, 2 * kSubPerCell), "a CRT television");
  Action sig = Action::place("initials_step", 3, 0);
  sig.mark = "T.P. + A. 1987";
  act(p, cat, rules, me, sig, "initials in the front step");
  act(p, cat, rules, me, Action::place("room", 7, 11), "a shed off on its own");
  act(p, cat, rules, me, Action::place("pool_large", 2, 1), "a big pool across the kitchen");

  std::printf("\nGap of 34 years: a stranger buys it, then the builder's granddaughter\n");
  GapInput g1;
  g1.seed = 0x5EED0001ULL; // the sim draws this from World::rng
  g1.conditionAfter = 58;
  g1.dayAfter = 24400;
  g1.owners = {OwnerSpan{300, 120, 13000, {}}, OwnerSpan{301, 450, 20000, {Regard{101, 0.7, true}}}};
  printFates(ageThroughGap(p, cat, rules, g1), cat);

  std::printf("\nLife 2 (soul 7 again, a neighbour's child) walks past at 19:\n");
  printEchoes(p, cat, 7);

  std::printf("\nGap of 61 years: left empty, it falls to ruin\n");
  GapInput g2;
  g2.seed = 0x5EED0002ULL;
  g2.conditionAfter = 3;
  g2.dayAfter = 46700;
  printFates(ageThroughGap(p, cat, rules, g2), cat);

  std::printf("\nLife 3 (soul 7) finds the empty lot:\n");
  printEchoes(p, cat, 7);
  for (const Piece& q : p.pieces)
    std::printf("    on the lot: %s (%s)\n", cat.pieces[size_t(cat.find(q.def))].label.c_str(), wearStage(q.condition10));

  std::printf("\nPlan hash: %016llx\n", (unsigned long long)planHash(p));
  return 0;
}
