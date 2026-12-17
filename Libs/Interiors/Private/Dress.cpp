// Dressing a home (a game by Apoth/TP). Owner: Interiors (INT).
#include "ItsHistoryInteriors/Interiors.h"

#include <algorithm>
#include <cstdio>

namespace ihi {
namespace {

// splitmix64 finaliser: the only source of randomness here, seeded from the building.
uint64_t fin(uint64_t z) {
  z += 0x9E3779B97F4A7C15ull;
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}

class Seq {
public:
  explicit Seq(uint64_t seed) : s_(seed) {}
  uint64_t next() { return fin(s_++); }
  double unit() { return double(next() >> 11) * (1.0 / 9007199254740992.0); } // [0,1)
  int below(int n) { return n <= 0 ? 0 : int(next() % uint64_t(n)); }
private:
  uint64_t s_;
};

std::vector<std::string> splitOn(const std::string& s, char sep) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : s) {
    if (c == sep) {
      out.push_back(cur);
      cur.clear();
    } else {
      cur += c;
    }
  }
  out.push_back(cur);
  return out;
}

bool hasTag(const std::vector<std::string>& tags, const std::string& t) {
  return std::binary_search(tags.begin(), tags.end(), t);
}

// True when one of the expression's all-of terms is exactly this positive tag.
bool asksFor(const std::string& needs, const std::string& tag) {
  for (const std::string& term : splitOn(needs, '+')) {
    if (term == tag) return true;
  }
  return false;
}

bool listHas(const std::string& list, const std::string& item) {
  if (list == "*") return true;
  for (const std::string& s : splitOn(list, '|')) {
    if (s == item) return true;
  }
  return false;
}

std::string snake(const std::string& s) {
  std::string out;
  for (char c : s) {
    if (c >= 'A' && c <= 'Z') out += char(c - 'A' + 'a');
    else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out += c;
    else if (!out.empty() && out.back() != '_') out += '_';
  }
  while (!out.empty() && out.back() == '_') out.pop_back();
  return out;
}

// Quarter-turn-exact rotation of a local offset (u across, v forward) by yaw degrees.
// Uses exact values for multiples of 45 degrees so every compiler agrees; other
// yaws never appear in the data (the tests check).
void rotate(double yaw, double u, double v, double& dx, double& dy) {
  int q = ((int(yaw) % 360) + 360) % 360;
  double c = 0, s = 0;
  const double h = 0.70710678118654752440;
  switch (q) {
    case 0: c = 1; s = 0; break;
    case 45: c = h; s = h; break;
    case 90: c = 0; s = 1; break;
    case 135: c = -h; s = h; break;
    case 180: c = -1; s = 0; break;
    case 225: c = -h; s = -h; break;
    case 270: c = 0; s = -1; break;
    case 315: c = h; s = -h; break;
    default: c = 1; s = 0; break;
  }
  // forward (v) is the yaw direction; across (u) is 90 degrees to its left.
  dx = v * c - u * s;
  dy = v * s + u * c;
}

// Axis-aligned bounds of a w x d footprint centred at (x, y) facing yaw.
Rect footprint(double x, double y, double w, double d, double yaw) {
  double ex = 0, ey = 0, fx = 0, fy = 0;
  rotate(yaw, w / 2, 0, ex, ey);
  rotate(yaw, 0, d / 2, fx, fy);
  double hx = (ex < 0 ? -ex : ex) + (fx < 0 ? -fx : fx);
  double hy = (ey < 0 ? -ey : ey) + (fy < 0 ? -fy : fy);
  return Rect{x - hx, y - hy, x + hx, y + hy};
}

double ramp(double from, double full, double wear) {
  if (full <= from) return wear >= from ? 1.0 : 0.0;
  return smoothstep(from, full, wear);
}

std::string fmt(double v, int decimals) {
  char buf[64];
  if (!(v >= -1e9 && v <= 1e9)) v = 0; // never print nan/inf into the JSON
  if (decimals == 1) std::snprintf(buf, sizeof buf, "%.1f", v);
  else std::snprintf(buf, sizeof buf, "%.3f", v);
  std::string s(buf);
  if (s == "-0.0" || s == "-0.000") s.erase(0, 1);
  return s;
}

