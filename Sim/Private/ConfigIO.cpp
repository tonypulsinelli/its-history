// Config <-> JSON. A tiny self-contained JSON reader/writer (no exceptions,
// no dependencies) plus one field list shared by both directions, so adding a
// tunable means adding one line in visitConfig().
#include "ItsHistory/Config.h"

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <set>
#include <sstream>
#include <utility>

namespace ih {
namespace {

struct JVal {
  enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
  bool b = false;
  double num = 0;
  std::string str;
  std::vector<JVal> arr;
  std::vector<std::pair<std::string, JVal>> obj;
  const JVal* get(const std::string& k) const {
    for (const auto& kv : obj)
      if (kv.first == k) return &kv.second;
    return nullptr;
  }
};

class Parser {
public:
  explicit Parser(const std::string& s) : s_(s) {}
  bool parse(JVal& out, std::string& err) {
    ws();
    if (!value(out)) {
      err = "JSON parse error at offset " + std::to_string(pos_) + ": " + err_;
      return false;
    }
    ws();
    if (pos_ != s_.size()) {
      err = "trailing characters at offset " + std::to_string(pos_);
      return false;
    }
    return true;
  }

private:
  void ws() {
    while (pos_ < s_.size()) {
      const char c = s_[pos_];
      if (c == ' ' || c == '\n' || c == '\r' || c == '\t') ++pos_;
      else if (c == '/' && pos_ + 1 < s_.size() && s_[pos_ + 1] == '/') { // allow // comments
        while (pos_ < s_.size() && s_[pos_] != '\n') ++pos_;
      } else break;
    }
  }
  bool fail(const char* m) { err_ = m; return false; }
  bool lit(const char* w) {
    size_t n = 0;
    while (w[n]) ++n;
    if (s_.compare(pos_, n, w) != 0) return false;
    pos_ += n;
    return true;
  }
  bool str(std::string& out) {
    if (s_[pos_] != '"') return fail("expected string");
    ++pos_;
    while (pos_ < s_.size() && s_[pos_] != '"') {
      char c = s_[pos_++];
      if (c == '\\' && pos_ < s_.size()) {
        const char e = s_[pos_++];
        switch (e) {
          case 'n': c = '\n'; break;
          case 't': c = '\t'; break;
          case 'u': pos_ += 4; c = '?'; break;
          default: c = e;
        }
      }
      out += c;
    }
    if (pos_ >= s_.size()) return fail("unterminated string");
    ++pos_;
    return true;
  }
  bool value(JVal& v) {
    if (pos_ >= s_.size()) return fail("unexpected end");
    const char c = s_[pos_];
    if (c == '{') {
      v.type = JVal::Obj;
      ++pos_;
      ws();
      if (s_[pos_] == '}') { ++pos_; return true; }
      for (;;) {
        ws();
        std::string k;
        if (!str(k)) return false;
        ws();
        if (s_[pos_] != ':') return fail("expected ':'");
        ++pos_;
        ws();
        JVal child;
        if (!value(child)) return false;
        v.obj.emplace_back(k, std::move(child));
        ws();
        if (s_[pos_] == ',') { ++pos_; continue; }
        if (s_[pos_] == '}') { ++pos_; return true; }
        return fail("expected ',' or '}'");
      }
    }
    if (c == '[') {
      v.type = JVal::Arr;
      ++pos_;
      ws();
      if (s_[pos_] == ']') { ++pos_; return true; }
      for (;;) {
        ws();
        JVal child;
        if (!value(child)) return false;
        v.arr.push_back(std::move(child));
        ws();
        if (s_[pos_] == ',') { ++pos_; continue; }
        if (s_[pos_] == ']') { ++pos_; return true; }
        return fail("expected ',' or ']'");
      }
    }
    if (c == '"') { v.type = JVal::Str; return str(v.str); }
    if (lit("true")) { v.type = JVal::Bool; v.b = true; return true; }
    if (lit("false")) { v.type = JVal::Bool; v.b = false; return true; }
    if (lit("null")) { v.type = JVal::Null; return true; }
    char* end = nullptr;
    const double d = std::strtod(s_.c_str() + pos_, &end);
    if (end == s_.c_str() + pos_) return fail("unexpected character");
    pos_ = size_t(end - s_.c_str());
    v.type = JVal::Num;
    v.num = d;
    return true;
  }
  const std::string& s_;
  size_t pos_ = 0;
  std::string err_;
};

// ---------------------------------------------------------------- reader
class Reader {
public:
  explicit Reader(const JVal& root) { frames_.push_back({&root, {}, ""}); }
  std::string error;

