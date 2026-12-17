#include "Geometry.h"

namespace ihb {

const PieceDef* defOf(const Catalog& cat, const Piece& p) {
  const int i = cat.find(p.def);
  return i < 0 ? nullptr : &cat.pieces[size_t(i)];
}

bool isRoom(Category c) { return c == Category::Room || c == Category::UpperRoom || c == Category::Basement; }

uint32_t roomAt(const Plan& plan, const Catalog& cat, int x, int y, int floor) {
  for (const Piece& p : plan.pieces) {
    if (p.remnant || p.x != x || p.y != y || p.floor != floor) continue;
    const PieceDef* d = defOf(cat, p);
    if (d && isRoom(d->category)) return p.uid;
  }
  return 0;
}

uint32_t yardAt(const Plan& plan, const Catalog& cat, int x, int y) {
  const Rect cell{x, y, x + 1, y + 1};
  for (const Piece& p : plan.pieces) {
    if (p.remnant || p.floor != 0) continue;
    const PieceDef* d = defOf(cat, p);
    if (!d) continue;
    const Category c = d->category;
    if (c != Category::Porch && c != Category::Pool && c != Category::Paving && c != Category::Garden && c != Category::Tree)
      continue;
    if (overlaps(yardRect(*d, p.x, p.y, p.rot), cell)) return p.uid;
  }
  return 0;
}

uint32_t stairsAt(const Plan& plan, const Catalog& cat, int x, int y, int floor) {
  for (const Piece& p : plan.pieces) {
    if (p.remnant || p.x != x || p.y != y || p.floor != floor) continue;
    const PieceDef* d = defOf(cat, p);
    if (d && d->category == Category::Stairs) return p.uid;
  }
  return 0;
}

uint32_t edgePieceAt(const Plan& plan, const Catalog& cat, const Edge& e, bool fence) {
  for (const Piece& p : plan.pieces) {
    if (p.remnant || p.side == Side::None || p.floor != e.floor) continue;
    const PieceDef* d = defOf(cat, p);
    if (!d) continue;
    const bool isFence = d->category == Category::Fence;
    const bool isWall = d->category == Category::Wall || d->category == Category::Door || d->category == Category::Window;
    if (fence ? !isFence : !isWall) continue;
    const Edge q = edgeOf(p.x, p.y, p.floor, p.side);
    if (q.x == e.x && q.y == e.y && q.east == e.east) return p.uid;
  }
  return 0;
}

uint32_t furnitureOverlapping(const Plan& plan, const Catalog& cat, const Rect& sub, int floor, uint32_t ignore) {
  for (const Piece& p : plan.pieces) {
    if (p.remnant || p.uid == ignore || p.floor != floor) continue;
    const PieceDef* d = defOf(cat, p);
    if (d && d->category == Category::Furniture && overlaps(furnitureRect(*d, p.x, p.y, p.rot), sub)) return p.uid;
  }
  return 0;
}

int groundRoomCells(const Plan& plan, const Catalog& cat) {
  int n = 0;
  for (const Piece& p : plan.pieces) {
    if (p.remnant || p.floor != 0) continue;
    const PieceDef* d = defOf(cat, p);
    if (d && d->category == Category::Room) ++n;
  }
  return n;
}

bool touchesGroundRoom(const Plan& plan, const Catalog& cat, int x, int y) {
  return roomAt(plan, cat, x - 1, y, 0) || roomAt(plan, cat, x + 1, y, 0) || roomAt(plan, cat, x, y - 1, 0) ||
         roomAt(plan, cat, x, y + 1, 0);
}

int topFloor(const Plan& plan, const Catalog& cat) {
  int top = -2;
  for (const Piece& p : plan.pieces) {
    if (p.remnant) continue;
    const PieceDef* d = defOf(cat, p);
    if (d && isRoom(d->category) && p.floor > top) top = p.floor;
  }
  return top;
}

bool isExteriorDoor(const Plan& plan, const Catalog& cat, const Piece& p) {
  if (p.remnant || p.floor != 0 || p.side == Side::None) return false;
  const PieceDef* d = defOf(cat, p);
  if (!d || d->category != Category::Door) return false;
  int ax, ay, bx, by;
  edgeCells(edgeOf(p.x, p.y, 0, p.side), ax, ay, bx, by);
  const bool mineIsA = ax == p.x && ay == p.y;
  const int ox = mineIsA ? bx : ax, oy = mineIsA ? by : ay;
  return roomAt(plan, cat, p.x, p.y, 0) && !roomAt(plan, cat, ox, oy, 0);
}

int exteriorDoorCount(const Plan& plan, const Catalog& cat) {
  int n = 0;
  for (const Piece& p : plan.pieces) n += isExteriorDoor(plan, cat, p) ? 1 : 0;
  return n;
}

} // namespace ihb
