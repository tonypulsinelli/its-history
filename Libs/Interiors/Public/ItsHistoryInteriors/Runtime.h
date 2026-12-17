#pragma once
// What the game needs to show a dressed home (a game by Apoth/TP). Owner: Interiors (INT).
//
// Small, engine-free helpers shared by the Unreal module (Game/Source/ItsHistoryInteriors,
// INT-03) and the editor blockout script (SourceArt/Interiors/Editor/ith_int_blockout.py),
// so both turn a dress() result into the same meshes and the same working lamps.
// Same rules as Interiors.h: plain C++17, no engine headers, no libm transcendentals.
#include "ItsHistoryInteriors/Interiors.h"

#include <cstddef>
#include <string>
#include <vector>

namespace ihi {

// A recipe (rooms.csv 'house') has at least one room, so dress() can place something.
bool hasRecipe(const Data& data, const std::string& recipe);

// A result's material/light parameter (params.csv name), or `fallback` if it has none.
double paramValue(const Result& r, const std::string& name, double fallback);

// ---------------------------------------------------------------------------
// Lamps
// ---------------------------------------------------------------------------
// ceiling_light, table_lamp, floor_lamp.
bool isLamp(const std::string& group);
// The stable 0..99 pick per lamp: sum of byte * (index + 1) over the slot id (the prop
// id when the placement has no slot), mod 100. Same as lamp_on() in ith_int_blockout.py.
int lampKey(const Placement& p);
// Whether a lamp still works and is on: `lights` is the Lights param (share of lamps
// working, 0 in an empty house). Knocked-over lamps are never lit.
bool lampOn(const Placement& p, double lights);
// Height (actor cm, absolute) of a lit lamp's bulb: 80% up a table or floor lamp,
// 10 cm under a ceiling light's base. `h` is the prop's height.
double lampLightZ(const Placement& p, double h);
// Indices into r.placements of the lamps that are on, in placement order, at most
// `cap` (cap <= 0: none).
std::vector<std::size_t> litLamps(const Result& r, int cap);

// ---------------------------------------------------------------------------
// Mesh pose
// ---------------------------------------------------------------------------
// How to put a mesh for a placement, in the placement's own frame: the engine
// rotates `forward` by the placement's yaw (0 = +X, 90 = +Y), adds it to (x, y),
// sets z to p.z + `up`, and rotates the mesh by (pitch, yaw) and scales it.
//
// Two kinds of mesh:
//  - prop mesh (INT-02, SM_INT_<propId>): pivot at the footprint centre, base at
//    z = 0, front +X, width along Y, depth along X, height up; scale 1.
//  - centred box (the engine's 100 cm cube): pivot at its centre; scaled to the
//    prop's d x w x h (as box_transform in ith_int_blockout.py).
// Knocked over (tilt 90) = pitch -90, fallen onto its front: its height lies
// along the facing and its depth is how tall it lies, so the base is raised by
// d / 2. The dresser already moved (x, y) to the centre of the fallen box, so a
// base-pivot mesh is also moved back by h / 2 along the facing.
struct MeshPose {
  double forward = 0;    // cm along the placement's facing
  double up = 0;         // cm above p.z
  double pitch = 0;      // degrees (Unreal pitch)
  double sx = 1, sy = 1, sz = 1;
};
MeshPose meshPose(const Placement& p, const Prop& prop, bool centredBox);

} // namespace ihi