std::string quote(const std::string& s) {
  std::string out = "\"";
  for (char c : s) {
    unsigned char u = static_cast<unsigned char>(c);
    if (u < 0x20) {
      char buf[8];
      std::snprintf(buf, sizeof buf, "\\u%04x", unsigned(u));
      out += buf;
      continue;
    }
    if (c == '"' || c == '\\') out += '\\';
    out += c;
  }
  return out + "\"";
}

struct Surface {
  size_t placement; // index of the furniture it is on
  std::string kind;
  double x, y, z, yaw, w, d;
  std::vector<double> used; // local u, v, r triples of clutter already on it
};

class Dresser {
public:
  Dresser(const Data& data, const House& house) : d_(data), h_(house) {
    seed_ = mixStr(mix(mix(0x1A7E5101ull, uint64_t(house.buildingId)), uint64_t(int64_t(house.generation))), house.recipe);
  }

  Result run() {
    r_.tags = dressTags(h_, d_.tuning);
    vacant_ = hasTag(r_.tags, "vacant");
    const LookRow* look = lookFor(h_.wear);
    r_.stage = look ? look->stage : "none";
    r_.look = look ? look->look : "none";
    floors_ = look ? look->floors : 0;
    for (const Param& p : d_.params) {
      double v = p.lo + (p.hi - p.lo) * ramp(p.wearFrom, p.wearFull, h_.wear);
      if (vacant_ && p.hasVacant) v = p.vacant;
      r_.params.push_back(ParamValue{p.name, v});
    }
    if (floors_ <= 0) return r_;
    furniture();
    records();
    clutter();
    return r_;
  }

private:
  uint64_t seedFor(const std::string& a, const std::string& b = std::string()) const {
    return mixStr(mixStr(seed_, a), b);
  }

  // Stages are (wear_min, wear_max], the first also taking its wear_min, as World art's
  // wear_stage(): the sim's edges are "condition below N", so Wear 80 is still derelict.
  const LookRow* lookFor(double wear) const {
    for (size_t i = 0; i < d_.looks.size(); ++i) {
      const LookRow& l = d_.looks[i];
      if ((wear > l.wearMin && wear <= l.wearMax) || (i == 0 && wear <= l.wearMin)) return &l;
    }
    return d_.looks.empty() ? nullptr : &d_.looks.back();
  }

  int jitter(Seq& s) const {
    int j = d_.tuning.wearJitter;
    return j <= 0 ? 0 : s.below(2 * j + 1) - j;
  }

  double dustFor(Seq& s, bool sheltered) const {
    double base = 0;
    for (const ParamValue& p : r_.params) {
      if (p.name == "Dust") base = p.value;
    }
    double v = base * (0.85 + 0.3 * s.unit());
    if (sheltered) v *= 0.25;
    return v > 1 ? 1 : v;
  }

  bool blockedBy(int floor, const Rect& r) const {
    for (const Blocked& b : h_.blocked) {
      if (b.floor == floor && b.box.overlaps(r)) return true;
    }
    return false;
  }

