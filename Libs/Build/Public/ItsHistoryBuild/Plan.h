#pragma once
// A building's lot plan: every piece the player (or anyone) built on it, who
// built it and how worn it is. The sim stores one Plan per building and saves
// it as text; the UE build tools turn it into kit meshes.
//
// Grid: x runs along the street (0..width-1), y from the street back
// (0..depth-1), cells are 3 m (World art kit grid). Floor -1 is the basement,
// 0 the ground floor. Furniture uses 50 cm units: sub = cell * 6 + offset.
#include "ItsHistoryBuild/Catalog.h"

#include <cstdint>
#include <string>
#include <vector>

namespace ihb {

using PersonKey = int64_t; // Sim PersonId; -1 = nobody (town, builder unknown)
using SoulKey = int64_t;   // Sim SoulId; -1 = not a player incarnation
using Day = int64_t;       // Sim day number
constexpr int64_t kNobody = -1;
constexpr int kSubPerCell = 6; // 50 cm units in a 3 m cell

enum class LotKind : uint8_t { House, Shop, Civic };

// Edge of a cell: N is toward the back (y+1), S toward the street (y-1).
enum class Side : uint8_t { N, E, S, W, None };

struct Lot {
  int width = 3, depth = 3; // cells; from the parcel in Data/Town/lots.json (Town owns it)
  LotKind kind = LotKind::House;
  int dropCm = 0;           // the parcel's height change across it (lots.json "slope", cm)
};

// A lot from Town's parcel box (lots.json "parcel": size [frontage, depth] cm,
// "slope" cm, "zoning": "shop", "civic", anything else is a house). Partial
// cells at the edges are left out.
Lot lotFromParcel(double frontageCm, double depthCm, double slopeCm, const std::string& zoning);

struct Piece {
  uint32_t uid = 0;          // unique in its plan, never reused
  std::string def;           // PieceDef::id
  int x = 0, y = 0, floor = 0; // cell (furniture: 50 cm units)
  Side side = Side::None;    // edge pieces
  int rot = 0;               // 0..3 quarter turns (furniture and yard footprints)
  int condition10 = 1000;    // condition in tenths, 0..1000
  PersonKey builder = kNobody;
  SoulKey soul = kNobody;    // builder's soul if a player built it
  Day builtOn = 0;
  Day readyOn = 0;           // under construction until this day
  PersonKey renovator = kNobody; // last person who restored it
  bool remnant = false;      // what is left after a ruin (pool outline, basement hole)
  std::string mark;          // signature text ("T.P. '87"); empty for most pieces
  double condition() const { return condition10 / 10.0; }
};

// Why a piece is no longer there.
enum class Gone : uint8_t { Demolished, Replaced, Ruined };
const char* goneName(Gone g);

// A removed piece, kept so the town remembers "there used to be a pool".
struct Removed {
  uint32_t uid = 0;
  std::string def;
  PersonKey builder = kNobody;
  SoulKey soul = kNobody;
  PersonKey by = kNobody; // who removed it, if anyone
  Day on = 0;
  Gone how = Gone::Demolished;
  std::string mark;
};

struct Plan {
  Lot lot;
  std::vector<Piece> pieces;   // in build order
  std::vector<Removed> removed;
  uint32_t nextUid = 1;

  int indexOf(uint32_t uid) const; // -1 if gone
  bool inLot(int x, int y) const { return x >= 0 && y >= 0 && x < lot.width && y < lot.depth; }
};

// Plain-text save (stable, one piece per line) and a hash of it, so GCC,
// Clang and MSVC can be checked to agree.
std::string save(const Plan& plan);
bool load(const std::string& text, Plan& out, std::string& error);
uint64_t planHash(const Plan& plan);

// World art's seven wear looks, by condition (Data/World/wear_stages.json):
// new, kept, worn, shabby, derelict, ruin, empty_lot.
const char* wearStage(int condition10);

} // namespace ihb
