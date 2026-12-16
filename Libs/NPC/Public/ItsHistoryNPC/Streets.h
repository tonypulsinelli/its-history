// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
// Walking routes on the town's real streets (Data/Town/roads.json, the Town
// studio's street graph): along the pavement, round corners, across at the
// junctions, never through a house. Metres, +X east, +Y north, +Z up.
// Plain arithmetic only (sqrt, no trig), so every compiler walks the same way.
#pragma once

#include "ItsHistoryNPC/Types.h"

#include <string>
#include <vector>

namespace ihnpc {

struct Tuning;

struct Pt {
  double x = 0, y = 0, z = 0;
};

struct StreetGraph {
  struct Edge {
    int a = -1, b = -1;        // node indices
    std::vector<Pt> shape;     // centre line from a to b (at least 2 points)
    double halfWidth = 4.0;    // kerb to centre line
    double sidewalk = 1.8;     // pavement width (0: none, walk the verge)
    bool pedestrianOnly = false; // a footpath: walk its middle
    double length = 0;         // along the shape
  };
  std::vector<Pt> nodes;
  std::vector<Edge> edges;
  std::vector<std::vector<int>> nodeEdges; // edges at each node, in id order
  bool empty() const { return edges.empty(); }
};

// Reads roads.json (cm). Returns false with `error` on malformed input.
bool loadStreets(const std::string& roadsJson, StreetGraph& out, std::string& error);

// Where a point meets the nearest street.
struct StreetSnap {
  int edge = -1;
  double along = 0;   // metres from the edge's start
  double side = 1;    // +1 left of the edge's direction, -1 right
  double dist = 0;    // metres from the centre line
  Pt point;           // on the centre line
};
StreetSnap snapToStreet(const StreetGraph& g, double x, double y);

// The walk from one spot to another (both usually doors), on the pavement:
// door, pavement, along streets by the shortest way, round corners (crossing
// where the route turns across a street), across to the far side near the end
// if the goal is there, door. Starts at `from` and ends at `to`. Without a
// graph, or when either end is far from any street (Tuning::streetSnapMetres),
// it's the straight line.
std::vector<Pt> walkRoute(const StreetGraph& g, const Tuning& t, const Pt& from, const Pt& to);

// A pavement spot near `p` (for "out on the street near home"): the nearest
// street's walking lane on p's side, moved along it by `shift` metres. False
// (out = p) when no street is within Tuning::streetSnapMetres.
bool pavementNear(const StreetGraph& g, const Tuning& t, const Pt& p, double shift, Pt& out);

double routeLength(const std::vector<Pt>& route);

// Fills town.walks with the walkRoute length between every pair of places the
// planner may send someone between: standing public places (any role but Home)
// and everyone's home and work. Call once the places have their positions
// (doors); the planner then times walks by the real streets. With an empty
// graph it clears town.walks (walks stay straight x Tuning::detour).
// Returns the number of pairs filled.
int fillWalkDistances(Town& town, const StreetGraph& g, const Tuning& t);
// The point `alpha` (0..1) of the way along a route.
Pt pointAlong(const std::vector<Pt>& route, double alpha);

} // namespace ihnpc
