#pragma once
// Reference adapter: plugs the character library (Libs/Characters) into the
// sim's World::likeness hook. The sim itself never includes this; the game
// layer (and the headless runner's --likeness flag) owns the dependency.
//
// People are registered in the Lineage lazily, parents first, from the sim's
// own ids, Person::seed and parent ids, so the genome of anyone the sim asks
// about follows the family tree exactly. Lineage::add is idempotent.
#include "ItsHistory/World.h"
#include "ItsHistoryCharacters/Appearance.h"
#include "ItsHistoryCharacters/Lineage.h"

#include <string>
#include <vector>

namespace ih {

class CharacterLikeness {
public:
  explicit CharacterLikeness(double threshold = 0.86) : threshold_(threshold) {}

  // Forget every genome: call after Simulation::load() brings in a different
  // town, whose person ids mean other people. (load() keeps the hook itself.)
  void reset() { lineage_ = ihc::Lineage(); }

  // Sets w.likeness. This object must outlive the world's use of the hook.
  void attach(World& w) {
    World* world = &w;
    w.likeness = [this, world](PersonId a, PersonId b, std::vector<std::string>& out) {
      const ihc::Genome& ga = ensure(*world, a);
      const ihc::Genome& gb = ensure(*world, b);
      for (ihc::Feature f : ihc::sharedFeatures(ga, gb, threshold_)) out.push_back(ihc::toString(f));
    };
  }

private:
  const ihc::Genome& ensure(const World& w, PersonId id) {
    if (const ihc::Genome* g = lineage_.find(id)) return *g;
    const Person& p = w.person(id);
    if (p.mother != kNone) ensure(w, p.mother);
    if (p.father != kNone) ensure(w, p.father);
    return lineage_.add(id, p.seed, p.mother != kNone ? p.mother : ihc::kNoPerson,
                        p.father != kNone ? p.father : ihc::kNoPerson);
  }

  double threshold_;
  ihc::Lineage lineage_;
};

} // namespace ih
