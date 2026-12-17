// IT'S HISTORY (a game by Apoth/TP) - Vehicles and traffic library.
// Town's street graph (Data/Town/roads.json) as driving lanes, junction
// controls and parking: kerbside spots per road class and a driveway spot
// per lot (Data/Town/lots.json). Right-hand traffic. Metres (files are cm).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ihveh {

struct Pt { double x = 0, y = 0, z = 0; };

enum class Control : uint8_t {
  None,            // degree <= 2 or uncontrolled: drive through, give way to the right-of-way rule
  Signal,          // fixed-cycle lights
  BlinkingYellow,  // signal_blinking_yellow: slow, look, go
  StopAllWay,      // stop_all_way
  StopMinor,       // stop_minor: only the streets in stopFor stop (all but the main road if empty)
  Count
};
const char* toString(Control c);

struct Node {
  int id = -1;
  Pt pos;
  Control control = Control::None;
  std::vector<std::string> stopFor;  // StopMinor: streets that stop
  std::vector<int> lanesIn, lanesOut; // lane indices ending / starting here
};

// One direction of travel along one edge (a two-lane edge gives two lanes; a
// one-lane edge, e.g. the Iron Bridge, gives two lanes that share the
// road: `shared`, only one direction may be on it at a time).
struct Lane {
  int edge = -1;           // roads.json edge id
  std::string street;      // street id, e.g. "wren_street"
  int from = -1, to = -1;  // node indices
  int twin = -1;           // the opposite lane on the same edge
  bool shared = false;     // single-lane edge (single_lane_yield)
  std::vector<Pt> pts;     // driving line, offset to the right of the centre line (shared: on it)
  std::vector<double> cum; // distance along pts at each point
  double length = 0;
  double speedMps = 0;     // class speed limit
  std::string roadClass;   // "downtown", "arterial", ...
};

struct ParkingSpot {
  int edge = -1;
  int lane = -1;           // the lane whose kerb it is on (cars pull in from it)
  double along = 0;        // metres along that lane
  Pt pos;                  // centre of the spot
  double dirX = 1, dirY = 0; // heading a parked car faces (unit)
  std::string address;     // driveway: the lot's address; kerb: ""
  bool driveway = false;
};

struct Roads {
  std::vector<Node> nodes;
  std::vector<Lane> lanes;
  std::vector<ParkingSpot> kerb;      // kerbside spots, in edge order then along
  std::vector<ParkingSpot> driveways; // one per lot (houses get a driveway; shops/work a front spot)
  bool empty() const { return lanes.empty(); }
};

struct RoadsOptions {
  double kerbSpotM = 6.5;
  double kerbSpotJunctionGapM = 12.0;
  double drivewayOffsetM = 4.0;
};

// Builds lanes, controls and parking from Town's files (cm -> m). lotsJson may
// be empty (no driveways). False with `error` on malformed input.
bool loadRoads(const std::string& roadsJson, const std::string& lotsJson, const RoadsOptions& opt,
               Roads& out, std::string& error);

// A point and heading `along` metres down a lane.
Pt laneAt(const Lane& l, double along, double* dirX = nullptr, double* dirY = nullptr);

// Nearest lane position to (x, y) (cars leave a driveway onto it).
struct LaneSnap { int lane = -1; double along = 0; double dist = 0; };
LaneSnap snapToLane(const Roads& r, double x, double y);

// Shortest route by travel time from a lane position to another, as the list
// of lanes to drive (first = fromLane, last = toLane). Empty if unreachable.
// Ties break by lane index so every compiler picks the same way.
std::vector<int> route(const Roads& r, int fromLane, double fromAlong, int toLane, double toAlong);

} // namespace ihveh
