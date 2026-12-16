// IT'S HISTORY (a game by Apoth/TP) - NPC life library.
#include "ItsHistoryNPC/TownLayout.h"

#include "ItsHistoryNPC/Json.h"

namespace ihnpc {

namespace {
bool xy(const JsonValue* v, double& x, double& y, double* z = nullptr) {
  if (!v || v->type != JsonValue::Type::Array || v->array.size() < 2) return false;
  if (v->array[0].type != JsonValue::Type::Number || v->array[1].type != JsonValue::Type::Number) return false;
  x = v->array[0].number / 100.0; // cm -> m
  y = v->array[1].number / 100.0;
  if (z && v->array.size() > 2 && v->array[2].type == JsonValue::Type::Number) *z = v->array[2].number / 100.0;
  return true;
}
const std::string* str(const JsonValue* v) { return v && v->type == JsonValue::Type::String ? &v->string : nullptr; }
} // namespace

bool loadTownLayout(const std::string& lotsJson, const std::string& planJson, const std::string& levelsJson,
                    const Tuning& tuning, TownLayout& out, std::string& error) {
  out = TownLayout();
  JsonValue lots, plan, levels;
  if (!parseJson(lotsJson, lots, error)) { error = "lots.json: " + error; return false; }
  if (!parseJson(planJson, plan, error)) { error = "town_plan.json: " + error; return false; }
  if (!parseJson(levelsJson, levels, error)) { error = "levels.json: " + error; return false; }

  // Sim lots by address (the sim's building names).
  const JsonValue* lotList = lots.get("lots");
  if (!lotList || lotList->type != JsonValue::Type::Array) { error = "lots.json: no lots"; return false; }
  for (const JsonValue& l : lotList->array) {
    const JsonValue* sim = l.get("sim");
    const std::string* address = str(l.get("address"));
    const JsonValue* tr = l.get("transform");
    TownLayout::Spot s;
    if (!sim || sim->type != JsonValue::Type::Bool || !sim->boolean || !address || !tr || !xy(tr->get("location"), s.x, s.y, &s.z)) continue;
    out.byName[*address] = s;
  }

  // Landmark sites by id.
  std::map<std::string, TownLayout::Spot> sites;
  if (const JsonValue* ls = levels.get("landmarkSites")) {
    for (const JsonValue& s : ls->array) {
      const std::string* id = str(s.get("id"));
      TownLayout::Spot p;
      if (id && xy(s.get("centre"), p.x, p.y, &p.z)) sites[*id] = p;
    }
  }
  const JsonValue* marks = plan.get("landmarks");
  if (!marks || marks->type != JsonValue::Type::Array) { error = "town_plan.json: no landmarks"; return false; }
  for (size_t k = 0; k < marks->array.size(); ++k) {
    const JsonValue& m = marks->array[k];
    const std::string* id = str(m.get("id"));
    if (!id) continue;
    auto site = sites.find(*id);
    if (const std::string* simName = str(m.get("sim"))) {
      // A sim building: its lot may already be known; the landmark site is a fallback.
      if (site != sites.end() && !out.byName.count(*simName)) out.byName[*simName] = site->second;
      continue;
    }
    const Role role = tuning.roleForName(*id, Role::Count);
    if (role == Role::Count || site == sites.end()) continue; // no part in town life yet
    Place p;
    p.id = kLandmarkIdBase + Id(k);
    p.role = role;
    const std::string* name = str(m.get("name"));
    p.name = name ? *name : *id;
    p.x = site->second.x;
    p.y = site->second.y;
    p.z = site->second.z;
    out.landmarks.push_back(p);
  }
  return true;
}

int applyLayout(std::vector<Place>& places, const TownLayout& layout) {
  int n = 0;
  for (Place& p : places) {
    auto it = layout.byName.find(p.name);
    if (it == layout.byName.end()) continue;
    p.x = it->second.x;
    p.y = it->second.y;
    ++n;
  }
  return n;
}

} // namespace ihnpc