  void f(const char* k, double& v) { if (auto* j = take(k, JVal::Num)) v = j->num; }
  void f(const char* k, int& v) { if (auto* j = take(k, JVal::Num)) v = int(j->num); }
  void f(const char* k, bool& v) { if (auto* j = take(k, JVal::Bool)) v = j->b; }
  void f(const char* k, std::string& v) { if (auto* j = take(k, JVal::Str)) v = j->str; }
  void f(const char* k, std::vector<std::string>& v) {
    if (auto* j = take(k, JVal::Arr)) {
      v.clear();
      for (const auto& e : j->arr) {
        if (e.type != JVal::Str) { fail(std::string(k) + ": expected strings"); return; }
        v.push_back(e.str);
      }
    }
  }
  void obj(const char* k, const std::function<void()>& body) {
    const JVal* j = take(k, JVal::Obj);
    if (!j) return;
    frames_.push_back({j, {}, path() + k + "."});
    body();
    finish();
  }
  template <class T> void arr(const char* k, std::vector<T>& v, const std::function<void(T&)>& body) {
    const JVal* j = take(k, JVal::Arr);
    if (!j) return;
    v.clear();
    for (const auto& e : j->arr) {
      if (e.type != JVal::Obj) { fail(std::string(k) + ": expected objects"); return; }
      T item{};
      frames_.push_back({&e, {}, path() + k + "[]."});
      body(item);
      finish();
      v.push_back(item);
    }
  }
  void finishRoot() { finish(); }

private:
  struct Frame { const JVal* v; std::set<std::string> used; std::string path; };
  std::string path() const { return frames_.back().path; }
  void fail(const std::string& m) { if (error.empty()) error = m; }
  const JVal* take(const char* k, JVal::Type t) {
    Frame& fr = frames_.back();
    const JVal* j = fr.v->get(k);
    if (!j) return nullptr;
    fr.used.insert(k);
    if (j->type != t) { fail(fr.path + k + ": wrong type"); return nullptr; }
    return j;
  }
  void finish() {
    const Frame& fr = frames_.back();
    for (const auto& kv : fr.v->obj)
      if (!fr.used.count(kv.first)) fail("unknown config key: " + fr.path + kv.first);
    frames_.pop_back();
  }
  std::vector<Frame> frames_;
};

// ---------------------------------------------------------------- writer
class Writer {
public:
  std::ostringstream out;
  Writer() { out << "{"; }

