// IT'S HISTORY (a game by Apoth/TP) - Vehicles and traffic library.
// The default roster, paints and tuning, and the enum names. JSON load/dump is
// in ConfigIO.cpp. Every vehicle here is a generic shape: no real makes.
#include "ItsHistoryVehicles/Vehicles.h"

#include <cstring>

namespace ihveh {

namespace {
const char* const kKindNames[] = {"car", "wagon", "pickup", "van", "truck", "bus", "school_bus", "police", "bike"};
const char* const kStyleNames[] = {"80s", "90s", "modern"};
const char* const kStageNames[] = {"new", "kept", "worn", "shabby", "derelict", "ruin", "gone"};
const char* const kRoleNames[] = {"household", "abandoned", "town_bus", "school_bus", "police", "delivery", "visitor"};

Model model(const char* id, const char* name, Kind kind, Style style, double len, double wid, double hgt,
            double weight, double wealthMin, double maxKph, double accel, int seats, bool household) {
  Model m;
  m.id = id;
  m.name = name;
  m.kind = kind;
  m.style = style;
  m.mesh = "";
  m.lengthM = len;
  m.widthM = wid;
  m.heightM = hgt;
  m.weight = weight;
  m.wealthMin = wealthMin;
  m.maxSpeedKph = maxKph;
  m.accel = accel;
  m.decel = kind == Kind::Bike ? 2.5 : (kind == Kind::Bus || kind == Kind::SchoolBus || kind == Kind::Truck) ? 2.5 : 3.5;
  m.seats = seats;
  m.household = household;
  return m;
}

Paint paint(const char* id, double r, double g, double b, double weight, int style) {
  Paint p;
  p.id = id;
  p.color = Rgb{r, g, b};
  p.weight = weight;
  p.style = style;
  return p;
}
} // namespace

const char* toString(Kind k) { return size_t(k) < size_t(Kind::Count) ? kKindNames[size_t(k)] : "?"; }
const char* toString(Style s) { return size_t(s) < size_t(Style::Count) ? kStyleNames[size_t(s)] : "?"; }
const char* toString(WearStage s) { return size_t(s) < size_t(WearStage::Count) ? kStageNames[size_t(s)] : "?"; }
const char* toString(Role r) { return size_t(r) < size_t(Role::Count) ? kRoleNames[size_t(r)] : "?"; }

bool kindFromString(const std::string& s, Kind& out) {
  for (size_t i = 0; i < size_t(Kind::Count); ++i)
    if (s == kKindNames[i]) { out = Kind(i); return true; }
  return false;
}
bool styleFromString(const std::string& s, Style& out) {
  for (size_t i = 0; i < size_t(Style::Count); ++i)
    if (s == kStyleNames[i]) { out = Style(i); return true; }
  return false;
}

WearStage wearStage(double wear) {
  if (wear < 5.0) return WearStage::New;
  if (wear < 20.0) return WearStage::Kept;
  if (wear < 40.0) return WearStage::Worn;
  if (wear < 60.0) return WearStage::Shabby;
  if (wear < 80.0) return WearStage::Derelict;
  if (wear < 95.0) return WearStage::Ruin;
  return WearStage::Gone;
}

int findModel(const Config& c, const std::string& id) {
  for (size_t i = 0; i < c.models.size(); ++i)
    if (c.models[i].id == id) return int(i);
  return -1;
}

Config defaultConfig() {
  Config c;
  const Style E = Style::Eighties, N = Style::Nineties, M = Style::Modern;
  //                id                 name                      kind           style len  wid  hgt  wgt  wealth kph  acc seats household
  c.models.push_back(model("sedan_80s",      "Boxy sedan",            Kind::Car,    E, 4.75, 1.78, 1.38, 1.0, 0.0, 150, 2.0, 5, true));
  c.models.push_back(model("hatch_80s",      "Little hatchback",      Kind::Car,    E, 3.85, 1.62, 1.36, 0.8, 0.0, 140, 1.8, 4, true));
  c.models.push_back(model("wagon_80s",      "Wood-panel wagon",      Kind::Wagon,  E, 5.20, 1.85, 1.45, 0.7, 0.0, 145, 1.7, 7, true));
  c.models.push_back(model("pickup_80s",     "Square-body pickup",    Kind::Pickup, E, 5.30, 1.95, 1.75, 1.0, 0.0, 140, 1.8, 3, true));
  c.models.push_back(model("sedan_90s",      "Rounded sedan",         Kind::Car,    N, 4.85, 1.80, 1.42, 1.0, 0.0, 170, 2.3, 5, true));
  c.models.push_back(model("hatch_90s",      "Bubble hatchback",      Kind::Car,    N, 4.00, 1.68, 1.40, 0.8, 0.0, 165, 2.2, 5, true));
  c.models.push_back(model("minivan_90s",    "Family minivan",        Kind::Wagon,  N, 4.95, 1.90, 1.72, 0.8, 0.2, 165, 2.0, 7, true));
  c.models.push_back(model("suv_90s",        "Boxy two-door 4x4",     Kind::Wagon,  N, 4.30, 1.80, 1.78, 0.5, 0.3, 150, 2.0, 4, true));
  c.models.push_back(model("pickup_90s",     "Work pickup",           Kind::Pickup, N, 5.40, 1.98, 1.80, 1.0, 0.0, 160, 2.0, 3, true));
  c.models.push_back(model("compact_modern", "Compact hatch",         Kind::Car,    M, 4.30, 1.80, 1.46, 1.0, 0.0, 180, 2.6, 5, true));
  c.models.push_back(model("sedan_modern",   "Midsize sedan",         Kind::Car,    M, 4.90, 1.85, 1.45, 1.0, 0.25, 200, 2.8, 5, true));
  c.models.push_back(model("crossover_modern","Crossover",            Kind::Wagon,  M, 4.65, 1.88, 1.68, 1.2, 0.2, 190, 2.6, 5, true));
  c.models.push_back(model("pickup_modern",  "Crew-cab pickup",       Kind::Pickup, M, 5.85, 2.05, 1.92, 0.9, 0.35, 180, 2.5, 5, true));
  c.models.push_back(model("ev_modern",      "Electric hatch",        Kind::Car,    M, 4.25, 1.80, 1.55, 0.4, 0.55, 170, 3.2, 5, true));
  c.models.push_back(model("panel_van_80s",  "Panel van",             Kind::Van,    E, 4.90, 2.00, 2.05, 0.6, 0.0, 130, 1.5, 2, true));
  c.models.push_back(model("delivery_van",   "Step van",              Kind::Van,    N, 6.40, 2.30, 2.90, 1.0, 0.0, 110, 1.3, 2, false));
  c.models.push_back(model("box_truck",      "Box truck",             Kind::Truck,  E, 7.60, 2.45, 3.40, 0.7, 0.0, 100, 1.1, 2, false));
  c.models.push_back(model("town_bus",       "Town bus",              Kind::Bus,    N, 10.70, 2.55, 3.10, 1.0, 0.0, 90, 1.0, 35, false));
  c.models.push_back(model("school_bus",     "School bus",            Kind::SchoolBus, E, 10.90, 2.45, 3.05, 1.0, 0.0, 90, 1.0, 54, false));
  c.models.push_back(model("police_cruiser", "Patrol car",            Kind::Police, N, 5.20, 1.95, 1.45, 1.0, 0.0, 200, 2.8, 5, false));
  c.models.push_back(model("bike_road",      "Ten-speed",             Kind::Bike,   E, 1.75, 0.55, 1.10, 1.0, 0.0, 30, 1.0, 1, true));
  c.models.push_back(model("bike_bmx",       "BMX",                   Kind::Bike,   N, 1.55, 0.60, 1.00, 1.0, 0.0, 25, 1.2, 1, true));
  c.models.push_back(model("bike_city",      "City bike",             Kind::Bike,   M, 1.80, 0.60, 1.15, 1.0, 0.0, 25, 1.0, 1, true));

  // Bodies that exist already: World art's kit cars (unbranded, nose +X; the UE
  // module centres any pivot). Paint custom data waits for M_ITH_Vehicle.
  c.models[size_t(findModel(c, "sedan_80s"))].mesh = "/Game/ItsHistory/World/Kit/SM_Car_Sedan80s";
  c.models[size_t(findModel(c, "wagon_80s"))].mesh = "/Game/ItsHistory/World/Kit/SM_Car_Wagon80s";
  c.models[size_t(findModel(c, "pickup_80s"))].mesh = "/Game/ItsHistory/World/Kit/SM_Car_Pickup80s";

  // Engine sound families (Audio studio's keys: <family>_Idle/_Drive, buses add
  // _Brake/_Door, bikes _Freewheel/_Bell; horns and VEH_Rattle are shared).
  for (Model& md : c.models) {
    switch (md.kind) {
      case Kind::Bike: md.engineSound = "VEH_Bike"; break;
      case Kind::Bus:
      case Kind::SchoolBus: md.engineSound = "VEH_Bus"; break;
      case Kind::Pickup:
      case Kind::Van:
      case Kind::Truck: md.engineSound = "VEH_Truck"; break;
      case Kind::Police: md.engineSound = "VEH_CarModern"; break;
      default:
        md.engineSound = md.id == "ev_modern" ? "VEH_EV"
                         : md.style == Style::Eighties ? "VEH_Car80s"
                         : md.style == Style::Nineties ? "VEH_Car90s" : "VEH_CarModern";
    }
  }

  const int e = int(E), n = int(N), m = int(M), any = -1;
  // 80s: earth tones and two-tones; 90s: teal, plum, forest; modern: greyscale and one bold colour.
  c.paints.push_back(paint("harvest_tan",   0.72, 0.60, 0.42, 1.0, e));
  c.paints.push_back(paint("chocolate",     0.33, 0.22, 0.15, 0.8, e));
  c.paints.push_back(paint("burgundy",      0.43, 0.10, 0.14, 1.0, e));
  c.paints.push_back(paint("seafoam",       0.55, 0.75, 0.66, 0.6, e));
  c.paints.push_back(paint("powder_blue",   0.56, 0.68, 0.82, 0.7, e));
  c.paints.push_back(paint("cream",         0.90, 0.86, 0.74, 0.8, e));
  c.paints.push_back(paint("teal",          0.10, 0.48, 0.50, 1.0, n));
  c.paints.push_back(paint("forest_green",  0.12, 0.30, 0.20, 1.0, n));
  c.paints.push_back(paint("plum",          0.33, 0.18, 0.34, 0.6, n));
  c.paints.push_back(paint("champagne",     0.80, 0.74, 0.62, 0.8, n));
  c.paints.push_back(paint("hunter_red",    0.52, 0.12, 0.10, 0.6, n));
  c.paints.push_back(paint("silver",        0.70, 0.71, 0.73, 1.4, m));
  c.paints.push_back(paint("graphite",      0.25, 0.26, 0.28, 1.2, m));
  c.paints.push_back(paint("pearl_white",   0.92, 0.92, 0.90, 1.2, m));
  c.paints.push_back(paint("cobalt",        0.10, 0.25, 0.62, 0.5, m));
  c.paints.push_back(paint("deep_red",      0.55, 0.06, 0.08, 0.5, m));
  c.paints.push_back(paint("white",         0.93, 0.93, 0.92, 1.0, any));
  c.paints.push_back(paint("black",         0.06, 0.06, 0.07, 0.8, any));
  c.paints.push_back(paint("navy",          0.10, 0.14, 0.30, 0.8, any));
  // Town fleet liveries (picked by role, weight 0 = never for households).
  c.paints.push_back(paint("school_yellow", 0.96, 0.70, 0.05, 0.0, any));
  c.paints.push_back(paint("bus_green",     0.18, 0.40, 0.30, 0.0, any));
  c.paints.push_back(paint("patrol_white",  0.94, 0.94, 0.94, 0.0, any));
  return c;
}

} // namespace ihveh
