// Animation catalogue parsing. It's History, a game by Apoth/TP.
#include "ItsHistoryAnimation/Catalog.h"

#include <cstdio>
#include <cstdlib>

namespace ihanim {

namespace {

const char* const kStageNames[kStageCount] = {"baby", "toddler", "child", "teen", "young_adult", "adult", "elder"};
const double kStageStart[kStageCount] = {0, 1, 4, 13, 20, 36, 60};

std::vector<std::string> split(const std::string& s, char sep) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : s) {
    if (c == sep) { out.push_back(cur); cur.clear(); }
    else if (c != '\r') cur += c;
  }
  out.push_back(cur);
  return out;
}

// Lines without '\r', a leading UTF-8 BOM stripped. Blank lines become empty
// strings; every loader skips them (the header must be the first line).
std::vector<std::string> lines(const std::string& text) {
  std::vector<std::string> out =
      split(text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? text.substr(3) : text, '\n');
  while (!out.empty() && out.back().empty()) out.pop_back();
  return out;
}

// Splits a CSV line into exactly `n` fields; extra commas go into the last field.
bool fields(const std::string& line, size_t n, std::vector<std::string>& out) {
  std::vector<std::string> raw = split(line, ',');
  if (raw.size() < n) return false;
  out.assign(raw.begin(), raw.begin() + long(n));
  for (size_t i = n; i < raw.size(); ++i) out[n - 1] += "," + raw[i];
  return true;
}

bool parseStages(const std::string& s, StageMask& mask) {
  if (s == "all") { mask = kAllStages; return true; }
  mask = 0;
  for (const std::string& t : split(s, '|')) {
    Stage st;
    if (!parseStage(t, st)) return false;
    mask = StageMask(mask | bit(st));
  }
  return mask != 0;
}

// strtod accepts "inf" and "nan"; catalog numbers must be ordinary values.
bool finiteNum(double v) { return v == v && v < 1e9 && v > -1e9; }

bool fail(std::string& error, const char* file, size_t lineNo, const std::string& why) {
  error = std::string(file) + ":" + std::to_string(lineNo + 1) + ": " + why;
  return false;
}

}  // namespace

const char* toString(Stage s) { return int(s) < kStageCount ? kStageNames[int(s)] : "?"; }

bool parseStage(const std::string& token, Stage& out) {
  for (int i = 0; i < kStageCount; ++i)
    if (token == kStageNames[i]) { out = Stage(i); return true; }
  return false;
}

Stage stageForAge(double ageYears) {
  int s = 0;
  for (int i = 0; i < kStageCount; ++i)
    if (ageYears >= kStageStart[i]) s = i;
  return Stage(s);
}

const char* toString(Layer l) {
  switch (l) {
    case Layer::FullBody: return "full_body";
    case Layer::UpperBody: return "upper_body";
    case Layer::Additive: return "additive";
    case Layer::Face: return "face";
  }
  return "?";
}
const char* toString(Sync s) {
  switch (s) {
    case Sync::Solo: return "solo";
    case Sync::Paired: return "paired";
    case Sync::Group: return "group";
  }
  return "?";
}
const char* toString(Method m) {
  switch (m) {
    case Method::Retarget: return "retarget";
    case Method::Keyframe: return "keyframe";
    case Method::FacePose: return "face_pose";
    case Method::Procedural: return "procedural";
    case Method::Camera: return "camera";
    case Method::Unknown: return "unknown";
  }
  return "?";
}
const char* toString(HeightBand b) {
  switch (b) {
    case HeightBand::Same: return "same";
    case HeightBand::AdultChild: return "adult_child";
    case HeightBand::AdultToddler: return "adult_toddler";
    case HeightBand::AdultElder: return "adult_elder";
    case HeightBand::Count: break;
  }
  return "?";
}

