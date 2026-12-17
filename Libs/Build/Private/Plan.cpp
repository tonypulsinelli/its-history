#include "ItsHistoryBuild/Plan.h"

#include "Text.h"

namespace ihb {

const char* goneName(Gone g) {
  switch (g) {
    case Gone::Demolished: return "Demolished";
    case Gone::Replaced: return "Replaced";
    case Gone::Ruined: return "Ruined";
  }
  return "?";
}

int Plan::indexOf(uint32_t uid) const {
  for (size_t i = 0; i < pieces.size(); ++i)
    if (pieces[i].uid == uid) return int(i);
  return -1;
}

namespace {
const char* sideName(Side s) {
  switch (s) {
    case Side::N: return "N";
    case Side::E: return "E";
    case Side::S: return "S";
    case Side::W: return "W";
    default: return "-";
  }
}
bool sideFrom(const std::string& s, Side& out) {
  if (s == "N") out = Side::N;
  else if (s == "E") out = Side::E;
  else if (s == "S") out = Side::S;
  else if (s == "W") out = Side::W;
  else if (s == "-") out = Side::None;
  else return false;
  return true;
}
const char* lotKindName(LotKind k) {
  return k == LotKind::Shop ? "shop" : k == LotKind::Civic ? "civic" : "house";
}
std::string num(long long v) { return std::to_string(v); }
} // namespace

std::string save(const Plan& plan) {
  std::string out = "ihb-plan 1\n";
  out += "lot " + num(plan.lot.width) + " " + num(plan.lot.depth) + " " + lotKindName(plan.lot.kind) + " " +
         num(plan.lot.dropCm) + "\n";
  out += "next " + num(plan.nextUid) + "\n";
  for (const Piece& p : plan.pieces) {
    out += "piece " + num(p.uid) + " " + escapeToken(p.def) + " " + num(p.x) + " " + num(p.y) + " " +
           num(p.floor) + " " + sideName(p.side) + " " + num(p.rot) + " " + num(p.condition10) + " " +
           num(p.builder) + " " + num(p.soul) + " " + num(p.builtOn) + " " + num(p.readyOn) + " " +
           num(p.renovator) + " " + (p.remnant ? "1" : "0") + " " + escapeToken(p.mark) + "\n";
  }
  for (const Removed& r : plan.removed) {
    out += "gone " + num(r.uid) + " " + escapeToken(r.def) + " " + num(r.builder) + " " + num(r.soul) + " " +
           num(r.by) + " " + num(r.on) + " " + goneName(r.how) + " " + escapeToken(r.mark) + "\n";
  }
  out += "end\n";
  return out;
}

bool load(const std::string& text, Plan& out, std::string& error) {
  Plan p;
  size_t pos = 0;
  int line = 0;
  bool header = false, ended = false, sawLot = false;
  while (pos < text.size() && !ended) {
    size_t e = text.find('\n', pos);
    if (e == std::string::npos) e = text.size();
    std::string l = text.substr(pos, e - pos);
    if (!l.empty() && l.back() == '\r') l.pop_back();
    pos = e + 1;
    ++line;
    if (l.empty()) continue;
    const std::vector<std::string> w = splitWords(l);
    const std::string at = "line " + num(line) + ": ";
    long long v[13] = {};
    auto ints = [&](size_t from, size_t count) {
      for (size_t i = 0; i < count; ++i)
        if (from + i >= w.size() || !parseInt64(w[from + i], v[i])) return false;
      return true;
    };
    if (!header) {
      if (l != "ihb-plan 1") { error = at + "not a version 1 plan"; return false; }
      header = true;
    } else if (w[0] == "lot" && w.size() == 5 && ints(1, 2) && !sawLot) {
      sawLot = true;
      if (v[0] < 0 || v[0] > 1000 || v[1] < 0 || v[1] > 1000) { error = at + "lot too big"; return false; }
      p.lot.width = int(v[0]);
      p.lot.depth = int(v[1]);
      long long drop = 0;
      if (!parseInt64(w[4], drop)) { error = at + "bad lot drop"; return false; }
      p.lot.dropCm = int(drop);
      if (w[3] == "house") p.lot.kind = LotKind::House;
      else if (w[3] == "shop") p.lot.kind = LotKind::Shop;
      else if (w[3] == "civic") p.lot.kind = LotKind::Civic;
      else { error = at + "bad lot kind"; return false; }
    } else if (w[0] == "next" && w.size() == 2 && ints(1, 1)) {
      p.nextUid = uint32_t(v[0]);
    } else if (w[0] == "piece" && w.size() == 16) {
      Piece q;
      q.def = unescapeToken(w[2]);
      if (!ints(1, 1)) { error = at + "bad uid"; return false; }
      q.uid = uint32_t(v[0]);
      if (!ints(3, 3)) { error = at + "bad cell"; return false; }
      if (v[0] < -100000 || v[0] > 100000 || v[1] < -100000 || v[1] > 100000 || v[2] < -10 || v[2] > 10) {
        error = at + "cell out of range";
        return false;
      }
      q.x = int(v[0]); q.y = int(v[1]); q.floor = int(v[2]);
      if (!sideFrom(w[6], q.side)) { error = at + "bad side"; return false; }
      if (!ints(7, 8)) { error = at + "bad numbers"; return false; }
      if (v[0] < 0 || v[0] > 3 || v[1] < 0 || v[1] > 1000) { error = at + "bad rot or condition"; return false; }
      q.rot = int(v[0]); q.condition10 = int(v[1]); q.builder = v[2]; q.soul = v[3];
      q.builtOn = v[4]; q.readyOn = v[5]; q.renovator = v[6]; q.remnant = v[7] != 0;
      q.mark = unescapeToken(w[15]);
      p.pieces.push_back(q);
    } else if (w[0] == "gone" && w.size() == 9) {
      Removed r;
      if (!ints(1, 1)) { error = at + "bad uid"; return false; }
      r.uid = uint32_t(v[0]);
      r.def = unescapeToken(w[2]);
      if (!ints(3, 4)) { error = at + "bad numbers"; return false; }
      r.builder = v[0]; r.soul = v[1]; r.by = v[2]; r.on = v[3];
      if (w[7] == "Demolished") r.how = Gone::Demolished;
      else if (w[7] == "Replaced") r.how = Gone::Replaced;
      else if (w[7] == "Ruined") r.how = Gone::Ruined;
      else { error = at + "bad fate"; return false; }
      r.mark = unescapeToken(w[8]);
      p.removed.push_back(r);
    } else if (w[0] == "end" && w.size() == 1) {
      ended = true;
    } else {
      error = at + "unreadable line";
      return false;
    }
  }
  if (!ended) { error = "plan has no end line"; return false; }
  if (!sawLot) { error = "plan has no lot line"; return false; }
  if (p.nextUid == 0) { error = "next uid must be at least 1"; return false; } // QA-LF-BLD-1
  for (const Removed& r : p.removed)
    if (r.uid >= p.nextUid) { error = "removed uid out of range"; return false; }
  for (size_t i = 0; i < p.pieces.size(); ++i) {
    if (p.pieces[i].uid == 0 || p.pieces[i].uid >= p.nextUid) { error = "piece uid out of range"; return false; }
    for (size_t j = 0; j < i; ++j)
      if (p.pieces[j].uid == p.pieces[i].uid) { error = "duplicate piece uid"; return false; }
  }
  out = p;
  return true;
}

Lot lotFromParcel(double frontageCm, double depthCm, double slopeCm, const std::string& zoning) {
  Lot l;
  l.width = frontageCm > 0 ? int(frontageCm / 300.0) : 0;
  l.depth = depthCm > 0 ? int(depthCm / 300.0) : 0;
  const double drop = slopeCm < 0 ? -slopeCm : slopeCm;
  l.dropCm = int(drop + 0.5);
  l.kind = zoning == "shop" ? LotKind::Shop : zoning == "civic" ? LotKind::Civic : LotKind::House;
  return l;
}

uint64_t planHash(const Plan& plan) {
  const std::string s = save(plan);
  uint64_t h = 1469598103934665603ULL; // FNV-1a
  for (unsigned char c : s) { h ^= c; h *= 1099511628211ULL; }
  return h;
}

const char* wearStage(int condition10) {
  const int wear10 = 1000 - condition10; // tenths of wear
  if (wear10 < 50) return "new";
  if (wear10 < 200) return "kept";
  if (wear10 < 400) return "worn";
  if (wear10 < 600) return "shabby";
  if (wear10 < 800) return "derelict";
  if (wear10 < 950) return "ruin";
  return "empty_lot";
}

} // namespace ihb
