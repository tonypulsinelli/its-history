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
#include <vector>

namespace ihv {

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
};

struct Obstacle { Pt pos; double radius = 0.6; }; // player, pedestrians crossing

class Traffic {
public:
  // Places every vehicle at its start (parked at home, at its kerb spot, or
  // off-map for visitors) and queues the trips. startHour = clock now.
  void reset(const Config& c, const Roads& roads, const Fleet& fleet, std::vector<Trip> trips,
             double startHour, const Conditions& cond);
  // Advances by dtSeconds of real time (fixed sub-steps of TrafficConfig::fixedStepS)
  // with the clock at clockHour; departs trips whose hour has come.
  void step(double dtSeconds, double clockHour);
  void setConditions(const Conditions& cond);
  void setObstacles(std::vector<Obstacle> obs);

  const std::vector<VehicleState>& states() const { return states_; } // one per fleet vehicle
  int movingCount() const;
  // Stable digest of all states (positions rounded to cm) for determinism tests.
  uint64_t digest() const;

private:
  struct Impl;
  // Kept plain so the class stays copyable and RTTI-free; see Traffic.cpp.
  const Config* cfg_ = nullptr;
  const Roads* roads_ = nullptr;
  const Fleet* fleet_ = nullptr;
  Conditions cond_;
  std::vector<Trip> trips_;
  size_t nextTrip_ = 0;
  double accum_ = 0;
  std::vector<VehicleState> states_;
  std::vector<Obstacle> obstacles_;
  // Per-vehicle driving state (route, target, timers), parallel to states_.
  struct Drive {
    int trip = -1;
    std::vector<int> route;
    size_t routeIdx = 0;
    double targetAlong = 0;   // on the last lane
    double speedFactor = 1;
    double waitS = 0;         // stop-sign dwell / bus dwell
    int busStop = 0;
    int parkSpot = -1;        // kerb spot taken at the end (-1 driveway / none)
    bool despawnAtEnd = false;
  };
  std::vector<Drive> drive_;
  double signalClockS_ = 0;   // drives every signal's phase
  std::vector<int> spotTaken_; // kerb spot -> vehicle+1, 0 free
  void subStep(double dt, double clockHour);
};

} // namespace ihv