bool Catalog::loadAnimations(const std::string& csv, std::string& error) {
  const char* f = "animations.csv";
  std::vector<std::string> ls = lines(csv);
  if (ls.empty() || ls[0].rfind("id,category,name,stages,loop,priority,layer,sync,duration_s", 0) != 0)
    return fail(error, f, 0, "unexpected header");
  rows_.clear();
  index_.clear();
  std::vector<std::string> v;
  for (size_t i = 1; i < ls.size(); ++i) {
    if (ls[i].empty()) continue;
    if (!fields(ls[i], 10, v)) return fail(error, f, i, "expected 10 fields");
    Row r;
    r.id = v[0]; r.category = v[1]; r.name = v[2];
    if (!parseStages(v[3], r.stages)) return fail(error, f, i, "bad stages '" + v[3] + "'");
    r.loop = v[4] == "yes";
    if (v[5].size() != 2 || v[5][0] != 'P' || v[5][1] < '0' || v[5][1] > '2') return fail(error, f, i, "bad priority");
    r.priority = v[5][1] - '0';
    if (v[6] == "full_body") r.layer = Layer::FullBody;
    else if (v[6] == "upper_body") r.layer = Layer::UpperBody;
    else if (v[6] == "additive") r.layer = Layer::Additive;
    else if (v[6] == "face") r.layer = Layer::Face;
    else return fail(error, f, i, "bad layer");
    if (v[7] == "solo") r.sync = Sync::Solo;
    else if (v[7] == "paired") r.sync = Sync::Paired;
    else if (v[7] == "group") r.sync = Sync::Group;
    else return fail(error, f, i, "bad sync");
    r.durationS = std::strtod(v[8].c_str(), nullptr);
    if (!finiteNum(r.durationS)) return fail(error, f, i, "duration must be a finite number");
    if (!(r.durationS > 0)) r.durationS = 1.0;
    if (index_.count(r.id)) return fail(error, f, i, "duplicate id " + r.id);
    index_[r.id] = rows_.size();
    rows_.push_back(r);
  }
  return true;
}

bool Catalog::loadSources(const std::string& csv, std::string& error) {
  const char* f = "sources.csv";
  std::vector<std::string> ls = lines(csv);
  if (ls.empty() || ls[0] != "id,priority,method,primary,fallback,child_route,status,hint")
    return fail(error, f, 0, "unexpected header");
  std::vector<std::string> v;
  for (size_t i = 1; i < ls.size(); ++i) {
    if (ls[i].empty()) continue;
    if (!fields(ls[i], 8, v)) return fail(error, f, i, "expected 8 fields");
    auto it = index_.find(v[0]);
    if (it == index_.end()) return fail(error, f, i, "unknown row " + v[0]);
    Row& r = rows_[it->second];
    if (r.method != Method::Unknown) return fail(error, f, i, "duplicate source line for " + v[0]);
    if (v[2] == "retarget") r.method = Method::Retarget;
    else if (v[2] == "keyframe") r.method = Method::Keyframe;
    else if (v[2] == "face_pose") r.method = Method::FacePose;
    else if (v[2] == "procedural") r.method = Method::Procedural;
    else if (v[2] == "camera") r.method = Method::Camera;
    else return fail(error, f, i, "bad method " + v[2]);
    r.primary = v[3]; r.fallback = v[4]; r.childRoute = v[5]; r.status = v[6];
  }
  return true;
}

bool Catalog::loadAliases(const std::string& csv, std::string& error) {
  const char* f = "verb_alias.csv";
  std::vector<std::string> ls = lines(csv);
  if (ls.empty() || ls[0] != "verb,stage,needs_cane,row") return fail(error, f, 0, "unexpected header");
  aliases_.clear();
  std::vector<std::string> v;
  for (size_t i = 1; i < ls.size(); ++i) {
    if (ls[i].empty()) continue;
    if (!fields(ls[i], 4, v)) return fail(error, f, i, "expected 4 fields");
    Alias a;
    a.verb = v[0];
    if (!parseStage(v[1], a.stage)) return fail(error, f, i, "bad stage");
    a.needsCane = v[2] == "yes";
    a.row = v[3];
    const Row* r = find(a.row);
    if (!r) return fail(error, f, i, "unknown row " + a.row);
    if (!r->covers(a.stage)) return fail(error, f, i, a.row + " does not cover " + v[1]);
    aliases_.push_back(a);
  }
  return true;
}

bool Catalog::loadMoods(const std::string& csv, std::string& error) {
  const char* f = "mood_map.csv";
  std::vector<std::string> ls = lines(csv);
  if (ls.empty() || ls[0] != "mood,mm_tag,body_additive,face,walk_suffix,idle_suffix")
    return fail(error, f, 0, "unexpected header");
  moods_.clear();
  std::vector<std::string> v;
  for (size_t i = 1; i < ls.size(); ++i) {
    if (ls[i].empty()) continue;
    if (!fields(ls[i], 6, v)) return fail(error, f, i, "expected 6 fields");
    MoodEntry m{v[0], v[1], v[2], v[3], v[4], v[5]};
    if (!m.bodyAdditive.empty() && !find(m.bodyAdditive)) return fail(error, f, i, "unknown row " + m.bodyAdditive);
    if (!m.face.empty() && !find(m.face)) return fail(error, f, i, "unknown row " + m.face);
    moods_.push_back(m);
  }
  if (!mood("neutral")) return fail(error, f, 0, "no 'neutral' mood");
  return true;
}

