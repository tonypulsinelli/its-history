#include "ItsHistoryCharacters/Wardrobe.h"

#include <set>

namespace ihc {

namespace {

const char* kHeader = "id,slot,name,eras,classes,jobs,stages,cut,seasons,formality,weight,palette,dress";

std::vector<std::string> split(const std::string& s, char sep) {
  std::vector<std::string> out;
  std::string cur;
  for (char ch : s) {
    if (ch == sep) {
      out.push_back(cur);
      cur.clear();
    } else {
      cur += ch;
    }
  }
  out.push_back(cur);
  return out;
}

template <class E, int N> bool parseEnum(const std::string& s, const char* const (&names)[N], E& out) {
  for (int i = 0; i < N; ++i) {
    if (s == names[i]) {
      out = E(i);
      return true;
    }
  }
  return false;
}

const char* const kEraNames[] = {"80s", "90s", "modern"};
const char* const kClassNames[] = {"working", "middle", "wealthy"};
const char* const kSlotNames[] = {"top", "bottom", "fullbody", "outer", "shoes", "headwear", "accessory"};
const char* const kFormalityNames[] = {"casual", "work", "formal", "sleep"};
const char* const kStageNames[] = {"baby", "toddler", "child", "teen", "young_adult", "adult", "elder"};
const char* const kJobNames[] = {"farm", "sawmill", "store", "tavern", "clinic", "newspaper",
                                 "workshop", "school", "townhall", "student", "none", "any"};

template <int N> bool parseMask(const std::string& field, const char* const (&names)[N], unsigned& mask) {
  mask = 0;
  for (const std::string& part : split(field, '|')) {
    int idx = 0;
    if (!parseEnum(part, names, idx)) return false;
    mask |= 1u << idx;
  }
  return mask != 0;
}

bool hasJob(const Garment& g, const std::string& job) {
  for (const std::string& j : g.jobs)
    if (j == job) return true;
  return false;
}

struct Picker {
  uint64_t seed;
  uint64_t n = 0;
  double next() { return unitDraw(seed, n++); }
  // Index by weights, -1 if none positive.
  int weighted(const std::vector<double>& w) {
    double total = 0.0;
    for (double x : w) total += x;
    if (total <= 0.0) return -1;
    double roll = next() * total;
    for (size_t i = 0; i < w.size(); ++i) {
      if (w[i] <= 0.0) continue;
      roll -= w[i];
      if (roll < 0.0) return int(i);
    }
    for (size_t i = w.size(); i > 0; --i)
      if (w[i - 1] > 0.0) return int(i - 1);
    return -1;
  }
};

} // namespace

const char* toString(Era e) { return kEraNames[int(e)]; }
const char* toString(SocialClass c) { return kClassNames[int(c)]; }
const char* toString(Slot s) { return kSlotNames[int(s)]; }
const char* toString(Formality f) { return kFormalityNames[int(f)]; }

// Strict, locale-free decimal: digits with an optional single '.', nothing else.
static bool parseWeight(const std::string& s, double& out) {
  if (s.empty() || s.size() > 12) return false;
  double whole = 0.0, frac = 0.0, scale = 1.0;
  bool dot = false, digits = false;
  for (char ch : s) {
    if (ch == '.' && !dot) { dot = true; continue; }
    if (ch < '0' || ch > '9') return false;
    digits = true;
    if (dot) { scale /= 10.0; frac += double(ch - '0') * scale; }
    else whole = whole * 10.0 + double(ch - '0');
  }
  out = whole + frac;
  return digits;
}

Catalogue parseWardrobeCsv(const std::string& textIn) {
  Catalogue cat;
  std::string text = textIn;
  if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
    text.erase(0, 3); // UTF-8 BOM
  std::set<std::string> seen;
  std::vector<std::string> lines = split(text, '\n');
  for (std::string& l : lines)
    if (!l.empty() && l.back() == '\r') l.pop_back();
  while (!lines.empty() && lines.back().empty()) lines.pop_back();
  if (lines.empty() || lines[0] != kHeader) {
    cat.errors.push_back("header must be: " + std::string(kHeader));
    return cat;
  }
  for (size_t i = 1; i < lines.size(); ++i) {
    const std::string where = "line " + std::to_string(i + 1) + ": ";
    const std::vector<std::string> f = split(lines[i], ',');
    if (f.size() != 13) {
      cat.errors.push_back(where + "expected 13 fields, got " + std::to_string(f.size()));
      continue;
    }
    Garment g;
    g.id = f[0];
    g.name = f[2];
    g.cut = f[7];
    bool ok = !g.id.empty() && parseEnum(f[1], kSlotNames, g.slot) && parseMask(f[3], kEraNames, g.eras) &&
              parseMask(f[4], kClassNames, g.classes) && parseMask(f[6], kStageNames, g.stages) &&
              parseEnum(f[9], kFormalityNames, g.formality);
    unsigned jobMask = 0;
    ok = ok && parseMask(f[5], kJobNames, jobMask);
    if (ok) {
      for (const std::string& j : split(f[5], '|'))
        if (j != "any" && j != "none") g.jobs.push_back(j);
      if (f[8] == "warm") g.season = Season::Warm;
      else if (f[8] == "cold") g.season = Season::Cold;
      else if (f[8] == "any") g.season = Season::Any;
      else ok = false;
      if (g.cut != "fitted" && g.cut != "straight" && g.cut != "any") ok = false;
      if (!parseWeight(f[10], g.weight) || g.weight <= 0.0) ok = false;
      if (f[12] == "f") g.dress = Dress::Feminine;
      else if (f[12] == "m") g.dress = Dress::Masculine;
      else if (f[12] != "any") ok = false;
      g.palette = split(f[11], '|');
      if (g.palette.empty() || g.palette[0].empty()) ok = false;
    }
    if (!ok) {
      cat.errors.push_back(where + "bad value in row '" + f[0] + "'");
      continue;
    }
    if (!seen.insert(g.id).second) {
      cat.errors.push_back(where + "duplicate id '" + g.id + "'");
      continue;
    }
    cat.garments.push_back(g);
  }
  return cat;
}

Dress conventionalDress(Sex s) { return s == Sex::Male ? Dress::Masculine : Dress::Feminine; }

Outfit pickOutfit(const Catalogue& c, const OutfitRequest& r) {
  Outfit out;
  Picker rng{mix64(r.seed ^ 0x0F17ull)};
  const unsigned stageBit = 1u << int(r.stage);
  const unsigned classBit = 1u << int(r.socialClass);
  const bool atWork = r.formality == Formality::Work && !r.job.empty();

  auto eraWeight = [&](const Garment& g) {
    const bool formative = (g.eras >> int(r.formativeEra)) & 1u;
    const bool current = (g.eras >> int(r.currentEra)) & 1u;
    if (r.formativeEra == r.currentEra) return current ? 1.0 : 0.0;
    return (formative ? 0.6 : 0.0) + (current ? 0.4 : 0.0);
  };
  auto fits = [&](const Garment& g) {
    if (!(g.stages & stageBit) || !(g.classes & classBit)) return false;
    if (g.season != Season::Any && r.season != Season::Any && g.season != r.season) return false;
    if (r.wearer != Dress::Any && g.dress != Dress::Any && g.dress != r.wearer) return false;
    return eraWeight(g) > 0.0;
  };
  // Candidates for a slot: job uniform first at work, then the formality's own items.
  auto candidates = [&](Slot slot, bool jobOnly) {
    std::vector<const Garment*> list;
    std::vector<double> w;
    for (const Garment& g : c.garments) {
      if (g.slot != slot || !fits(g)) continue;
      bool ok;
      const bool everyday = g.formality == Formality::Casual || g.formality == Formality::Work;
      if (jobOnly) ok = hasJob(g, r.job) && everyday; // a job's formal pieces wait for formal days
      else if (r.formality == Formality::Work) ok = g.jobs.empty() && everyday;
      else if (r.formality == Formality::Formal)
        ok = g.formality == Formality::Formal && (g.jobs.empty() || (!r.job.empty() && hasJob(g, r.job)));
      else ok = g.jobs.empty() && g.formality == r.formality;
      if (!ok) continue;
      list.push_back(&g);
      w.push_back(g.weight * eraWeight(g));
    }
    return std::make_pair(list, w);
  };
  auto choose = [&](Slot slot, bool preferJob) -> const Garment* {
    if (preferJob && atWork) {
      auto job = candidates(slot, true);
      const int i = rng.weighted(job.second);
      if (i >= 0) return job.first[size_t(i)];
    }
    auto any = candidates(slot, false);
    const int i = rng.weighted(any.second);
    return i >= 0 ? any.first[size_t(i)] : nullptr;
  };
  auto hasUniform = [&](Slot slot) { return atWork && !candidates(slot, true).first.empty(); };
  auto total = [&](Slot slot) {
    double t = 0.0;
    if (atWork) for (double x : candidates(slot, true).second) t += x;
    if (t > 0.0) return t * 100.0; // a uniform exists: wear it
    for (double x : candidates(slot, false).second) t += x;
    return t;
  };

  std::string lastColour;
  auto add = [&](const Garment* g, bool hero) {
    if (!g) return;
    std::vector<double> w;
    for (const std::string& tok : g->palette) {
      double x = 1.0;
      if (tok == lastColour && g->palette.size() > 1) x = 0.15; // keep top and bottom apart
      if (hero && !r.familyColour.empty() && tok == r.familyColour) x *= 3.0;
      w.push_back(x);
    }
    const int i = rng.weighted(w);
    OutfitPiece p;
    p.garment = g;
    p.colour = g->palette[size_t(i < 0 ? 0 : i)];
    lastColour = p.colour;
    out.pieces.push_back(p);
  };

  // Body: fullbody vs top + bottom, by how much each option weighs.
  const double full = total(Slot::Fullbody);
  const double split = total(Slot::Top) > 0.0 && total(Slot::Bottom) > 0.0 ? (total(Slot::Top) + total(Slot::Bottom)) * 0.5 : 0.0;
  bool covered = false;
  if (full + split > 0.0) {
    if (rng.next() * (full + split) < full) {
      const Garment* g = choose(Slot::Fullbody, true);
      add(g, true);
      covered = g != nullptr;
    } else {
      const Garment* top = choose(Slot::Top, true);
      const Garment* bottom = choose(Slot::Bottom, true);
      add(top, true);
      add(bottom, false);
      covered = top && bottom;
    }
  }

  const bool wantsOuter = r.season == Season::Cold || hasUniform(Slot::Outer) || rng.next() < 0.1;
  if (wantsOuter && r.formality != Formality::Sleep) add(choose(Slot::Outer, true), false);

  const Garment* shoes = r.formality == Formality::Sleep ? nullptr : choose(Slot::Shoes, true);
  add(shoes, false);

  const bool jobHat = hasUniform(Slot::Headwear);
  if (r.formality != Formality::Sleep && (jobHat || rng.next() < (r.season == Season::Cold ? 0.35 : 0.12)))
    add(choose(Slot::Headwear, true), false);
  const bool jobKit = hasUniform(Slot::Accessory);
  if (r.formality != Formality::Sleep && (jobKit || rng.next() < 0.2)) add(choose(Slot::Accessory, true), false);

  const bool needsShoes = r.stage != Stage::Baby && r.formality != Formality::Sleep;
  out.complete = covered && (!needsShoes || shoes != nullptr);
  return out;
}

} // namespace ihc