  void f(const char* k, double v) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.10g", v);
    key(k);
    out << buf;
  }
  void f(const char* k, int v) { key(k); out << v; }
  void f(const char* k, bool v) { key(k); out << (v ? "true" : "false"); }
  void f(const char* k, const std::string& v) { key(k); quote(v); }
  void f(const char* k, const std::vector<std::string>& v) {
    key(k);
    out << "[";
    for (size_t i = 0; i < v.size(); ++i) {
      if (i) out << ", ";
      quote(v[i]);
    }
    out << "]";
  }
  void obj(const char* k, const std::function<void()>& body) {
    key(k);
    open('{');
    body();
    close('}');
  }
  template <class T> void arr(const char* k, std::vector<T>& v, const std::function<void(T&)>& body) {
    key(k);
    out << "[";
    ++depth_;
    for (size_t i = 0; i < v.size(); ++i) {
      out << (i ? ",\n" : "\n") << std::string(size_t(depth_) * 2, ' ');
      first_ = true;
      out << "{";
      ++depth_;
      body(v[i]);
      --depth_;
      out << "\n" << std::string(size_t(depth_) * 2, ' ') << "}";
    }
    --depth_;
    out << "\n" << std::string(size_t(depth_) * 2, ' ') << "]";
    first_ = false;
  }
  std::string finish() { out << "\n}\n"; return out.str(); }

private:
  void key(const char* k) {
    out << (first_ ? "\n" : ",\n") << std::string(size_t(depth_) * 2, ' ');
    first_ = false;
    quote(k);
    out << ": ";
  }
  void open(char c) { out << c; ++depth_; first_ = true; }
  void close(char c) { --depth_; out << "\n" << std::string(size_t(depth_) * 2, ' ') << c; first_ = false; }
  void quote(const std::string& s) {
    out << '"';
    for (char c : s) {
      if (c == '"' || c == '\\') out << '\\';
      if (c == '\n') { out << "\\n"; continue; }
      out << c;
    }
    out << '"';
  }
  int depth_ = 1;
  bool first_ = true;
};

// ---------------------------------------------------------------- fields
template <class V> void visitConfig(V& v, SimConfig& c) {
  v.obj("town", [&] {
    auto& t = c.town;
    v.f("startYear", t.startYear);
    v.f("yearPrefix", t.yearPrefix);
    v.f("initialHouseholds", t.initialHouseholds);
    v.f("houses", t.houses);
    v.f("maxHouses", t.maxHouses);
    v.f("schoolMinChildren", t.schoolMinChildren);
    v.template arr<WorkplaceDef>("workplaces", t.workplaces, [&](WorkplaceDef& d) {
      v.f("name", d.name);
      v.f("jobSlots", d.jobSlots);
      v.f("wageMultiplier", d.wageMultiplier);
      v.f("minEducation", d.minEducation);
      v.f("minPopulationToOpen", d.minPopulationToOpen);
    });
  });
  v.obj("population", [&] {
    auto& p = c.population;
    v.f("adultAge", p.adultAge);
    v.f("elderAge", p.elderAge);
    v.f("schoolStartAge", p.schoolStartAge);
    v.f("schoolEndAge", p.schoolEndAge);
    v.f("retireAge", p.retireAge);
    v.f("maxAge", p.maxAge);
    v.f("mortalityBase", p.mortalityBase);
    v.f("gompertzA", p.gompertzA);
    v.f("gompertzB", p.gompertzB);
    v.f("infantMortality", p.infantMortality);
    v.f("maternalMortality", p.maternalMortality);
    v.f("illnessMortalityFearScale", p.illnessMortalityFearScale);
    v.f("immigrationFamiliesPerYear", p.immigrationFamiliesPerYear);
    v.f("immigrationMinPopulation", p.immigrationMinPopulation);
    v.f("immigrationFullPopulation", p.immigrationFullPopulation);
    v.f("emigrationHomelessPerYear", p.emigrationHomelessPerYear);
    v.f("emigrationFearPerYear", p.emigrationFearPerYear);
    v.f("emigrationPovertyPerYear", p.emigrationPovertyPerYear);
  });
  v.obj("social", [&] {
    auto& s = c.social;
    v.f("interactionsPerWeek", s.interactionsPerWeek);
    v.f("householdWeight", s.householdWeight);
    v.f("peerWeight", s.peerWeight);
    v.f("neighborWeight", s.neighborWeight);
    v.f("romanceSeekWeight", s.romanceSeekWeight);
    v.f("affinityStep", s.affinityStep);
    v.f("familiarityStep", s.familiarityStep);
    v.f("compatibilityScale", s.compatibilityScale);
    v.f("argumentBaseChance", s.argumentBaseChance);
    v.f("enemyThreshold", s.enemyThreshold);
    v.f("friendThreshold", s.friendThreshold);
    v.f("opinionDecayPerYear", s.opinionDecayPerYear);
  });
  v.obj("romance", [&] {
    auto& r = c.romance;
    v.f("minAge", r.minAge);
    v.f("maxAgeGapYears", r.maxAgeGapYears);
    v.f("attractionMinAffinity", r.attractionMinAffinity);
    v.f("romanceStep", r.romanceStep);
    v.f("courtingThreshold", r.courtingThreshold);
    v.f("bondThreshold", r.bondThreshold);
    v.f("weddingChancePerYear", r.weddingChancePerYear);
    v.f("breakupAffinity", r.breakupAffinity);
    v.f("breakupChancePerYear", r.breakupChancePerYear);
    v.f("fertileMinAge", r.fertileMinAge);
    v.f("fertileMaxAge", r.fertileMaxAge);
    v.f("conceptionChancePerWeek", r.conceptionChancePerWeek);
    v.f("crowdedConceptionMultiplier", r.crowdedConceptionMultiplier);
    v.f("pregnancyDays", r.pregnancyDays);
    v.f("baseDesiredChildren", r.baseDesiredChildren);
    v.f("traitInheritanceNoise", r.traitInheritanceNoise);
  });
  v.obj("economy", [&] {
    auto& e = c.economy;
    v.f("baseWagePerWeek", e.baseWagePerWeek);
    v.f("livingCostPerMemberPerWeek", e.livingCostPerMemberPerWeek);
    v.f("taxRate", e.taxRate);
    v.f("houseRepairCostPerPoint", e.houseRepairCostPerPoint);
    v.f("publicRepairCostPerPoint", e.publicRepairCostPerPoint);
    v.f("newHouseCost", e.newHouseCost);
    v.f("rebuildHouseCost", e.rebuildHouseCost);
    v.f("schoolEducationPerWeek", e.schoolEducationPerWeek);
    v.f("startingWealthPerHousehold", e.startingWealthPerHousehold);
    v.f("startingTreasury", e.startingTreasury);
  });
  v.obj("buildings", [&] {
    auto& b = c.buildings;
    v.f("decayOccupiedPerWeek", b.decayOccupiedPerWeek);
    v.f("decayEmptyPerWeek", b.decayEmptyPerWeek);
    v.f("repairPerWeek", b.repairPerWeek);
    v.f("maintainTarget", b.maintainTarget);
    v.f("ruinBelow", b.ruinBelow);
    v.f("emptyLotBelow", b.emptyLotBelow);
  });
  v.obj("knowledge", [&] {
    auto& k = c.knowledge;
    v.f("gossipChance", k.gossipChance);
    v.f("gossipMinSignificance", k.gossipMinSignificance);
    v.f("witnessHouseholdShare", k.witnessHouseholdShare);
    v.f("memoryMinFamiliarity", k.memoryMinFamiliarity);
    v.f("memoryFadePerYear", k.memoryFadePerYear);
    v.f("strongEventFadeResist", k.strongEventFadeResist);
    v.f("storyChancePerYear", k.storyChancePerYear);
    v.f("storyRetention", k.storyRetention);
    v.f("storyWarp", k.storyWarp);
    v.f("storyMinStrength", k.storyMinStrength);
    v.f("maxMemoriesPerPerson", k.maxMemoriesPerPerson);
    v.f("recordLegibleBelowCondition", k.recordLegibleBelowCondition);
    v.f("slipWitnessSuspicion", k.slipWitnessSuspicion);
    v.f("scandalOpinionHit", k.scandalOpinionHit);
    v.f("insultOpinionHit", k.insultOpinionHit);
  });
  v.obj("legacy", [&] {
    auto& l = c.legacy;
    v.f("headstoneBaseChance", l.headstoneBaseChance);
    v.f("headstonePerMourner", l.headstonePerMourner);
    v.f("headstoneWealthBonus", l.headstoneWealthBonus);
    v.f("hatedThreshold", l.hatedThreshold);
    v.f("defaceChanceIfHated", l.defaceChanceIfHated);
    v.f("headstoneDecayPerYear", l.headstoneDecayPerYear);
    v.f("archiveRecordDecayPerYear", l.archiveRecordDecayPerYear);
    v.f("houseRecordDecayPerYear", l.houseRecordDecayPerYear);
    v.f("newOccupantDiscardChance", l.newOccupantDiscardChance);
    v.f("maxNewspaperItemsPerYear", l.maxNewspaperItemsPerYear);
    v.f("newspaperWorkplace", l.newspaperWorkplace);
  });
  v.obj("reincarnation", [&] {
    auto& r = c.reincarnation;
    v.template arr<GapBucket>("gapBuckets", r.gapBuckets, [&](GapBucket& g) {
      v.f("minYears", g.minYears);
      v.f("maxYears", g.maxYears);
      v.f("weight", g.weight);
    });
    v.f("minGapYears", r.minGapYears);
    v.f("maxGapYears", r.maxGapYears);
    v.f("unfinishedThreadPull", r.unfinishedThreadPull);
    v.f("weightDescendant", r.weightDescendant);
    v.f("weightRemembersYou", r.weightRemembersYou);
    v.f("birthWindowYears", r.birthWindowYears);
    v.template arr<CausalRuleDef>("causalRules", r.causalRules, [&](CausalRuleDef& d) {
      v.f("id", d.id);
      v.f("achievement", d.achievement);
      v.f("enabled", d.enabled);
      v.f("relation", d.relation);
      v.f("deceasedSex", d.deceasedSex);
      v.f("minDaysBeforeBirth", d.minDaysBeforeBirth);
      v.f("maxDaysBeforeBirth", d.maxDaysBeforeBirth);
      v.f("excludedCauses", d.excludedCauses);
      v.f("excludeSuicide", d.excludeSuicide);
      v.f("requiredDeathKind", d.requiredDeathKind);
    });
  });
  v.obj("culture", [&] {
    auto& u = c.culture;
    v.f("baseline", u.baseline);
    v.f("driftToBaselinePerYear", u.driftToBaselinePerYear);
    v.f("maxChangePerYear", u.maxChangePerYear);
    v.f("romancePerWedding", u.romancePerWedding);
    v.f("romancePerFailedBond", u.romancePerFailedBond);
    v.f("fearPerSabotage", u.fearPerSabotage);
    v.f("fearPerFeud", u.fearPerFeud);
    v.f("prosperityFromEmployment", u.prosperityFromEmployment);
    v.f("memoryPerRecord", u.memoryPerRecord);
    v.f("trustPerFriendship", u.trustPerFriendship);
  });
  v.obj("achievements", [&] {
    auto& a = c.achievements;
    v.f("extinctionMinPlayerShare", a.extinctionMinPlayerShare);
    v.f("extinctionWindowYears", a.extinctionWindowYears);
    v.f("extinctionEpilogueYears", a.extinctionEpilogueYears);
    v.f("extinctionMinFailedBonds", a.extinctionMinFailedBonds);
    v.f("dynastyShare", a.dynastyShare);
    v.f("legendHops", a.legendHops);
    v.f("ghostTownPopulation", a.ghostTownPopulation);
    v.f("ordinaryLifeAge", a.ordinaryLifeAge);
  });
  v.obj("names", [&] {
    v.f("female", c.names.female);
    v.f("male", c.names.male);
    v.f("family", c.names.family);
  });
  v.obj("player", [&] {
    auto& p = c.player;
    v.f("actionsPerWeek", p.actionsPerWeek);
    v.f("sabotageRomanceHit", p.sabotageRomanceHit);
    v.f("sabotageAffinityHit", p.sabotageAffinityHit);
    v.f("sabotageCaughtBase", p.sabotageCaughtBase);
    v.f("sabotageBreakupChance", p.sabotageBreakupChance);
    v.f("sabotageRepeatResistance", p.sabotageRepeatResistance);
  });
  v.obj("health", [&] {
    auto& h = c.health;
    v.f("frailtyEffect", h.frailtyEffect);
    v.f("medicineEffect", h.medicineEffect);
    v.f("npcMedicineBase", h.npcMedicineBase);
    v.f("npcMedicineScale", h.npcMedicineScale);
    v.f("noClinicMedicineFactor", h.noClinicMedicineFactor);
    v.f("playerMedicineDays", h.playerMedicineDays);
    v.f("accidentPerYear", h.accidentPerYear);
    v.f("accidentCausedByOtherShare", h.accidentCausedByOtherShare);
    v.f("violenceThreshold", h.violenceThreshold);
    v.f("violencePerEnemyPerYear", h.violencePerEnemyPerYear);
    v.f("killingOpinionHit", h.killingOpinionHit);
    v.f("playerRiskDeathChance", h.playerRiskDeathChance);
    v.f("clinicWorkplace", h.clinicWorkplace);
  });
  v.obj("rebirthChoice", [&] {
    auto& r = c.rebirthChoice;
    v.f("enabled", r.enabled);
    v.f("omensPerLife", r.omensPerLife);
    v.f("choices", r.choices);
    v.template arr<OmenDef>("omenPool", r.omenPool, [&](OmenDef& d) {
      v.f("id", d.id);
      v.f("kind", d.kind);
      v.f("param", d.param);
      v.f("text", d.text);
    });
  });
  v.obj("pacing", [&] {
    auto& p = c.pacing;
    v.f("referenceLifeYears", p.referenceLifeYears);
    v.f("defaultPreset", p.defaultPreset);
    v.template arr<PacePreset>("presets", p.presets, [&](PacePreset& d) {
      v.f("name", d.name);
      v.f("realHoursPerLife", d.realHoursPerLife);
    });
  });
}

} // namespace

double realSecondsPerSimDay(const SimConfig& cfg, const std::string& preset) {
  const auto& pc = cfg.pacing;
  double hours = 18.0;
  bool found = false;
  for (const auto& p : pc.presets)
    if (p.name == preset) { hours = p.realHoursPerLife; found = true; }
  if (!found)
    for (const auto& p : pc.presets)
      if (p.name == pc.defaultPreset) hours = p.realHoursPerLife;
  return hours * 3600.0 / (pc.referenceLifeYears * kDaysPerYear);
}

bool applyConfigJson(const std::string& json, SimConfig& cfg, std::string& error) {
  JVal root;
  Parser parser(json);
  if (!parser.parse(root, error)) return false;
  if (root.type != JVal::Obj) {
    error = "config root must be an object";
    return false;
  }
  SimConfig copy = cfg;
  Reader r(root);
  visitConfig(r, copy);
  r.finishRoot();
  if (!r.error.empty()) {
    error = r.error;
    return false;
  }
  cfg = copy;
  return true;
}

std::string configToJson(const SimConfig& cfg) {
  SimConfig copy = cfg;
  Writer w;
  visitConfig(w, copy);
  return w.finish();
}

} // namespace ih
