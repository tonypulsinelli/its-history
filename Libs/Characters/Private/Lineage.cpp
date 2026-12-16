#include "ItsHistoryCharacters/Lineage.h"

namespace ihc {

const Genome& Lineage::add(PersonKey id, uint64_t seed, PersonKey mother, PersonKey father) {
  auto it = people_.find(id);
  if (it != people_.end()) return it->second;
  const Genome* m = find(mother);
  const Genome* f = find(father);
  Genome g;
  if (m && f) g = inherit(*m, *f, seed);
  else g = makeFounder(seed);
  return people_.emplace(id, g).first->second;
}

const Genome& Lineage::addIdenticalTwin(PersonKey id, uint64_t seed, PersonKey twinOf) {
  auto it = people_.find(id);
  if (it != people_.end()) return it->second;
  const Genome* t = find(twinOf);
  return people_.emplace(id, t ? identicalTwin(*t, seed) : makeFounder(seed)).first->second;
}

const Genome* Lineage::find(PersonKey id) const {
  if (id == kNoPerson) return nullptr;
  auto it = people_.find(id);
  return it == people_.end() ? nullptr : &it->second;
}

} // namespace ihc
