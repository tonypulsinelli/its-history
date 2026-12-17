// IT'S HISTORY (a game by Apoth/TP) - Vehicles and traffic library.
// ihv_tool:
//   --dump-config [--stdout]          write the C++ defaults to Data/Vehicles/vehicles.json
//   --fleet [--year Y] [--seed S]     the fleet of a synthetic town on Data/Town/lots.json,
//           [--config FILE]           as JSON with a summary (counts by role, kind, style, stage)
#include "ItsHistoryVehicles/Vehicles.h"

#include "../Private/VehJson.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <direct.h>
#define IHV_MKDIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#define IHV_MKDIR(p) mkdir(p, 0755)
#endif

#ifndef IHV_DATA_DIR
#define IHV_DATA_DIR "Data"
#endif

using namespace ihveh;

namespace {

bool readFile(const std::string& path, std::string& out) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return false;
  char buf[65536];
  size_t n;
  out.clear();
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
  std::fclose(f);
  return true;
}

std::string r3(double d) { return json::formatNumber(std::floor(d * 1000.0 + 0.5) / 1000.0); }

std::string hex(uint64_t v) {
  char b[24];
  std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(v));
  return b;
}

// A synthetic town on the lots: sim houses get hashed households (some empty
// and run down), everything else is a workplace.
bool syntheticTown(const std::string& lotsText, uint64_t seed, int year, Town& town, std::string& err) {
  json::Value root;
  if (!json::parse(lotsText, root, err)) return false;
  const json::Value* lots = root.get("lots");
  if (!lots || lots->type != json::Value::Type::Array) { err = "lots.json: no lots array"; return false; }
  town = Town();
  town.worldSeed = seed;
  town.year = year;
  const uint64_t tag = hashStr("ihv_tool_town");
  double wearSum = 0.0;
  int buildings = 0;
  for (size_t i = 0; i < lots->items.size(); ++i) {
    const json::Value& lot = lots->items[i];
    const json::Value* sim = lot.get("sim");
    if (!sim || sim->type != json::Value::Type::Bool || !sim->b) continue;
    const json::Value* addr = lot.get("address");
    const json::Value* kind = lot.get("kind");
    const json::Value* district = lot.get("district");
    if (!addr || !kind) continue;
    const uint64_t h = hash(seed, tag, uint64_t(i));
    if (kind->s == "House") {
      Home home;
      home.address = addr->s;
      home.building = uint64_t(i);
      home.district = district ? district->s : "";
      const bool empty = unit(hash(h, 1)) < 0.12;
      if (empty) {
        home.wear = 40.0 + 50.0 * unit(hash(h, 2));
      } else {
        home.household = uint64_t(i) + 1;
        home.drivers = 1 + int(unit(hash(h, 3)) * 3.0);
        home.children = int(unit(hash(h, 4)) * 3.5);
        home.wealth01 = unit(hash(h, 5));
        home.wear = 35.0 * unit(hash(h, 6));
        town.population += home.drivers + home.children;
        town.pupils += home.children;
      }
      wearSum += home.wear;
      town.homes.push_back(home);
    } else {
      Workplace w;
      w.address = addr->s;
      w.building = uint64_t(i);
      w.kind = kind->s;
      w.open = unit(hash(h, 7)) < 0.85;
      w.workers = w.open ? 2 + int(unit(hash(h, 8)) * 6.0) : 0;
      wearSum += 20.0 * unit(hash(h, 9));
      town.workplaces.push_back(w);
    }
    ++buildings;
  }
  town.meanWear = buildings ? wearSum / double(buildings) : 0.0;
  return true;
}