  void furniture() {
    for (const Slot& s : d_.slots) {
      if (s.house != h_.recipe) continue;
      const Room* room = d_.room(s.house, s.room);
      if (room == nullptr || room->floor >= floors_) continue;
      if (!needsMet(s.needs, r_.tags)) continue;
      std::vector<const Prop*> best;
      int bestWeight = -1;
      for (const Prop* p : d_.group(s.group)) {
        if (!needsMet(p->needs, r_.tags)) continue;
        int w = needsWeight(p->needs);
        if (w > bestWeight) {
          best.clear();
          bestWeight = w;
        }
        if (w == bestWeight) best.push_back(p);
      }
      if (best.empty()) continue;
      Seq seq(seedFor("slot", s.id));
      const Prop* p = best[size_t(seq.below(int(best.size())))];
      Rect fp = footprint(s.x, s.y, p->w, p->d, s.yaw);
      if (!p->flat && s.z == 0 && blockedBy(room->floor, fp)) continue;

      Placement pl;
      pl.kind = Kind::Furniture;
      pl.prop = p->id;
      pl.group = p->group;
      pl.room = s.room;
      pl.slot = s.id;
      pl.floor = room->floor;
      pl.x = s.x;
      pl.y = s.y;
      pl.z = d_.floorZ(h_.recipe, room->floor) + s.z;
      pl.yaw = s.yaw;
      pl.echo = asksFor(p->needs, "echo");
      // Something that stood on furniture (a lamp on a side table) follows what happened to it.
      const Placement* support = nullptr;
      bool lostSupport = false;
      if (s.z > 0) supportFor(s, *room, support, lostSupport);
      if (support != nullptr && support->covered) pl.covered = true;
      if (lostSupport) {
        pl.z = d_.floorZ(h_.recipe, room->floor);
        pl.tilt = 90;
        pl.yaw = s.yaw + double(seq.below(181) - 90);
      }
      if (vacant_) {
        int jt = jitter(seq), jp = jitter(seq), jc = jitter(seq);
        if (p->takenAt > 0 && h_.wear >= p->takenAt + jt) {
          ++r_.taken;
          continue;
        }
        if (s.z == 0 && p->tipsAt > 0 && h_.wear >= p->tipsAt + jp) {
          // Fell forward onto its front: its height now lies along the way it faced.
          // Only if it lands inside the room (otherwise it is leaning on the wall: left standing).
          double fx = 0, fy = 0;
          rotate(s.yaw, 0, (p->h - p->d) / 2, fx, fy);
          Rect fallen = footprint(s.x + fx, s.y + fy, p->w, p->h, s.yaw);
          const Rect& b = room->box;
          if (fallen.x0 >= b.x0 - 2 && fallen.x1 <= b.x1 + 2 && fallen.y0 >= b.y0 - 2 && fallen.y1 <= b.y1 + 2) {
            pl.x = s.x + fx;
            pl.y = s.y + fy;
            pl.tilt = 90;
            fp = fallen;
          }
        }
        if (pl.tilt == 0 && !pl.covered && p->coverAt > 0 && h_.wear >= p->coverAt + jc) pl.covered = true;
      }
      pl.dust = dustFor(seq, false);
      r_.placements.push_back(pl);
      if (p->surface != "-" && pl.tilt == 0 && !pl.covered) {
        // Clutter sits on the inner 80% of the top so nothing hangs over an edge.
        surfaces_.push_back(Surface{r_.placements.size() - 1, p->surface, pl.x, pl.y, pl.z + p->surfaceZ, pl.yaw,
                                    p->w * 0.8, p->d * 0.8, {}});
      }
      if (!p->flat && s.z == 0) floorUsed_.push_back(FloorBox{room->floor, fp});
    }
  }

  // The furniture a raised slot (z > 0) stands on: an earlier slot in the same room whose
  // footprint holds this one's centre and whose top is at its height. lost = that slot's
  // piece is gone or knocked over (so this one is on the floor now).
  void supportFor(const Slot& s, const Room& room, const Placement*& support, bool& lost) const {
    support = nullptr;
    lost = false;
    for (const Slot& o : d_.slots) {
      if (&o == &s) break;
      if (o.house != s.house || o.room != s.room || o.z != 0) continue;
      for (const Prop* q : d_.group(o.group)) {
        if (q->surface == "-" || q->surfaceZ < s.z - 3 || q->surfaceZ > s.z + 3) continue;
        if (!footprint(o.x, o.y, q->w, q->d, o.yaw).contains(s.x, s.y)) continue;
        for (const Placement& pl : r_.placements) {
          if (pl.slot == o.id && pl.floor == room.floor) support = &pl;
        }
        lost = support == nullptr || support->tilt != 0;
        return;
      }
    }
  }

  // Tries to put a prop of the given size on a surface; returns false if there is no room.
  bool placeOnSurface(Surface& sf, const Prop& p, Seq& seq, double& x, double& y, double& yaw) {
    double r = (p.w > p.d ? p.w : p.d) * 0.5;
    double gap = d_.tuning.clutterGapCm;
    if (2 * r > sf.w || 2 * r > sf.d) {
      if (p.w > sf.w || p.d > sf.d) return false;
      r = 0; // fits only lying square: allow one, centred
    }
    for (int attempt = 0; attempt < 12; ++attempt) {
      double u = (seq.unit() - 0.5) * (sf.w - 2 * r);
      double v = (seq.unit() - 0.5) * (sf.d - 2 * r);
      bool clash = false;
      for (size_t i = 0; i + 2 < sf.used.size(); i += 3) {
        double du = sf.used[i] - u, dv = sf.used[i + 1] - v, rr = sf.used[i + 2] + r + gap;
        if (du * du + dv * dv < rr * rr) {
          clash = true;
          break;
        }
      }
      if (clash) continue;
      sf.used.push_back(u);
      sf.used.push_back(v);
      sf.used.push_back(r);
      double dx = 0, dy = 0;
      rotate(sf.yaw, u, v, dx, dy);
      x = sf.x + dx;
      y = sf.y + dy;
      yaw = sf.yaw + double(seq.below(91) - 45);
      return true;
    }
    return false;
  }