bool Catalog::loadHeightBands(const std::string& csv, std::string& error) {
  const char* f = "height_bands.csv";
  std::vector<std::string> ls = lines(csv);
  if (ls.empty() || ls[0] != "row,bands") return fail(error, f, 0, "unexpected header");
  std::vector<std::string> v;
  for (size_t i = 1; i < ls.size(); ++i) {
    if (ls[i].empty()) continue;
    if (!fields(ls[i], 2, v)) return fail(error, f, i, "expected 2 fields");
    auto it = index_.find(v[0]);
    if (it == index_.end()) return fail(error, f, i, "unknown row " + v[0]);
    uint8_t m = 0;
    for (const std::string& t : split(v[1], '|')) {
      bool found = false;
      for (int b = 0; b < int(HeightBand::Count); ++b)
        if (t == toString(HeightBand(b))) { m = uint8_t(m | bandBit(HeightBand(b))); found = true; }
      if (!found) return fail(error, f, i, "bad band " + t);
    }
    rows_[it->second].bands = m;
  }
  return true;
}

bool Catalog::loadGait(const std::string& csv, std::string& error) {
  const char* f = "gait.csv";
  std::vector<std::string> ls = lines(csv);
  if (ls.empty() || ls[0] != "stage,walk_mps,jog_mps,run_mps") return fail(error, f, 0, "unexpected header");
  std::vector<std::string> v;
  bool seen[kStageCount] = {};
  for (size_t i = 1; i < ls.size(); ++i) {
    if (ls[i].empty()) continue;
    if (!fields(ls[i], 4, v)) return fail(error, f, i, "expected 4 fields");
    Stage s;
    if (!parseStage(v[0], s)) return fail(error, f, i, "bad stage");
    Gait g;
    g.walk = std::strtod(v[1].c_str(), nullptr);
    g.jog = std::strtod(v[2].c_str(), nullptr);
    g.run = std::strtod(v[3].c_str(), nullptr);
    if (!finiteNum(g.walk) || !finiteNum(g.jog) || !finiteNum(g.run))
      return fail(error, f, i, "speeds must be finite numbers");
    if (!(g.walk > 0)) return fail(error, f, i, "walk speed must be > 0");
    if (g.jog < 0 || g.run < 0) return fail(error, f, i, "speeds must be >= 0");
    if (seen[int(s)]) return fail(error, f, i, "duplicate stage " + v[0]);
    seen[int(s)] = true;
    gait_[int(s)] = g;
  }
  for (int s = 0; s < kStageCount; ++s)
    if (!seen[s]) return fail(error, f, 0, std::string("no line for stage ") + toString(Stage(s)));
  return true;
}

bool Catalog::loadRepo(const std::string& root, std::string& error) {
  struct Step { const char* path; bool (Catalog::*fn)(const std::string&, std::string&); };
  const Step steps[] = {
      {"/Data/Characters/animations.csv", &Catalog::loadAnimations},
      {"/Data/Animation/sources.csv", &Catalog::loadSources},
      {"/Data/Animation/verb_alias.csv", &Catalog::loadAliases},
      {"/Data/Animation/mood_map.csv", &Catalog::loadMoods},
      {"/Data/Animation/height_bands.csv", &Catalog::loadHeightBands},
      {"/Data/Animation/gait.csv", &Catalog::loadGait},
  };
  for (const Step& s : steps) {
    std::string text;
    if (!loadFile(root + s.path, text)) { error = "cannot read " + root + s.path; return false; }
    if (!(this->*s.fn)(text, error)) return false;
  }
  return true;
}

const Row* Catalog::find(const std::string& id) const {
  auto it = index_.find(id);
  return it == index_.end() ? nullptr : &rows_[it->second];
}

const MoodEntry* Catalog::mood(const std::string& name) const {
  for (const MoodEntry& m : moods_)
    if (m.mood == name) return &m;
  return nullptr;
}

std::vector<std::string> Catalog::rowsWithoutSource() const {
  std::vector<std::string> out;
  for (const Row& r : rows_)
    if (r.method == Method::Unknown) out.push_back(r.id);
  return out;
}

bool loadFile(const std::string& path, std::string& out) {
  std::FILE* fp = std::fopen(path.c_str(), "rb");
  if (!fp) return false;
  out.clear();
  char buf[4096];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, fp)) > 0) out.append(buf, n);
  std::fclose(fp);
  return true;
}

}  // namespace ihanim
