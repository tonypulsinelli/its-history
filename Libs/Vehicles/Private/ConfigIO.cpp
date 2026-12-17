// IT'S HISTORY (a game by Apoth/TP) - Vehicles and traffic library.
// Config <-> Data/Vehicles/vehicles.json. The fleet and traffic sections are
// listed once (visitFleet / visitTraffic) and both the reader and the writer
// walk that list, so a new tunable can't be dumped but not loaded.
#include "ItsHistoryVehicles/Vehicles.h"

#include "VehJson.h"

namespace ihveh {

namespace {

using json::formatNumber;
using json::quote;
using JV = json::Value;

std::string num(double d) { return formatNumber(d); }

// ---------------------------------------------------------------- field lists

template <class V>
void visitFleet(FleetConfig& f, V& v) {
  v.num("carsPerDriver", f.carsPerDriver);
  v.num("wealthCarBonus", f.wealthCarBonus);
  v.integer("maxCarsPerHome", f.maxCarsPerHome);
  v.num("driverMinAge", f.driverMinAge);
  v.num("driverMaxAge", f.driverMaxAge);
  v.num("bikePerChild", f.bikePerChild);
  v.num("pickupChanceOutskirts", f.pickupChanceOutskirts);
  v.num("keepYearsMin", f.keepYearsMin);
  v.num("keepYearsMax", f.keepYearsMax);
  v.num("usedAgeMaxPoor", f.usedAgeMaxPoor);
  v.num("usedAgeMaxRich", f.usedAgeMaxRich);
  v.matrix("styleWeights", &f.styleWeights[0][0], 3, int(Style::Count));
  v.arr("styleAgeEdges", f.styleAgeEdges, 2);
  v.num("wearPerYear", f.wearPerYear);
  v.num("careSpread", f.careSpread);
  v.num("poorCareMul", f.poorCareMul);
  v.num("townWearShare", f.townWearShare);
  v.num("homeWearShare", f.homeWearShare);
  v.num("scrapWear", f.scrapWear);
  v.num("abandonedChance", f.abandonedChance);
  v.num("abandonedMinHouseWear", f.abandonedMinHouseWear);
  v.num("yardWreckChance", f.yardWreckChance);
  v.num("rundownMinHouseWear", f.rundownMinHouseWear);
  v.num("rundownKeepMul", f.rundownKeepMul);
  v.num("rundownUsedMul", f.rundownUsedMul);
  v.num("rundownScrapWear", f.rundownScrapWear);
  v.integer("busMinPopulation", f.busMinPopulation);
  v.integer("schoolBusMinPupils", f.schoolBusMinPupils);
  v.integer("policeMinPopulation", f.policeMinPopulation);
  v.num("deliveryPerOpenShop", f.deliveryPerOpenShop);
  v.integer("maxDeliveryVans", f.maxDeliveryVans);
  v.num("townFleetKeepYears", f.townFleetKeepYears);
  v.num("townFleetKeepWearMul", f.townFleetKeepWearMul);
  v.integer("wealthBands", f.wealthBands);
  v.integer("visitorCars", f.visitorCars);
  v.num("dirtSpread", f.dirtSpread);
}

template <class V>
void visitTraffic(TrafficConfig& t, V& v) {
  v.num("minGapM", t.minGapM);
  v.num("headwayS", t.headwayS);
  v.num("accelExponent", t.accelExponent);
  v.num("speedFactorMin", t.speedFactorMin);
  v.num("speedFactorMax", t.speedFactorMax);
  v.num("turnSpeedKph", t.turnSpeedKph);
  v.num("stopDwellS", t.stopDwellS);
  v.num("signalCycleS", t.signalCycleS);
  v.num("amberS", t.amberS);
  v.num("junctionClearM", t.junctionClearM);
  v.num("fixedStepS", t.fixedStepS);
  v.num("rainSpeedMul", t.rainSpeedMul);
  v.num("snowSpeedMul", t.snowSpeedMul);
  v.num("fogSpeedMul", t.fogSpeedMul);
  v.num("rainHeadwayMul", t.rainHeadwayMul);
  v.num("snowHeadwayMul", t.snowHeadwayMul);
  v.num("headlightsNight", t.headlightsNight);
  v.arr("hourly", t.hourly, 24);
  v.arr("seasonMul", t.seasonMul, 4);
  v.arr("bikeSeasonMul", t.bikeSeasonMul, 4);
  v.num("rainTripMul", t.rainTripMul);
  v.num("snowTripMul", t.snowTripMul);
  v.num("rainBikeMul", t.rainBikeMul);
  v.num("visitorsPerHour", t.visitorsPerHour);
  v.num("maxActive", t.maxActive);
  v.num("hornAfterS", t.hornAfterS);
  v.num("hornRepeatS", t.hornRepeatS);
  v.num("busHeadwayH", t.busHeadwayH);
  v.num("busFirstHour", t.busFirstHour);
  v.num("busLastHour", t.busLastHour);
  v.num("busStopDwellS", t.busStopDwellS);
  v.arr("schoolBusHours", t.schoolBusHours, 2);
  v.num("kerbSpotM", t.kerbSpotM);
  v.num("kerbSpotJunctionGapM", t.kerbSpotJunctionGapM);
  v.num("drivewayOffsetM", t.drivewayOffsetM);
}

// ---------------------------------------------------------------- writer

struct Writer {
  std::vector<std::string> lines;
  std::string indent = "    ";
  void num(const char* k, double& d) { lines.push_back(indent + quote(k) + ": " + formatNumber(d)); }
  void integer(const char* k, int& i) { lines.push_back(indent + quote(k) + ": " + formatNumber(double(i))); }
  static std::string list(const double* a, int n) {
    std::string s = "[";
    for (int i = 0; i < n; ++i) s += (i ? ", " : "") + formatNumber(a[i]);
    return s + "]";
  }
  void arr(const char* k, double* a, int n) { lines.push_back(indent + quote(k) + ": " + list(a, n)); }
  void matrix(const char* k, double* a, int rows, int cols) {
    std::string s = indent + quote(k) + ": [";
    for (int r = 0; r < rows; ++r) s += (r ? ", " : "") + list(a + r * cols, cols);
    lines.push_back(s + "]");
  }
  std::string join() const {
    std::string s;
    for (size_t i = 0; i < lines.size(); ++i) s += lines[i] + (i + 1 < lines.size() ? ",\n" : "\n");
    return s;
  }
};

// ---------------------------------------------------------------- reader

struct Reader {
  const JV* obj = nullptr;
  std::string section;
  std::string err;
  const JV* field(const char* k, JV::Type want, const char* what) {
    if (!err.empty() || !obj) return nullptr;
    const JV* x = obj->get(k);
    if (!x) return nullptr;
    if (x->type != want) {
      err = section + "." + k + " must be " + what;
      return nullptr;
    }
    return x;
  }
  void num(const char* k, double& d) {
    if (const JV* x = field(k, JV::Type::Number, "a number")) d = x->n;
  }
  void integer(const char* k, int& i) {
    const JV* x = field(k, JV::Type::Number, "a whole number");
    if (!x) return;
    if (x->n != double(static_cast<long long>(x->n)) || x->n > 1e9 || x->n < -1e9) {
      err = section + "." + k + " must be a whole number";
      return;
    }
    i = int(x->n);
  }
  bool readList(const JV& x, double* a, int n, const std::string& name) {
    if (x.type != JV::Type::Array || int(x.items.size()) != n) {
      err = name + " must be an array of " + std::to_string(n) + " numbers";
      return false;
    }
    for (int i = 0; i < n; ++i)
      if (x.items[size_t(i)].type != JV::Type::Number) {
        err = name + " must be an array of " + std::to_string(n) + " numbers";
        return false;
      }
    for (int i = 0; i < n; ++i) a[i] = x.items[size_t(i)].n;
    return true;
  }
  void arr(const char* k, double* a, int n) {
    if (!err.empty() || !obj) return;
    const JV* x = obj->get(k);
    if (x) readList(*x, a, n, section + "." + k);
  }
  void matrix(const char* k, double* a, int rows, int cols) {
    if (!err.empty() || !obj) return;
    const JV* x = obj->get(k);
    if (!x) return;
    const std::string name = section + "." + k;
    if (x->type != JV::Type::Array || int(x->items.size()) != rows) {
      err = name + " must be an array of " + std::to_string(rows) + " rows";
      return;
    }
    double tmp[64];
    for (int r = 0; r < rows && r * cols < 64; ++r)
      if (!readList(x->items[size_t(r)], tmp + r * cols, cols, name + "[" + std::to_string(r) + "]")) return;
    for (int i = 0; i < rows * cols && i < 64; ++i) a[i] = tmp[i];
  }
};

const char* styleName(int s) { return s < 0 ? "any" : toString(Style(s)); }

bool readModel(const JV& v, size_t index, Model& m, std::string& err) {
  const std::string where = "models[" + std::to_string(index) + "]";
  if (v.type != JV::Type::Object) { err = where + " must be an object"; return false; }
  Reader r;
  r.obj = &v;
  r.section = where;
  auto str = [&](const char* k, std::string& s) {
    if (const JV* x = r.field(k, JV::Type::String, "a string")) s = x->s;
  };
  str("id", m.id);
  str("name", m.name);
  std::string kind = toString(m.kind), style = toString(m.style);
  str("kind", kind);
  str("style", style);
  str("mesh", m.mesh);
  r.num("lengthM", m.lengthM);
  r.num("widthM", m.widthM);
  r.num("heightM", m.heightM);
  r.num("weight", m.weight);
  r.num("wealthMin", m.wealthMin);
  r.num("maxSpeedKph", m.maxSpeedKph);
  r.num("accel", m.accel);
  r.num("decel", m.decel);
  r.integer("seats", m.seats);
  if (const JV* x = r.field("household", JV::Type::Bool, "true or false")) m.household = x->b;
  str("engineSound", m.engineSound);
  if (!r.err.empty()) { err = r.err; return false; }
  if (m.id.empty()) { err = where + " needs an id"; return false; }
  if (!kindFromString(kind, m.kind)) { err = where + " (" + m.id + "): unknown kind '" + kind + "'"; return false; }
  if (!styleFromString(style, m.style)) { err = where + " (" + m.id + "): unknown style '" + style + "'"; return false; }
  if (m.weight < 0.0) { err = where + " (" + m.id + "): weight must be >= 0"; return false; }
  return true;
}

bool readPaint(const JV& v, size_t index, Paint& p, std::string& err) {
  const std::string where = "paints[" + std::to_string(index) + "]";
  if (v.type != JV::Type::Object) { err = where + " must be an object"; return false; }
  Reader r;
  r.obj = &v;
  r.section = where;
  if (const JV* x = r.field("id", JV::Type::String, "a string")) p.id = x->s;
  double rgb[3] = {p.color.r, p.color.g, p.color.b};
  r.arr("color", rgb, 3);
  r.num("weight", p.weight);
  std::string style = styleName(p.style);
  if (const JV* x = r.field("style", JV::Type::String, "a string")) style = x->s;
  if (!r.err.empty()) { err = r.err; return false; }
  if (p.id.empty()) { err = where + " needs an id"; return false; }
  p.color = Rgb{rgb[0], rgb[1], rgb[2]};
  if (style == "any") {
    p.style = -1;
  } else {
    Style s;
    if (!styleFromString(style, s)) { err = where + " (" + p.id + "): unknown style '" + style + "'"; return false; }
    p.style = int(s);
  }
  if (p.weight < 0.0) { err = where + " (" + p.id + "): weight must be >= 0"; return false; }
  return true;
}

} // namespace

std::string dumpConfig(const Config& cIn) {
  Config c = cIn; // the field lists take non-const references
  std::string s = "{\n";
  s += "  \"schema\": \"its-history/vehicles@1\",\n";
  s += "  \"credit\": \"Apoth/TP\",\n";
  s += "  \"_doc\": " +
       quote("Vehicles and traffic (VEH). GENERATED from the Libs/Vehicles C++ defaults by ihv_tool --dump-config; "
             "edit the defaults (Private/Config.cpp, Vehicles.h) or tune here and read it back (a test byte-compares "
             "this file with the defaults). Generic vehicles only: no real makes, logos or licence plates. models: "
             "the roster; kind car|wagon|pickup|van|truck|bus|school_bus|police|bike, style 80s|90s|modern (look "
             "families, not dates), weight = pick chance within its kind, wealthMin 0 poorest..1 richest, household "
             "false = town fleet / delivery only, mesh '' = placeholder box. paints: sRGB 0..1, style any|80s|90s|"
             "modern, weight 0 = livery only (school_yellow, bus_green, patrol_white). fleet: ownership cycles of "
             "keepYearsMin..keepYearsMax years are hashed per household and car slot, so the same car stays across "
             "short gaps between lives; wear 0..100 uses the building wear stages (Data/World/wear_stages.json); "
             "styleWeights rows are car age under styleAgeEdges[0], up to styleAgeEdges[1], older; columns 80s, 90s, "
             "modern. traffic: car following (IDM), junctions, weather multipliers, hourly trip shape (clock hours "
             "0..23), season multipliers spring, summer, autumn, winter, buses and parking. Metres, seconds, km/h.") +
       ",\n";
  s += "  \"models\": [\n";
  for (size_t i = 0; i < c.models.size(); ++i) {
    const Model& m = c.models[i];
    s += "    { \"id\": " + quote(m.id) + ", \"name\": " + quote(m.name) + ", \"kind\": " + quote(toString(m.kind)) +
         ", \"style\": " + quote(toString(m.style)) + ", \"mesh\": " + quote(m.mesh) + ",\n";
    s += "      \"lengthM\": " + num(m.lengthM) + ", \"widthM\": " + num(m.widthM) + ", \"heightM\": " + num(m.heightM) +
         ", \"weight\": " + num(m.weight) + ", \"wealthMin\": " + num(m.wealthMin) + ",\n";
    s += "      \"maxSpeedKph\": " + num(m.maxSpeedKph) + ", \"accel\": " + num(m.accel) + ", \"decel\": " + num(m.decel) +
         ", \"seats\": " + num(double(m.seats)) + ", \"household\": " + (m.household ? "true" : "false") +
         ", \"engineSound\": " + quote(m.engineSound) + " }" + (i + 1 < c.models.size() ? ",\n" : "\n");
  }
  s += "  ],\n";
  s += "  \"paints\": [\n";
  for (size_t i = 0; i < c.paints.size(); ++i) {
    const Paint& p = c.paints[i];
    s += "    { \"id\": " + quote(p.id) + ", \"color\": [" + num(p.color.r) + ", " + num(p.color.g) + ", " +
         num(p.color.b) + "], \"weight\": " + num(p.weight) + ", \"style\": " + quote(styleName(p.style)) + " }" +
         (i + 1 < c.paints.size() ? ",\n" : "\n");
  }
  s += "  ],\n";
  Writer fw;
  visitFleet(c.fleet, fw);
  s += "  \"fleet\": {\n" + fw.join() + "  },\n";
  Writer tw;
  visitTraffic(c.traffic, tw);
  s += "  \"traffic\": {\n" + tw.join() + "  }\n";
  s += "}\n";
  return s;
}

bool loadConfig(const std::string& text, Config& out, std::string& error) {
  JV root;
  std::string perr;
  if (!json::parse(text, root, perr)) { error = "vehicles.json: " + perr; return false; }
  if (root.type != JV::Type::Object) { error = "vehicles.json: top level must be an object"; return false; }
  Config c = out;
  if (const JV* models = root.get("models")) {
    if (models->type != JV::Type::Array) { error = "vehicles.json: models must be an array"; return false; }
    c.models.clear();
    for (size_t i = 0; i < models->items.size(); ++i) {
      Model m;
      if (!readModel(models->items[i], i, m, error)) { error = "vehicles.json: " + error; return false; }
      if (findModel(c, m.id) >= 0) { error = "vehicles.json: duplicate model id '" + m.id + "'"; return false; }
      c.models.push_back(m);
    }
  }
  if (const JV* paints = root.get("paints")) {
    if (paints->type != JV::Type::Array) { error = "vehicles.json: paints must be an array"; return false; }
    c.paints.clear();
    for (size_t i = 0; i < paints->items.size(); ++i) {
      Paint p;
      if (!readPaint(paints->items[i], i, p, error)) { error = "vehicles.json: " + error; return false; }
      for (const Paint& q : c.paints)
        if (q.id == p.id) { error = "vehicles.json: duplicate paint id '" + p.id + "'"; return false; }
      c.paints.push_back(p);
    }
  }
  struct Section { const char* key; int which; } sections[] = {{"fleet", 0}, {"traffic", 1}};
  for (const Section& sec : sections) {
    const JV* o = root.get(sec.key);
    if (!o) continue;
    if (o->type != JV::Type::Object) { error = std::string("vehicles.json: ") + sec.key + " must be an object"; return false; }
    Reader r;
    r.obj = o;
    r.section = sec.key;
    if (sec.which == 0) visitFleet(c.fleet, r);
    else visitTraffic(c.traffic, r);
    if (!r.err.empty()) { error = "vehicles.json: " + r.err; return false; }
  }
  if (c.fleet.keepYearsMin <= 0.0 || c.fleet.keepYearsMax < c.fleet.keepYearsMin) {
    error = "vehicles.json: fleet.keepYearsMin must be > 0 and <= keepYearsMax";
    return false;
  }
  if (c.fleet.townFleetKeepYears <= 0.0) {
    error = "vehicles.json: fleet.townFleetKeepYears must be > 0";
    return false;
  }
  if (c.fleet.wealthBands < 1) {
    error = "vehicles.json: fleet.wealthBands must be >= 1";
    return false;
  }
  if (c.traffic.fixedStepS <= 0.0) {
    error = "vehicles.json: traffic.fixedStepS must be > 0";
    return false;
  }
  out = c;
  return true;
}

} // namespace ihveh