  bool placeOnFloor(const Room& room, const Prop& p, Seq& seq, double& x, double& y, double& yaw) {
    double hw = p.w / 2, hd = p.d / 2;
    double r = hw > hd ? hw : hd;
    for (int attempt = 0; attempt < 16; ++attempt) {
      double px = room.box.x0 + r + seq.unit() * (room.box.x1 - room.box.x0 - 2 * r);
      double py = room.box.y0 + r + seq.unit() * (room.box.y1 - room.box.y0 - 2 * r);
      Rect fp{px - r, py - r, px + r, py + r};
      bool bad = false;
      for (const KeepOut& k : d_.keepouts) {
        if (k.house == room.house && k.floor == room.floor && k.box.overlaps(fp)) bad = true;
      }
      for (const FloorBox& f : floorUsed_) {
        if (!bad && f.floor == room.floor && f.box.overlaps(fp)) bad = true;
      }
      if (!bad && blockedBy(room.floor, fp)) bad = true;
      if (bad) continue;
      if (!p.flat) floorUsed_.push_back(FloorBox{room.floor, fp});
      x = px;
      y = py;
      yaw = double(seq.below(360));
      return true;
    }
    return false;
  }

  // A spot low on one of the room's walls (stains, peel, diplomas) or up in a corner (cobwebs).
  void placeOnWall(const Room& room, const Prop& p, Seq& seq, bool ceiling, double& x, double& y, double& z,
                   double& yaw) {
    const Rect& b = room.box;
    int side = seq.below(4);
    if (ceiling) {
      x = (side & 1) ? b.x1 - 2 : b.x0 + 2;
      y = (side & 2) ? b.y1 - 2 : b.y0 + 2;
      z = d_.floorZ(h_.recipe, room.floor) + d_.ceilingHeight(h_.recipe, room.floor) - p.h;
      yaw = (side & 1) ? ((side & 2) ? 225 : 135) : ((side & 2) ? 315 : 45);
      return;
    }
    double t = 0.1 + 0.8 * seq.unit();
    switch (side) {
      case 0: x = b.x0 + 1; y = b.y0 + t * (b.y1 - b.y0); yaw = 0; break;
      case 1: x = b.x1 - 1; y = b.y0 + t * (b.y1 - b.y0); yaw = 180; break;
      case 2: x = b.x0 + t * (b.x1 - b.x0); y = b.y0 + 1; yaw = 90; break;
      default: x = b.x0 + t * (b.x1 - b.x0); y = b.y1 - 1; yaw = 270; break;
    }
    double top = d_.ceilingHeight(h_.recipe, room.floor) - p.h;
    z = d_.floorZ(h_.recipe, room.floor) + (top > 40 ? 40 + seq.unit() * (top - 40) : 0);
  }

  void records() {
    for (const RecordIn& rec : h_.records) {
      if (rec.destroyed) continue;
      const RecordRule* rule = nullptr;
      for (const RecordRule& k : d_.records) {
        if (k.kind == rec.kind) rule = &k;
      }
      if (rule == nullptr) continue;
      std::vector<const Prop*> group = d_.group(rule->group);
      if (group.empty()) continue;
      const Prop* p = group.front();
      Seq seq(mix(seedFor("record", rec.kind), uint64_t(rec.id)));
      Placement pl;
      pl.kind = Kind::Record;
      pl.prop = p->id;
      pl.group = p->group;
      pl.rule = rec.kind;
      pl.record = rec.id;
      pl.hidden = rule->hideBelow > 0 && h_.wear < rule->hideBelow && !rec.byOccupant;
      bool placed = false;
      for (const std::string& kind : splitOn(rule->on, '|')) {
        for (Surface& sf : surfaces_) {
          if (sf.kind != kind) continue;
          double x = 0, y = 0, yaw = 0;
          if (!placeOnSurface(sf, *p, seq, x, y, yaw)) continue;
          const Placement& host = r_.placements[sf.placement];
          pl.room = host.room;
          pl.floor = host.floor;
          pl.x = x;
          pl.y = y;
          pl.z = sf.z;
          pl.yaw = yaw;
          placed = true;
          break;
        }
        if (placed) break;
      }
      if (!placed) continue; // nowhere to keep it: the sim still has it at the building
      pl.dust = dustFor(seq, pl.hidden);
      r_.placements.push_back(pl);
    }
  }

