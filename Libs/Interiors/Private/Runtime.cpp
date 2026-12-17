// What the game needs to show a dressed home (a game by Apoth/TP). Owner: Interiors (INT).
#include "ItsHistoryInteriors/Runtime.h"

namespace ihi {

bool hasRecipe(const Data& data, const std::string& recipe) {
  for (const Room& r : data.rooms)
    if (r.house == recipe) return true;
  return false;
}

double paramValue(const Result& r, const std::string& name, double fallback) {
  for (const ParamValue& p : r.params)
    if (p.name == name) return p.value;
  return fallback;
}

bool isLamp(const std::string& group) {
  return group == "ceiling_light" || group == "table_lamp" || group == "floor_lamp";
}

int lampKey(const Placement& p) {
  const std::string& id = p.slot.empty() ? p.prop : p.slot;
  long sum = 0;
  for (std::size_t i = 0; i < id.size(); ++i) sum += long(static_cast<unsigned char>(id[i])) * long(i + 1);
  return int(sum % 100);
}

bool lampOn(const Placement& p, double lights) {
  if (!isLamp(p.group) || lights <= 0 || p.tilt != 0) return false;
  return double(lampKey(p)) < lights * 100.0;
}

double lampLightZ(const Placement& p, double h) {
  return p.group == "ceiling_light" ? p.z - 10.0 : p.z + h * 0.8;
}

std::vector<std::size_t> litLamps(const Result& r, int cap) {
  std::vector<std::size_t> out;
  if (cap <= 0) return out;
  const double lights = paramValue(r, "Lights", 1.0);
  for (std::size_t i = 0; i < r.placements.size() && int(out.size()) < cap; ++i)
    if (lampOn(r.placements[i], lights)) out.push_back(i);
  return out;
}

MeshPose meshPose(const Placement& p, const Prop& prop, bool centredBox) {
  MeshPose m;
  const bool fallen = p.tilt != 0;
  if (centredBox) {
    m.sx = prop.d / 100.0;
    m.sy = prop.w / 100.0;
    m.sz = prop.h / 100.0;
    m.up = fallen ? prop.d / 2.0 : prop.h / 2.0;
  } else {
    m.up = fallen ? prop.d / 2.0 : 0.0;
    m.forward = fallen ? -prop.h / 2.0 : 0.0;
  }
  m.pitch = fallen ? -90.0 : 0.0;
  return m;
}

} // namespace ihi
