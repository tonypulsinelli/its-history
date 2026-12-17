// Config <-> JSON. A tiny self-contained JSON reader/writer (no exceptions,
// no dependencies) plus one field list shared by both directions, so adding a
// tunable means adding one line in visitConfig().
#include "ItsHistory/Config.h"
#include "Json.h"
#include "SaveIO.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <set>
#include <sstream>
#include <utility>

namespace ih {
namespace {

using json::JVal;
using json::Parser;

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
    v.f("houseAddresses", t.houseAddresses);
    v.f("newHouseAddresses", t.newHouseAddresses);
    v.f("schoolMinChildren", t.schoolMinChildren);
    v.template arr<WorkplaceDef>("workplaces", t.workplaces, [&](WorkplaceDef& d) {
      v.f("name", d.name);
      v.f("jobSlots", d.jobSlots);
      v.f("wageMultiplier", d.wageMultiplier);
      v.f("minEducation", d.minEducation);
      v.f("minPopulationToOpen", d.minPopulationToOpen);
    });
    v.template arr<LandmarkDef>("landmarks", t.landmarks, [&](LandmarkDef& d) {
      v.f("name", d.name);
      v.f("minPopulationToOpen", d.minPopulationToOpen);
      v.f("natural", d.natural);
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
    v.f("keepToSelfFadePerWeek", s.keepToSelfFadePerWeek);
    v.f("keepToSelfCastChance", s.keepToSelfCastChance);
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
    v.f("weddingDelayWeeks", r.weddingDelayWeeks);
    v.f("breakupAffinity", r.breakupAffinity);
    v.f("breakupChancePerYear", r.breakupChancePerYear);
    v.f("fertileMinAge", r.fertileMinAge);
    v.f("fertileMaxAge", r.fertileMaxAge);
    v.f("conceptionChancePerWeek", r.conceptionChancePerWeek);
    v.f("crowdedConceptionMultiplier", r.crowdedConceptionMultiplier);
    v.f("pregnancyDays", r.pregnancyDays);
    v.f("baseDesiredChildren", r.baseDesiredChildren);
    v.f("partnerYieldExtraChildren", r.partnerYieldExtraChildren);
    v.f("partnerYieldMaxChildren", r.partnerYieldMaxChildren);
    v.f("partnerYieldMinAffinity", r.partnerYieldMinAffinity);
    v.f("traitInheritanceNoise", r.traitInheritanceNoise);
    v.f("sameSexOnlyShare", r.sameSexOnlyShare);
    v.f("bothSexesShare", r.bothSexesShare);
    v.f("adoptAfterYearsTogetherNoChildren", r.adoptAfterYearsTogetherNoChildren);
    v.f("adoptMaxAge", r.adoptMaxAge);
    v.f("adoptChancePerYear", r.adoptChancePerYear);
    v.f("adoptInfantFromAwayChance", r.adoptInfantFromAwayChance);
    v.f("adoptMaxChildren", r.adoptMaxChildren);
    v.f("adoptionCost", r.adoptionCost);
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
    v.f("defaultLotPrice", e.defaultLotPrice);
    v.f("rebuildLandmarkCost", e.rebuildLandmarkCost);
    v.f("startBusinessCost", e.startBusinessCost);
    v.f("schoolEducationPerWeek", e.schoolEducationPerWeek);
    v.f("startingWealthPerHousehold", e.startingWealthPerHousehold);
    v.f("startingTreasury", e.startingTreasury);
    v.f("publicRepairReserve", e.publicRepairReserve);
    v.f("hardTimesPopulationShare", e.hardTimesPopulationShare);
    v.f("hardTimesProsperityBelow", e.hardTimesProsperityBelow);
    v.f("townHallFireChancePerYear", e.townHallFireChancePerYear);
    v.f("rebuildTownHallCost", e.rebuildTownHallCost);
    v.f("townHallRebuildAfterYears", e.townHallRebuildAfterYears);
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
    v.f("slipMaxWitnessesCounted", k.slipMaxWitnessesCounted);
    v.f("deadLetterMaxYears", k.deadLetterMaxYears);
    v.f("scandalOpinionHit", k.scandalOpinionHit);
    v.f("insultOpinionHit", k.insultOpinionHit);
  });
  v.obj("legacy", [&] {
    auto& l = c.legacy;
    v.f("headstoneBaseChance", l.headstoneBaseChance);
    v.f("unmarkedMinFamiliarity", l.unmarkedMinFamiliarity);
    v.f("headstoneUnknownChance", l.headstoneUnknownChance);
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
    v.f("willTownBequestShare", l.willTownBequestShare);
    v.f("willKeepsakeStrength", l.willKeepsakeStrength);
    v.f("willKeepsakeWarmth", l.willKeepsakeWarmth);
    v.f("willSnubImpression", l.willSnubImpression);
    v.f("maxEpitaphChars", l.maxEpitaphChars);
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
    v.f("heirKinDepth", r.heirKinDepth);
    v.f("sameNameEnabled", r.sameNameEnabled);
    v.f("sameNameMinImpression", r.sameNameMinImpression);
    v.f("sameNameMinStrength", r.sameNameMinStrength);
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
      v.f("requiredCause", d.requiredCause);
      v.f("requiredPlace", d.requiredPlace);
      v.f("requiresDareWitness", d.requiresDareWitness);
      v.f("fixedGapYears", d.fixedGapYears);
      v.f("windowYears", d.windowYears);
      v.f("minAgeYears", d.minAgeYears);
      v.f("oncePerRun", d.oncePerRun);
      v.f("chance", d.chance);
      v.f("gapFrom", d.gapFrom);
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
    v.f("medicineCourseCost", h.medicineCourseCost);
    v.f("noClinicMedicineCostFactor", h.noClinicMedicineCostFactor);
    v.f("medicineRenewDays", h.medicineRenewDays);
    v.f("accidentPerYear", h.accidentPerYear);
    v.f("accidentCausedByOtherShare", h.accidentCausedByOtherShare);
    v.f("violenceThreshold", h.violenceThreshold);
    v.f("violencePerEnemyPerYear", h.violencePerEnemyPerYear);
    v.f("killingOpinionHit", h.killingOpinionHit);
    v.f("plainRiskDanger", h.plainRiskDanger);
    v.f("riskCooldownDays", h.riskCooldownDays);
    v.f("dareFriendMaxAgeGap", h.dareFriendMaxAgeGap);
    v.f("deathChanceAtFullDanger", h.deathChanceAtFullDanger);
    v.f("riskDangerExponent", h.riskDangerExponent);
    v.f("lifestyleBest", h.lifestyleBest);
    v.f("lifestyleWorst", h.lifestyleWorst);
    v.f("clinicWorkplace", h.clinicWorkplace);
  });
  v.obj("narrative", [&] {
    auto& n = c.narrative;
    v.f("eventChancePerWeek", n.eventChancePerWeek);
    v.f("playerEventChancePerWeek", n.playerEventChancePerWeek);
    v.f("npcRiskAversion", n.npcRiskAversion);
    v.f("newNeighborDays", n.newNeighborDays);
    v.f("nextDoorNumberGap", n.nextDoorNumberGap);
    v.f("weddingGuestMinFamiliarity", n.weddingGuestMinFamiliarity);
    v.f("petDiedDays", n.petDiedDays);
    v.f("midwifeFamily", n.midwifeFamily);
  });
  v.obj("calendar", [&] {
    auto& k = c.calendar;
    v.template arr<TownEventDef>("events", k.events, [&](TownEventDef& d) {
      v.f("name", d.name);
      v.f("title", d.title);
      v.f("startDayOfYear", d.startDayOfYear);
      v.f("lengthDays", d.lengthDays);
      v.f("minPopulation", d.minPopulation);
    });
    v.f("stormChanceSpring", k.stormChanceSpring);
    v.f("stormChanceSummer", k.stormChanceSummer);
    v.f("stormChanceAutumn", k.stormChanceAutumn);
    v.f("stormChanceWinter", k.stormChanceWinter);
    v.f("floodShareOfStorms", k.floodShareOfStorms);
    v.f("floodDays", k.floodDays);
    v.f("floodHouseDamage", k.floodHouseDamage);
    v.f("floodStreets", k.floodStreets);
  });
  v.obj("pets", [&] {
    auto& p = c.pets;
    v.f("chancePerYear", p.chancePerYear);
    v.f("lifespanYearsMin", p.lifespanYearsMin);
    v.f("lifespanYearsMax", p.lifespanYearsMax);
  });
  v.obj("career", [&] {
    auto& k = c.career;
    v.f("maxLevel", k.maxLevel);
    v.f("wageStepPerLevel", k.wageStepPerLevel);
    v.f("yearsPerPromotion", k.yearsPerPromotion);
    v.f("promoteAbove", k.promoteAbove);
    v.f("promoteChance", k.promoteChance);
    v.f("fireBelow", k.fireBelow);
    v.f("fireChance", k.fireChance);
    v.f("jobBarDays", k.jobBarDays);
    v.f("npcConscientiousness", k.npcConscientiousness);
    v.f("npcAmbition", k.npcAmbition);
    v.f("npcEducation", k.npcEducation);
    v.f("educationEffortMin", k.educationEffortMin);
    v.f("educationEffortMax", k.educationEffortMax);
  });
  v.obj("likeness", [&] {
    auto& l = c.likeness;
    v.f("birthRemarkChance", l.birthRemarkChance);
    v.f("ancestorGenerations", l.ancestorGenerations);
    v.f("minSharedFeatures", l.minSharedFeatures);
    v.f("recognitionMinFeatures", l.recognitionMinFeatures);
    v.f("recognitionChancePerYear", l.recognitionChancePerYear);
    v.f("recognitionMinMemory", l.recognitionMinMemory);
    v.f("recognitionMinFamiliarity", l.recognitionMinFamiliarity);
    v.f("recognitionMinAge", l.recognitionMinAge);
    v.f("recognitionUncanny", l.recognitionUncanny);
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

bool applyTownLots(const std::string& text, SimConfig& cfg, std::string& error) {
  JVal root;
  Parser parser(text);
  if (!parser.parse(root, error)) {
    error = "lots.json: " + error;
    return false;
  }
  const JVal* schema = root.type == JVal::Obj ? root.get("schema") : nullptr;
  if (!schema || schema->type != JVal::Str || schema->str.compare(0, 22, "its-history/town/lots@") != 0) {
    error = "lots.json: schema must start with \"its-history/town/lots@\"";
    return false;
  }
  const JVal* lots = root.get("lots");
  if (!lots || lots->type != JVal::Arr) {
    error = "lots.json: no lots array";
    return false;
  }
  std::vector<std::string> founding, growth, all; // all: every sim address, to catch repeats
  auto text_ = [](const JVal& o, const char* key) {
    const JVal* v = o.get(key);
    return v && v->type == JVal::Str ? v->str : std::string();
  };
  for (const JVal& lot : lots->arr) {
    const JVal* sim = lot.type == JVal::Obj ? lot.get("sim") : nullptr;
    if (!sim || sim->type != JVal::Bool) {
      error = "lots.json: every lot needs \"sim\": true or false";
      return false;
    }
    if (!sim->b) continue; // a parcel the sim doesn't use
    const std::string address = text_(lot, "address"), kind = text_(lot, "kind"), phase = text_(lot, "simPhase");
    if (address.find_first_not_of(" \t") == std::string::npos) {
      error = "lots.json: a sim lot has no address";
      return false;
    }
    if (std::find(all.begin(), all.end(), address) != all.end()) {
      error = "lots.json: address used twice: " + address;
      return false;
    }
    all.push_back(address);
    if (kind == "House") {
      if (phase == "founding") founding.push_back(address);
      else if (phase == "growth") growth.push_back(address);
      else {
        error = "lots.json: house " + address + " has simPhase \"" + phase + "\" (want founding or growth)";
        return false;
      }
    } else if (kind == "Workplace") {
      bool known = false;
      for (const auto& wp : cfg.town.workplaces) known = known || wp.name == address;
      if (!known) {
        error = "lots.json: workplace " + address + " is not one of the sim's town.workplaces";
        return false;
      }
    } else if (!((kind == "TownHall" && address == "Town Hall") || (kind == "School" && address == "Schoolhouse") ||
                 (kind == "Cemetery" && address == "Cemetery"))) {
      error = "lots.json: sim lot " + address + " (" + kind + ") is not a building the sim has";
      return false;
    }
  }
  if (founding.empty()) {
    error = "lots.json: no founding houses";
    return false;
  }
  if (int(founding.size()) < cfg.town.initialHouseholds) {
    error = "lots.json: " + std::to_string(founding.size()) + " founding houses for " +
            std::to_string(cfg.town.initialHouseholds) + " founding households";
    return false;
  }
  cfg.town.houses = int(founding.size());
  cfg.town.maxHouses = int(founding.size() + growth.size());
  cfg.town.houseAddresses = std::move(founding);
  cfg.town.newHouseAddresses = std::move(growth);
  return true;
}

// ---------------------------------------------------------------- save files
// Binary and exact: a loaded game must run on bit-identical numbers.
namespace {
template <class A> class BinConfig {
public:
  explicit BinConfig(A& a) : a_(a) {}
  void f(const char*, double& v) { a_.f64(v); }
  void f(const char*, int& v) { int32_t x = int32_t(v); a_.i32(x); v = int(x); }
  void f(const char*, bool& v) { a_.b(v); }
  void f(const char*, std::string& v) { a_.str(v); }
  void f(const char*, std::vector<std::string>& v) { save::strings(a_, v); }
  void obj(const char*, const std::function<void()>& body) { body(); }
  template <class T> void arr(const char*, std::vector<T>& v, const std::function<void(T&)>& body) {
    save::vec(a_, v, 1, [&](A&, T& item) { body(item); });
  }

private:
  A& a_;
};
} // namespace

void save::config(save::Out& a, SimConfig& c) {
  BinConfig<save::Out> v(a);
  visitConfig(v, c);
}

void save::config(save::In& a, SimConfig& c) {
  BinConfig<save::In> v(a);
  visitConfig(v, c);
}

std::string configToJson(const SimConfig& cfg) {
  SimConfig copy = cfg;
  Writer w;
  visitConfig(w, copy);
  return w.finish();
}

} // namespace ih
