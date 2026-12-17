// Family resemblance and past-life recognition.
//
// The sim never computes faces. The game layer plugs the character library
// into World::likeness (Libs/Characters: sharedFeatures over its Lineage), and
// the sim turns what it reports into things people say: "she has her late
// grandmother's eyes", or, for the player, someone who remembers a past self
// seeing that face again. With no hook set nothing here draws a random number,
// so history is unchanged.
#include "Systems.h"

#include <algorithm>

namespace ih {
namespace sys {

namespace {

std::string joinFeatures(const std::vector<std::string>& f) {
  const size_t n = std::min<size_t>(f.size(), 3); // more than three reads as a list
  std::string out;
  for (size_t i = 0; i < n; ++i) {
    if (i > 0) out += (i + 1 == n) ? " and " : ", ";
    out += f[i];
  }
  return out;
}

// The features a line names: the first three, as joinFeatures does.
static std::vector<std::string> firstFeatures(const std::vector<std::string>& f) {
  return std::vector<std::string>(f.begin(), f.begin() + std::ptrdiff_t(std::min<size_t>(f.size(), 3)));
}

// The relation line for an ancestor `generation` steps up (2 = grandparent).
static std::string relationLineId(int generation) {
  std::string id = "relation.grandparent";
  if (generation == 3) id = "relation.great_grandparent";
  if (generation == 4) id = "relation.great_great_grandparent";
  if (generation > 4) id = "relation.distant_grandparent";
  return "Narrative_SimFallbacks/" + id;
}

std::string ancestorWord(Sex s, int generation) {
  // Past great-great, the line says forefather/foremother (relation.distant_grandparent).
  if (generation > 4) return s == Sex::Female ? "foremother" : "forefather";
  std::string w = s == Sex::Female ? "grandmother" : "grandfather";
  for (int g = 2; g < generation; ++g) w = "great-" + w;
  return w;
}

const char* possessive(Sex s) { return s == Sex::Female ? "her" : "his"; }

// Ancestors from `generation` 2 up to `maxGen`, nearest generation first,
// mother's side before father's: a fixed order, so ties resolve the same way.
void collectAncestors(const World& w, PersonId id, int maxGen, std::vector<std::pair<PersonId, int>>& out) {
  std::vector<PersonId> gen{id};
  for (int g = 1; g <= maxGen; ++g) {
    std::vector<PersonId> next;
    for (PersonId p : gen) {
      const Person& q = w.person(p);
      if (q.mother != kNone) next.push_back(q.mother);
      if (q.father != kNone) next.push_back(q.father);
    }
    if (g >= 2)
      for (PersonId a : next) out.emplace_back(a, g);
    gen.swap(next);
    if (gen.empty()) break;
  }
}

bool knewWell(const World& w, PersonId who, PersonId subject, double minStrength) {
  for (const Memory& m : w.person(who).memories)
    if (m.subject == subject && m.hops == 0 && m.strength >= minStrength) return true;
  return false;
}

// Kin share faces for ordinary reasons: a past self who is your ancestor or
// sibling (Your Own Father, a rebirth into your own line) is no mystery.
bool familyFace(const World& w, PersonId me, PersonId past, int generations) {
  const Person& a = w.person(me);
  const Person& b = w.person(past);
  if ((a.mother != kNone && a.mother == b.mother) || (a.father != kNone && a.father == b.father)) return true;
  std::vector<PersonId> gen{me};
  for (int g = 0; g < generations && !gen.empty(); ++g) {
    std::vector<PersonId> next;
    for (PersonId p : gen)
      for (PersonId parent : {w.person(p).mother, w.person(p).father})
        if (parent != kNone) {
          if (parent == past) return true;
          next.push_back(parent);
        }
    gen.swap(next);
  }
  return false;
}

} // namespace

void remarkOnLikeness(World& w, PersonId newborn) {
  if (!w.likeness) return;
  const LikenessConfig& lc = w.cfg.likeness;
  if (!w.rng.chance(lc.birthRemarkChance)) return;
  std::vector<std::pair<PersonId, int>> ancestors;
  collectAncestors(w, newborn, lc.ancestorGenerations, ancestors);
  PersonId best = kNone;
  int bestGen = 0;
  std::vector<std::string> bestFeatures, features;
  for (const auto& a : ancestors) {
    features.clear();
    w.likeness(newborn, a.first, features);
    if (int(features.size()) < lc.minSharedFeatures) continue;
    if (features.size() > bestFeatures.size()) { // strictly more: nearer generation wins ties
      best = a.first;
      bestGen = a.second;
      bestFeatures = features;
    }
  }
  if (best == kNone) return;
  const Person& baby = w.person(newborn);
  const Person& anc = w.person(best);
  std::string text = "People say " + w.nameOf(newborn) + " has " + possessive(baby.sex) + " " +
                     (anc.alive() ? "" : "late ") + ancestorWord(anc.sex, bestGen) + " " + w.nameOf(best) + "'s " +
                     joinFeatures(bestFeatures);
  const double significance = anc.alive() ? 0.15 : 0.25; // a dead face coming back is a story
  // Grammar is the template's (SIM-28): "his/her" from {name_g}, the ancestor word from
  // a relation line chosen by generation, gendered by {ancestor_g}.
  const TextRef ref = textKeys(simLine(anc.alive() ? "fact.resembles_ancestor" : "fact.resembles_late_ancestor",
                                       {textPerson("name", newborn), textPerson("ancestor", best),
                                        textTemplate("relation", relationLineId(bestGen)),
                                        textNumber("generation", bestGen)}),
                               "features", firstFeatures(bestFeatures));
  const FactId f = w.addFact(FactKind::Resemblance, significance, ref, text, {newborn, best});
  w.witness(f);
}

void yearlyRecognition(World& w) {
  if (!w.likeness || w.playerSoul == kNone) return;
  const Soul& soul = w.soul(w.playerSoul);
  const PersonId me = soul.current;
  if (me == kNone || !w.person(me).alive()) return;
  const LikenessConfig& lc = w.cfg.likeness;
  if (w.person(me).ageYears(w.today) < lc.recognitionMinAge) return;

  std::vector<std::string> features;
  for (PersonId past : soul.incarnations) {
    if (past == me || familyFace(w, me, past, std::max(2, lc.ancestorGenerations))) continue;
    features.clear();
    w.likeness(me, past, features);
    if (int(features.size()) < std::max(1, lc.recognitionMinFeatures)) continue;
    for (PersonId who : w.living) {
      if (who == me) continue;
      const std::vector<PersonId>& seen = w.person(me).recognizedBy;
      if (std::find(seen.begin(), seen.end(), who) != seen.end()) continue;
      if (!knewWell(w, who, past, lc.recognitionMinMemory)) continue;
      const Opinion* o = w.opinion(who, me);
      if (!o || o->familiarity < lc.recognitionMinFamiliarity) continue;
      if (!w.rng.chance(lc.recognitionChancePerYear)) continue;
      const std::string text =
          w.nameOf(who) + " stares at " + w.nameOf(me) + ": \"You have " + w.nameOf(past) + "'s " + joinFeatures(features) + ".\"";
      const TextRef ref = textKeys(
          simLine("fact.recognized", {textPerson("name", who), textPerson("other", me), textPerson("past", past)}),
          "features", firstFeatures(features));
      const FactId f = w.addFact(FactKind::Resemblance, 0.3, ref, text, {me, who, past}, w.playerSoul);
      w.witness(f);
      Person& self = w.person(me);
      self.recognizedBy.push_back(who);
      self.uncanny += lc.recognitionUncanny;
      if (self.uncanny >= 1.0) grant(w, w.playerSoul, "Old Soul");
      return; // one a year is plenty
    }
  }
}

} // namespace sys
} // namespace ih
