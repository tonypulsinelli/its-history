// IT'S HISTORY (a game by Apoth/TP) - Vehicles and traffic library.
// Moving traffic for one played day (= one season of the sim year): the day's
// trips (planTrips, deterministic from the fleet, the hour, the season and the
// weather) and a fixed-step lane simulation (Traffic) that drives them along
// Town's roads with car-following, stop signs, signals and the one-lane bridge.
//
// Visual only: cars never collide with each other, they brake for the
// player and pedestrians the game reports (setObstacles), and nothing here
// changes a life. Any crash with an outcome is rolled by the sim.
//
// NPC life decides who drives where (STUDIOS.md). Until its planner publishes
// drives, planTrips makes plausible ones from the fleet; the game can append
// NPC trips (Trip::person) to the list instead.
#pragma once

#include "ItsHistoryVehicles/Roads.h"
#include "ItsHistoryVehicles/Vehicles.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace ihveh {

enum class Purpose : uint8_t { Commute, School, Errand, Leisure, Delivery, Bus, SchoolBus, Patrol, Visitor, Return, Count };
const char* toString(Purpose p);

// Where a trip starts or ends: a driveway / front spot by address, a kerb
// spot index, or (for visitors) the far end of the county road.
struct Place {
  std::string address;     // lots.json address ("" = use kerb or edgeOfTown)
  int kerb = -1;           // index into Roads::kerb
  bool edgeOfTown = false; // a dead-end node at the map's edge (county_road end)
};

struct Trip {
  uint32_t vehicle = 0;     // Fleet index
  double departHour = 8.0;  // clock hour (0..24)
  Purpose purpose = Purpose::Errand;
  Place from, to;
  uint64_t person = 0;      // sim PersonId + 1 of the driver if NPC life gave it, else 0
  std::vector<std::string> stops; // Bus: addresses it calls at in order (loop)
};

// Weather and light the day's traffic reacts to (from Libs/Lighting's state).
struct Conditions {
  int season = 0;          // 0 Spring .. 3 Winter
  double rain = 0, snow = 0, fog = 0;
  double night = 0;        // Lighting nightAlpha 0..1
};

// The day's trips, sorted by departHour then vehicle. Pure function.
std::vector<Trip> planTrips(const Config& c, const Roads& roads, const Town& town, const Fleet& fleet,
                            int64_t playedDay, const Conditions& cond);

// One drive or bike ride NPC life planned for a townsperson today
// (ihnpc::journeys, mode Drive or Bike; skip its 0 m rows). Addresses are sim
// Building::name, the same as lots.json.
struct NpcDrive {
  uint64_t person = 0;     // sim PersonId + 1
  std::string from, to;    // addresses
  double departHour = 8.0; // clock hour 0..24
  bool bike = false;
  Purpose purpose = Purpose::Errand;
};

// NPC life decides who drives (STUDIOS.md): every home that has a driver or
// rider in `drives` loses its guessed household trips from `planned`, and its
// vehicles drive NPC life's journeys instead. Each person takes one of their
// home's vehicles (cars for drives, bikes for rides; the home is the `from` of
// their first journey) and keeps it all day; a drive that starts where the
// vehicle isn't (they walked a leg) starts from wherever the vehicle is.
// Drives to a place with no lot, or from a home with no free vehicle, are
// dropped. Town fleet, visitors and homes NPC life didn't mention keep
// planTrips' trips. Sorted like planTrips. Pure function.
std::vector<Trip> mergeNpcDrives(const Config& c, const Roads& roads, const Fleet& fleet, std::vector<Trip> planned,
                                 const std::vector<NpcDrive>& drives);

// The bus loop (addresses of its stops), from Town's roads and lots.
std::vector<std::string> busLoop(const Roads& roads);

// What the game draws for one vehicle.
struct VehicleState {
  uint32_t vehicle = 0;
  enum class Mode : uint8_t { Parked, Pulling, Driving, Waiting, Stopped } mode = Mode::Parked;
  Pt pos;                  // ground point under the vehicle's centre
  double dirX = 1, dirY = 0, dirZ = 0; // heading (unit)
  double speed = 0;        // m/s
  int lane = -1;
  double along = 0;
  bool braking = false;
  bool headlights = false;
  int indicator = 0;       // -1 left, 0 off, +1 right
  bool wipers = false;
  uint32_t horns = 0;      // honks so far (Audio plays one each time it goes up)
};

struct Obstacle { Pt pos; double radius = 0.6; }; // player, pedestrians crossing

// Running totals since reset(), for tools, tests and the debug panel.
struct TrafficStats {
  int departed = 0;        // trips that pulled out
  int arrived = 0;         // trips that parked (or left town)
  int skipped = 0;         // trips never run (vehicle elsewhere, no route, cap full too long)
  int rescued = 0;         // vehicles stuck too long, put at their destination (deadlock guard)
  int maxActive = 0;       // most vehicles moving at once
  double maxWaitS = 0;     // longest a moving vehicle stood still
};

class Traffic {
public:
  // Places every vehicle at its start (parked at home, at its kerb spot, or
  // off-map for visitors) and queues the trips. startHour = clock now; trips
  // that depart before it are not run (a vehicle starts where its first
  // remaining trip leaves from).
  void reset(const Config& c, const Roads& roads, const Fleet& fleet, std::vector<Trip> trips,
             double startHour, const Conditions& cond);
  // Advances by dtSeconds of real time (fixed sub-steps of TrafficConfig::fixedStepS)
  // with the clock at clockHour; departs trips whose hour has come. The clock
  // may wrap past midnight.
  void step(double dtSeconds, double clockHour);
  void setConditions(const Conditions& cond);
  void setObstacles(std::vector<Obstacle> obs);