void printFleet(const Config& c, const Town& town, const Fleet& fleet) {
  std::string s = "{\n";
  s += "  \"seed\": " + std::to_string(static_cast<unsigned long long>(town.worldSeed)) + ",\n";
  s += "  \"year\": " + std::to_string(town.year) + ",\n";
  s += "  \"population\": " + std::to_string(town.population) + ", \"pupils\": " + std::to_string(town.pupils) +
       ", \"meanWear\": " + r3(town.meanWear) + ",\n";
  s += "  \"vehicles\": [\n";
  std::map<std::string, int> byRole, byKind, byStyle, byStage;
  double ageSum = 0.0;
  for (size_t i = 0; i < fleet.vehicles.size(); ++i) {
    const Vehicle& v = fleet.vehicles[i];
    const Model& m = c.models[size_t(v.model)];
    const std::string paint = v.paint >= 0 ? c.paints[size_t(v.paint)].id : "";
    s += "    { \"id\": " + std::to_string(v.id) + ", \"key\": \"" + hex(v.key) + "\", \"role\": " +
         json::quote(toString(v.role)) + ", \"model\": " + json::quote(m.id) + ", \"kind\": " +
         json::quote(toString(m.kind)) + ", \"style\": " + json::quote(toString(m.style)) + ", \"paint\": " +
         json::quote(paint) + ", \"home\": " + json::quote(v.home) + ", \"household\": " +
         std::to_string(static_cast<unsigned long long>(v.household)) + ", \"boughtYear\": " +
         std::to_string(v.boughtYear) + ", \"ageYears\": " + r3(v.ageYears) + ", \"wear\": " + r3(v.wear) +
         ", \"stage\": " + json::quote(toString(v.stage)) + ", \"dirt\": " + r3(v.dirt) +
         ", \"onBlocks\": " + (v.onBlocks ? "true" : "false") + " }" + (i + 1 < fleet.vehicles.size() ? ",\n" : "\n");
    ++byRole[toString(v.role)];
    ++byKind[toString(m.kind)];
    ++byStyle[toString(m.style)];
    ++byStage[toString(v.stage)];
    ageSum += v.ageYears;
  }
  s += "  ],\n";
  auto counts = [](const std::map<std::string, int>& m) {
    std::string o = "{";
    bool first = true;
    for (const auto& kv : m) {
      o += std::string(first ? " " : ", ") + json::quote(kv.first) + ": " + std::to_string(kv.second);
      first = false;
    }
    return o + " }";
  };
  s += "  \"summary\": {\n";
  s += "    \"total\": " + std::to_string(fleet.vehicles.size()) + ",\n";
  s += "    \"meanAgeYears\": " + r3(fleet.vehicles.empty() ? 0.0 : ageSum / double(fleet.vehicles.size())) + ",\n";
  s += "    \"role\": " + counts(byRole) + ",\n";
  s += "    \"kind\": " + counts(byKind) + ",\n";
  s += "    \"style\": " + counts(byStyle) + ",\n";
  s += "    \"stage\": " + counts(byStage) + "\n";
  s += "  }\n}\n";
  std::fputs(s.c_str(), stdout);
}

int usage() {
  std::fprintf(stderr, "usage: ihv_tool --dump-config [--stdout] | --fleet [--year Y] [--seed S] [--config FILE]\n");
  return 2;
}

} // namespace

int main(int argc, char** argv) {
  enum { None, Dump, FleetMode } mode = None;
  bool toStdout = false;
  int year = 40;
  uint64_t seed = 1;
  std::string configPath;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--dump-config") mode = Dump;
    else if (a == "--fleet") mode = FleetMode;
    else if (a == "--stdout") toStdout = true;
    else if (a == "--year" && i + 1 < argc) year = std::atoi(argv[++i]);
    else if (a == "--seed" && i + 1 < argc) seed = std::strtoull(argv[++i], nullptr, 10);
    else if (a == "--config" && i + 1 < argc) configPath = argv[++i];
    else return usage();
  }
  Config c = defaultConfig();
  if (mode == Dump) {
    const std::string text = dumpConfig(c);
    if (toStdout) { std::fputs(text.c_str(), stdout); return 0; }
    const std::string dir = std::string(IHV_DATA_DIR) + "/Vehicles";
    IHV_MKDIR(dir.c_str());
    const std::string path = dir + "/vehicles.json";
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) { std::fprintf(stderr, "cannot write %s\n", path.c_str()); return 1; }
    std::fwrite(text.data(), 1, text.size(), f);
    std::fclose(f);
    std::printf("wrote %s\n", path.c_str());
    return 0;
  }
  if (mode != FleetMode) return usage();
  std::string err;
  if (!configPath.empty()) {
    std::string text;
    if (!readFile(configPath, text)) { std::fprintf(stderr, "cannot read %s\n", configPath.c_str()); return 1; }
    if (!loadConfig(text, c, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
  }
  std::string lots;
  const std::string lotsPath = std::string(IHV_DATA_DIR) + "/Town/lots.json";
  if (!readFile(lotsPath, lots)) { std::fprintf(stderr, "cannot read %s\n", lotsPath.c_str()); return 1; }
  Town town;
  if (!syntheticTown(lots, seed, year, town, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
  printFleet(c, town, buildFleet(c, town));
  return 0;
}
