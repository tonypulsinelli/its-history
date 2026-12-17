#pragma once
// The house from the street, our side of it (a game by Apoth/TP). Owner: Interiors (INT), INT-08.
//
// Outside doors (Data/Interiors/doors.csv) and their porch lights, and the glow the Unreal module
// writes onto World art's window glass (AIHBuildingActor::SetWindowGlow, per-instance custom data
// 3 = driven, 4 = glow, 5..7 = RGB; SourceArt/World/Docs/Materials.md "Window glow"). Lighting's
// night-light model says how bright the porch is (AIHLightingAtmosphere::EvaluateHouseWindows);
// these engine-free helpers say where the lamp hangs, which way the front faces, and when a
// glow value has changed enough to write again. Same rules as Interiors.h: plain C++17, no engine
// headers, no libm transcendentals, no unordered containers.
#include "ItsHistoryInteriors/Interiors.h"

#include <string>
#include <vector>

namespace ihi {

// ---------------------------------------------------------------------------
// Doors
// ---------------------------------------------------------------------------
// The recipe's doors.csv rows, in file order (the order of AIHInteriorActor::GetDoors()).
std::vector<const Door*> recipeDoors(const Data& data, const std::string& recipe);

// Unit vector out through a wall facing `azimuth` (0 +Y, 90 +X, 180 -Y, 270 -X; doors.csv and
// windows.csv azimuths), in the actor's XY. Exact for those four; any other angle (or NaN) gives
// the front's (0, -1) and false.
bool facingVector(double azimuth, double& fx, double& fy);

// Where a door's porch light hangs, actor cm: `out` cm out from the doorway's centre on its wall
// line, `up` cm above its threshold.
struct PorchSpot {
  double x = 0, y = 0, z = 0;
};
PorchSpot porchLightSpot(const Door& door, double out, double up);

// The way the recipe's front faces, actor azimuth: its first front door's facing, or 180 (the
// street, -Y) if it has none. For Lighting's EvaluateHouseWindows FrontAzimuthDeg (in the world:
// minus the lot's yaw, as windows).
double frontAzimuth(const Data& data, const std::string& recipe);

// Cross-file checks of doors.csv (loadDir runs them; the Unreal module, which parses file by file,
// too): every door stands on its floor's outer outline (the box round that floor's rooms of the
// recipe) on the side it faces, its opening fits that wall, and every recipe that recipes.csv names
// has a front door.
bool checkDoors(const Data& data, std::string& error);

// ---------------------------------------------------------------------------
// Window glow written to World's glass
// ---------------------------------------------------------------------------
// One window's glass as written: glow strength (FIHInteriorWindow::GlassEmissive) and linear RGB
// (GlassColor).
struct GlassGlow {
  double glow = 0, r = 0, g = 0, b = 0;
};
// Whether `next` must be written: never written yet (`written` false), or the glow or any colour
// channel moved by more than `epsilon` (a NaN always counts as a change). Keeps the custom data
// writes (each dirties the instance's render state) to real changes.
bool glowNeedsWrite(bool written, const GlassGlow& last, const GlassGlow& next, double epsilon);

// What a house's glass is left at when we stop dressing it: glow 0 (driven, dark). The material
// would read "never written" (data 3 = 0) as the old every-window-lit-at-night look, but
// SetWindowGlow always sets data 3 = 1, so an undressed house goes dark until Lighting's
// night-light subsystem (UIHNightLightsSubsystem, told by SetHouseLitByInteriors(false)) writes
// its own glow on its next refresh.
GlassGlow handBackGlow();

} // namespace ihi