  void clutter() {
    for (const ClutterRule& rule : d_.clutter) {
      placedForRule_ = 0;
      if (!needsMet(rule.needs, r_.tags)) continue;
      double k = ramp(rule.wearFrom, rule.wearFull, h_.wear);
      if (rule.fadeFull > 0) k *= 1.0 - ramp(rule.fadeFrom, rule.fadeFull, h_.wear);
      if (k <= 0) continue;
      std::vector<const Prop*> props = d_.group(rule.group);
      if (props.empty()) continue;
      for (const std::string& on : splitOn(rule.on, '|')) {
        if (on == "floor" || on == "wall" || on == "ceiling") {
          for (const Room& room : d_.rooms) {
            if (room.house != h_.recipe || room.floor >= floors_ || !listHas(rule.rooms, room.kind)) continue;
            Seq seq(seedFor(rule.id, on + ":" + room.id));
            int n = countFor(rule, room.box.area() / 10000.0, k, seq);
            for (int i = 0; i < n; ++i) {
              const Prop& p = *props[size_t(seq.below(int(props.size())))];
              Placement pl = clutterPlacement(rule, p, room.id, room.floor);
              double z = d_.floorZ(h_.recipe, room.floor);
              bool ok = true;
              if (on == "floor") ok = placeOnFloor(room, p, seq, pl.x, pl.y, pl.yaw);
              else placeOnWall(room, p, seq, on == "ceiling", pl.x, pl.y, z, pl.yaw);
              if (!ok) continue;
              pl.z = z;
              pl.dust = dustFor(seq, false);
              r_.placements.push_back(pl);
              ++placedForRule_;
            }
          }
          continue;
        }
        for (Surface& sf : surfaces_) {
          if (sf.kind != on) continue;
          // Copy what we need from the host: push_back below may move placements.
          const std::string hostRoom = r_.placements[sf.placement].room;
          const int hostFloor = r_.placements[sf.placement].floor;
          const Room* room = d_.room(h_.recipe, hostRoom);
          if (room == nullptr || !listHas(rule.rooms, room->kind)) continue;
          Seq seq(seedFor(rule.id, "surface:" + r_.placements[sf.placement].slot));
          int n = countFor(rule, (sf.w * sf.d) / 10000.0, k, seq);
          for (int i = 0; i < n; ++i) {
            const Prop& p = *props[size_t(seq.below(int(props.size())))];
            Placement pl = clutterPlacement(rule, p, hostRoom, hostFloor);
            if (!placeOnSurface(sf, p, seq, pl.x, pl.y, pl.yaw)) break;
            pl.z = sf.z;
            pl.dust = dustFor(seq, false);
            r_.placements.push_back(pl);
            ++placedForRule_;
          }
        }
      }
    }
  }

  int countFor(const ClutterRule& rule, double areaM2, double k, Seq& seq) const {
    // Small surfaces still get their one mug: stochastic rounding of the expected count.
    double expect = rule.perM2 * areaM2 * k;
    int n = int(expect + seq.unit());
    if (n > rule.max) n = rule.max;
    if (rule.houseMax > 0 && placedForRule_ + n > rule.houseMax) n = rule.houseMax - placedForRule_;
    return n < 0 ? 0 : n;
  }

  Placement clutterPlacement(const ClutterRule& rule, const Prop& p, const std::string& room, int floor) const {
    Placement pl;
    pl.kind = Kind::Clutter;
    pl.prop = p.id;
    pl.group = p.group;
    pl.room = room;
    pl.rule = rule.id;
    pl.floor = floor;
    pl.echo = rule.echo;
    return pl;
  }

