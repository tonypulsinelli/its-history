#pragma once
// Grid helpers shared by Edit.cpp and History.cpp. Remnants never block or support.
#include "ItsHistoryBuild/Catalog.h"
#include "ItsHistoryBuild/Plan.h"

namespace ihb {

struct Rect { int x0 = 0, y0 = 0, x1 = 0, y1 = 0; }; // half-open
inline int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
inline bool overlaps(const Rect& a, const Rect& b) { return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1; }

// Footprints: odd quarter turns swap width and depth.
inline Rect footprint(int w, int d, int x, int y, int rot) {
  if (rot & 1) { const int t = w; w = d; d = t; }
  return Rect{x, y, x + w, y + d};
}
inline Rect yardRect(const PieceDef& d, int x, int y, int rot) {
  return d.category == Category::Pool || d.category == Category::Porch || d.category == Category::Paving ||
                 d.category == Category::Garden || d.category == Category::Tree
             ? footprint(d.w, d.d, x, y, rot)
             : Rect{x, y, x + 1, y + 1};
}
inline Rect furnitureRect(const PieceDef& d, int x, int y, int rot) { return footprint(d.w, d.d, x, y, rot); }

// A cell edge normalised to the north or east side of one cell.
struct Edge { int x = 0, y = 0, floor = 0; bool east = false; };
inline Edge edgeOf(int x, int y, int floor, Side s) {
  switch (s) {
    case Side::S: return Edge{x, y - 1, floor, false};
    case Side::W: return Edge{x - 1, y, floor, true};
    case Side::E: return Edge{x, y, floor, true};
    default: return Edge{x, y, floor, false};
  }
}
inline void edgeCells(const Edge& e, int& ax, int& ay, int& bx, int& by) {
  ax = e.x; ay = e.y;
  bx = e.east ? e.x + 1 : e.x;
  by = e.east ? e.y : e.y + 1;
}

const PieceDef* defOf(const Catalog& cat, const Piece& p);
bool isRoom(Category c);
uint32_t roomAt(const Plan& plan, const Catalog& cat, int x, int y, int floor);
uint32_t yardAt(const Plan& plan, const Catalog& cat, int x, int y);
uint32_t stairsAt(const Plan& plan, const Catalog& cat, int x, int y, int floor);
uint32_t edgePieceAt(const Plan& plan, const Catalog& cat, const Edge& e, bool fence);
uint32_t furnitureOverlapping(const Plan& plan, const Catalog& cat, const Rect& sub, int floor, uint32_t ignore);
int groundRoomCells(const Plan& plan, const Catalog& cat);
bool touchesGroundRoom(const Plan& plan, const Catalog& cat, int x, int y);
int topFloor(const Plan& plan, const Catalog& cat); // -2 when there are no rooms
// A ground-floor door from a room to the outside (the edge's other cell has no room).
bool isExteriorDoor(const Plan& plan, const Catalog& cat, const Piece& p);
int exteriorDoorCount(const Plan& plan, const Catalog& cat);

} // namespace ihb
