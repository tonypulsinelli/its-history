// The house from the street, our side of it (a game by Apoth/TP). Owner: Interiors (INT), INT-08.
#include "ItsHistoryInteriors/Exterior.h"

namespace ihi {

std::vector<const Door*> recipeDoors(const Data& data, const std::string& recipe) {
  std::vector<const Door*> out;
  for (const Door& d : data.doors) {
    if (d.house == recipe) out.push_back(&d);
  }
  return out;
}

bool facingVector(double azimuth, double& fx, double& fy) {
  if (azimuth == 0) {
    fx = 0;
    fy = 1;
  } else if (azimuth == 90) {
    fx = 1;
    fy = 0;
  } else if (azimuth == 270) {
    fx = -1;
    fy = 0;
  } else {
    fx = 0;
    fy = -1;
    return azimuth == 180;
  }
  return true;
}

PorchSpot porchLightSpot(const Door& door, double out, double up) {
  double fx = 0, fy = 0;
  facingVector(door.facing, fx, fy);
  PorchSpot s;
  s.x = door.x + fx * out;
  s.y = door.y + fy * out;
  s.z = door.z + up;
  return s;
}

double frontAzimuth(const Data& data, const std::string& recipe) {
  for (const Door& d : data.doors) {
    if (d.house == recipe && d.kind == "front") return d.facing;
  }
  return 180.0;
}

bool checkDoors(const Data& data, std::string& error) {
  for (const Door& d : data.doors) {
    // The outline of that floor of the recipe: the box round its rooms.
    bool any = false;
    Rect box;
    for (const Room& r : data.rooms) {
      if (r.house != d.house || r.floor != d.floor) continue;
      if (!any) {
        box = r.box;
        any = true;
        continue;
      }
      box.x0 = r.box.x0 < box.x0 ? r.box.x0 : box.x0;
      box.y0 = r.box.y0 < box.y0 ? r.box.y0 : box.y0;
      box.x1 = r.box.x1 > box.x1 ? r.box.x1 : box.x1;
      box.y1 = r.box.y1 > box.y1 ? r.box.y1 : box.y1;
    }
    const std::string name = "doors.csv: " + d.house + "/" + d.id;
    if (!any) {
      error = name + " is on floor " + std::to_string(d.floor) + ", where the recipe has no rooms";
      return false;
    }
    const bool alongX = d.facing == 0 || d.facing == 180;
    const double wall = d.facing == 0 ? box.y1 : d.facing == 90 ? box.x1 : d.facing == 180 ? box.y0 : box.x0;
    const double at = alongX ? d.y : d.x;
    const double diff = at > wall ? at - wall : wall - at;
    if (diff > 1.0) {
      error = name + " is not on the outer wall it faces";
      return false;
    }
    const double along = alongX ? d.x : d.y;
    const double lo = alongX ? box.x0 : box.y0, hi = alongX ? box.x1 : box.y1;
    if (along - d.width / 2 < lo - 1.0 || along + d.width / 2 > hi + 1.0) {
      error = name + " overhangs its wall";
      return false;
    }
  }
  for (const RecipeRow& row : data.recipes) {
    if (row.recipe == "-") continue;
    bool front = false;
    for (const Door& d : data.doors) front = front || (d.house == row.recipe && d.kind == "front");
    if (!front) {
      error = "doors.csv: recipe " + row.recipe + " (recipes.csv " + row.kind + "/" + row.workplace + ") has no front door";
      return false;
    }
  }
  return true;
}

bool glowNeedsWrite(bool written, const GlassGlow& last, const GlassGlow& next, double epsilon) {
  if (!written) return true;
  const double a[4] = {last.glow, last.r, last.g, last.b};
  const double b[4] = {next.glow, next.r, next.g, next.b};
  for (int i = 0; i < 4; ++i) {
    const double d = a[i] > b[i] ? a[i] - b[i] : b[i] - a[i];
    if (!(d <= epsilon)) return true; // NaN: a change
  }
  return false;
}

GlassGlow handBackGlow() { return GlassGlow(); }

} // namespace ihi