  struct FloorBox {
    int floor;
    Rect box;
  };

  const Data& d_;
  const House& h_;
  uint64_t seed_ = 0;
  bool vacant_ = false;
  int floors_ = 0;
  int placedForRule_ = 0;
  Result r_;
  std::vector<Surface> surfaces_;
  std::vector<FloorBox> floorUsed_;
};

} // namespace

double smoothstep(double e0, double e1, double x) {
  if (e1 <= e0) return x >= e0 ? 1.0 : 0.0;
  double t = (x - e0) / (e1 - e0);
  t = t < 0 ? 0 : (t > 1 ? 1 : t);
  return t * t * (3.0 - 2.0 * t);
}

uint64_t mix(uint64_t h, uint64_t v) { return fin(h ^ fin(v)); }

uint64_t mixStr(uint64_t h, const std::string& s) {
  uint64_t f = 0xCBF29CE484222325ull; // FNV-1a
  for (unsigned char c : s) {
    f ^= c;
    f *= 0x100000001B3ull;
  }
  return mix(h, f);
}

std::string jobTag(const std::string& job) {
  const std::string s = snake(job);
  return s.empty() ? std::string() : "job_" + s;
}

const char* kindName(Kind k) {
  switch (k) {
    case Kind::Furniture: return "furniture";
    case Kind::Clutter: return "clutter";
    case Kind::Record: return "record";
  }
  return "furniture";
}

std::vector<std::string> tagsFor(const House& house, const Tuning& t) {
  std::vector<std::string> tags = house.extraTags;
  auto add = [&tags](const std::string& s) { tags.push_back(s); };
  const std::vector<Occupant>& o = house.occupants;
  if (o.empty()) add("vacant");
  int kids = 0;
  bool allYoungAdults = true, anyAdult = false;
  double maxInt = 0, maxAmb = 0, maxSoc = 0, maxRom = 0, minLife = 1, maxEdu = 0, sumCon = 0;
  for (const Occupant& p : o) {
    if (p.age < 2) add("baby");
    else if (p.age < 5) add("toddler");
    else if (p.age < 13) add("child");
    else if (p.age < 18) add("teen");
    if (p.age < 18) ++kids;
    if (p.age >= 18) {
      anyAdult = true;
      if (p.age >= t.youngHomeMaxAge) allYoungAdults = false;
    }
    if (p.age >= t.elderAge) add("elder");
    if (p.player) add("player");
    if (!jobTag(p.job).empty()) add(jobTag(p.job));
    maxInt = std::max(maxInt, p.intelligence);
    maxAmb = std::max(maxAmb, p.ambition);
    maxSoc = std::max(maxSoc, p.sociability);
    maxRom = std::max(maxRom, p.romanticism);
    minLife = std::min(minLife, p.lifestyle);
    maxEdu = std::max(maxEdu, p.education);
    sumCon += p.conscientiousness;
  }
  if (kids > 0) add("family");
  if (kids >= 2) add("family_big");
  if (kids > 0 || house.hadChildren) add("was_family");
  if (anyAdult && allYoungAdults) add("young_home");
  if (!o.empty()) {
    if (house.married) add("married");
    if (maxInt >= t.readerMin) add("reader");
    if (maxAmb >= t.ambitiousMin) add("ambitious");
    if (maxSoc >= t.socialMin) add("social");
    if (maxRom >= t.romanticMin) add("romantic");
    double con = sumCon / double(o.size());
    if (con >= t.tidyMin) add("tidy");
    if (con <= t.messyMax) add("messy");
    if (minLife <= t.unhealthyMax) add("unhealthy");
    if (maxEdu >= t.educatedMin) add("educated");
    if (house.wealth >= t.wealthyMin) add("wealthy");
    if (house.wealth <= t.poorMax) add("poor");
    if (house.daysSinceDeath >= 0 && house.daysSinceDeath <= t.mourningDays) add("mourning");
  }
  if (house.pastSelf) add("echo");
  std::sort(tags.begin(), tags.end());
  tags.erase(std::unique(tags.begin(), tags.end()), tags.end());
  return tags;
}