  // One per fleet vehicle. A vehicle off the map (a visitor not in town) is
  // Parked with lane == -1 and offMap(i) true: don't draw it.
  const std::vector<VehicleState>& states() const { return states_; }
  bool offMap(uint32_t vehicle) const { return vehicle < drive_.size() && drive_[vehicle].offMap; }
  int movingCount() const;
  // Stable digest of all states (positions rounded to cm) for determinism tests.
  uint64_t digest() const;
  const TrafficStats& stats() const { return stats_; }

private:
  // Kept plain so the class stays copyable and RTTI-free; see Traffic.cpp.
  struct Leg {
    std::vector<int> lanes;   // lanes to drive, first = the lane the leg starts on
    double target = 0;        // stop here on the last lane
    double dwellS = 0;        // bus stop / delivery dwell at the end (0: drive on)
  };
  struct Drive {
    // Where it is parked (when Parked).
    bool offMap = false;
    std::string address;      // address it is parked at ("" kerb with no address / off map)
    int driveway = -1, slot = 0, kerb = -1;
    // The trip being driven.
    int trip = -1;
    std::vector<Leg> legs;
    size_t leg = 0, routeIdx = 0;
    double speedFactor = 1;
    double halfLen = 2.3;
    double accel = 0;         // this sub-step's acceleration
    double maxAdv = 0;        // furthest it may move this sub-step (leader / stop line)
    bool dwelling = false;    // standing at a bus stop / delivery
    double waitS = 0;         // dwell timer (stop sign, bus stop)
    double stuckS = 0;        // standing still while under way
    double blockedS = 0;      // held up by an obstacle (player / pedestrian)
    double lastHornS = -1e9;
    // Destination parking (reserved at departure).
    int destDriveway = -1, destSlot = 0, destKerb = -1;
    bool despawnAtEnd = false;
    // Pulling in or out of a spot.
    bool pullingIn = false;
    double pullT = 0;
    Pt spotPos;
    double spotDirX = 1, spotDirY = 0;
    // Junction rights.
    int boxNode = -1, boxIn = -1, boxOut = -1;
    int sharedLane = -1;      // single-lane edge claimed (lane index)
    int sharedLane2 = -1;     // ... and its way back, when it turns round at the dead end
    int stopNode = -1;        // node whose stop line it waits at
    bool stopDone = false;
    double arrivedAtS = 0;    // when it reached the stop line (sim seconds)
    double lineWaitS = 0;
    bool atLine = false;      // held at a stop line this sub-step
  };
  struct Occ { double along; uint32_t v; };

  const Config* cfg_ = nullptr;
  const Roads* roads_ = nullptr;
  const Fleet* fleet_ = nullptr;
  Conditions cond_;
  std::vector<Trip> trips_;
  size_t nextTrip_ = 0;
  std::vector<std::pair<int, double>> pending_; // due trips not yet started (trip, sim second due), in order
  double accum_ = 0;
  double timeS_ = 0;           // sim seconds since reset
  double startHour_ = 0, lastClock_ = 0, dayOffsetH_ = 0;
  std::vector<VehicleState> states_;
  std::vector<Obstacle> obstacles_;
  std::vector<Drive> drive_;
  std::vector<uint32_t> active_; // vehicles not parked, ascending
  double signalClockS_ = 0;   // drives every signal's phase
  std::vector<int> spotTaken_; // kerb spot -> vehicle+1, 0 free
  std::vector<uint32_t> drivewaySlots_; // bit k: slot k of driveway i taken
  std::vector<std::vector<int>> boxHolders_; // node -> vehicles holding its junction box
  std::vector<std::vector<int>> stopQueue_;  // node -> vehicles waiting at its stop lines
  std::vector<int> sharedCount_;  // lane -> vehicles holding a claim in that direction
  std::vector<std::vector<Occ>> occ_; // lane -> vehicles on it, by along
  std::vector<int> degree_;       // drivable edges at each node
  std::vector<std::string> mainStreet_; // node -> its most common street
  std::vector<std::pair<std::string, int>> spotOf_; // address -> driveway, sorted
  int edgeNode_ = -1;
  TrafficStats stats_;

  void subStep(double dt, double dayHour);
  void startDue(double dayHour, double dt);
  int tryStart(int tripIdx); // 1 started, 0 blocked, -1 impossible
  void driveOne(uint32_t v, double dt);
  void moveOne(uint32_t v, double dt);
  void finishLeg(uint32_t v);
  void park(uint32_t v, bool arrived);
  void rescue(uint32_t v);
  void releaseRights(uint32_t v);
  void updatePose(uint32_t v);
  void buildOcc();
  void setActive(uint32_t v, bool on);
  int drivewayOf(const std::string& address) const;
  bool needsBox(int node) const;
  bool stopsAt(int node, const std::string& street) const;
  int lightFor(int node, const std::string& street) const; // 0 green, 1 amber, 2 red
  bool canEnter(uint32_t v, int node, int inLane, int outLane);
  bool entryClear(int lane, double along, double halfLen, uint32_t self) const;
  double routeTime(const std::vector<int>& lanes, double fromAlong, double toAlong) const;
  bool planLeg(int fromLane, double fromAlong, int spotDriveway, int spotKerb, double halfLen, Leg& out) const;
  void parkedPose(uint32_t v);
};

} // namespace ihveh
