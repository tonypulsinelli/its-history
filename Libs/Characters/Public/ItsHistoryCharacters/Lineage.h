#pragma once
// Genomes keyed by the sim's own people. Faces must follow the sim's family
// tree, so nothing here invents identity: the sim (Sim/Public) supplies each
// person's id, a stable 64-bit seed and the ids of their mother and father,
// and this book derives the genome from those alone.
//
// Register people in birth order (parents before children), which is the
// order the sim creates them in. A person whose parent ids are unknown (the
// first settlers, newcomers) is a founder.
#include "ItsHistoryCharacters/Genome.h"

#include <cstdint>
#include <map>

namespace ihc {

using PersonKey = int64_t;              // the sim's PersonId
constexpr PersonKey kNoPerson = -1;     // pass for an unknown parent

class Lineage {
public:
  // Adds a person and returns their genome. Adding the same id again returns
  // the stored genome unchanged (idempotent: safe to call on every load).
  // A parent that was never added counts as unknown, and the person becomes a
  // founder: the sim must add parents first for inheritance to hold.
  const Genome& add(PersonKey id, uint64_t seed, PersonKey mother = kNoPerson, PersonKey father = kNoPerson);
  // Identical twins share the sibling's genes but keep their own seed's quirks.
  const Genome& addIdenticalTwin(PersonKey id, uint64_t seed, PersonKey twinOf);

  const Genome* find(PersonKey id) const;
  bool contains(PersonKey id) const { return find(id) != nullptr; }
  size_t size() const { return people_.size(); }

private:
  std::map<PersonKey, Genome> people_; // ordered: deterministic iteration
};

} // namespace ihc