std::vector<std::string> dressTags(const House& house, const Tuning& t) {
  std::vector<std::string> tags = tagsFor(house, t);
  if (!house.occupants.empty()) return tags;
  for (const std::string& tag : house.lastTags) {
    if (tag == "mourning" || tag == "player" || tag == "vacant" || tag == "baby" || tag == "toddler" || tag == "child" ||
        tag == "teen" || tag == "family" || tag == "family_big")
      continue; // about being there, not about what they owned
    tags.push_back(tag);
  }
  std::sort(tags.begin(), tags.end());
  tags.erase(std::unique(tags.begin(), tags.end()), tags.end());
  return tags;
}

bool needsMet(const std::string& needs, const std::vector<std::string>& tags) {
  if (needs.empty() || needs == "-") return true;
  for (const std::string& term : splitOn(needs, '+')) {
    bool any = false;
    for (const std::string& alt : splitOn(term, '|')) {
      bool neg = !alt.empty() && alt[0] == '!';
      std::string tag = neg ? alt.substr(1) : alt;
      if (hasTag(tags, tag) != neg) {
        any = true;
        break;
      }
    }
    if (!any) return false;
  }
  return true;
}

int needsWeight(const std::string& needs) {
  if (needs.empty() || needs == "-") return 0;
  int n = 0;
  for (const std::string& term : splitOn(needs, '+')) {
    if (!term.empty() && term[0] != '!') ++n;
  }
  return n;
}

Result dress(const Data& data, const House& house) {
  // A NaN or out-of-range wear from a caller dresses as the nearest real value.
  House h = house;
  if (!(h.wear >= 0)) h.wear = 0;
  if (h.wear > 100) h.wear = 100;
  Dresser dresser(data, h);
  return dresser.run();
}

std::string toJson(const Result& r, const House& house) {
  std::string j = "{\n";
  j += "  \"credit\": \"A game by Apoth/TP\",\n";
  j += "  \"recipe\": " + quote(house.recipe) + ",\n";
  j += "  \"building\": " + std::to_string(house.buildingId) + ",\n";
  j += "  \"generation\": " + std::to_string(house.generation) + ",\n";
  j += "  \"wear\": " + fmt(house.wear, 1) + ",\n";
  j += "  \"stage\": " + quote(r.stage) + ",\n";
  j += "  \"look\": " + quote(r.look) + ",\n";
  j += "  \"taken\": " + std::to_string(r.taken) + ",\n";
  j += "  \"tags\": [";
  for (size_t i = 0; i < r.tags.size(); ++i) j += (i ? ", " : "") + quote(r.tags[i]);
  j += "],\n  \"params\": {";
  for (size_t i = 0; i < r.params.size(); ++i) j += (i ? ", " : "") + quote(r.params[i].name) + ": " + fmt(r.params[i].value, 3);
  j += "},\n  \"placements\": [\n";
  for (size_t i = 0; i < r.placements.size(); ++i) {
    const Placement& p = r.placements[i];
    j += "    {\"kind\": " + quote(kindName(p.kind)) + ", \"prop\": " + quote(p.prop) + ", \"group\": " + quote(p.group) +
         ", \"room\": " + quote(p.room) + ", \"floor\": " + std::to_string(p.floor);
    if (!p.slot.empty()) j += ", \"slot\": " + quote(p.slot);
    if (!p.rule.empty()) j += ", \"rule\": " + quote(p.rule);
    j += ", \"x\": " + fmt(p.x, 1) + ", \"y\": " + fmt(p.y, 1) + ", \"z\": " + fmt(p.z, 1) + ", \"yaw\": " + fmt(p.yaw, 1);
    if (p.tilt) j += ", \"tilt\": " + std::to_string(p.tilt);
    if (p.covered) j += ", \"covered\": true";
    if (p.echo) j += ", \"echo\": true";
    if (p.hidden) j += ", \"hidden\": true";
    if (p.record >= 0) j += ", \"record\": " + std::to_string(p.record);
    j += ", \"dust\": " + fmt(p.dust, 3) + "}";
    j += (i + 1 < r.placements.size()) ? ",\n" : "\n";
  }
  j += "  ]\n}\n";
  return j;
}

uint64_t resultHash(const Result& r, const House& house) { return mixStr(0, toJson(r, house)); }

} // namespace ihi
