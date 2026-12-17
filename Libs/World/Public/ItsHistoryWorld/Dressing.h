// Street dressing at runtime (World art, WLD-10). A game by Apoth/TP.
//
// Reads Data/World/dressing_town.txt (written by SourceArt/World/Tools/dressgen.py --runtime) and
// answers which kit props exist for a town state: every placement carries optional visibility
// bands for town upkeep (0..1) and its lot's building Wear (0..100), each [lo, hi) with open ends.
// Plain C++17: no engine headers, exceptions, RTTI or third-party code (sim-core rules).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace ihw {

// Layers, as dressgen names them (Data/World/street_dressing.json). Bit i = layer i.
enum Layer : uint32_t {
    kSurface = 1u << 0, kLighting = 1u << 1, kUtility = 1u << 2, kTraffic = 1u << 3, kTransit = 1u << 4,
    kFurniture = 1u << 5, kParking = 1u << 6, kClutter = 1u << 7, kLot = 1u << 8, kTrees = 1u << 9,
    kAllLayers = (1u << 10) - 1u,
};
// Bit for a layer name; 0 for an unknown name.
uint32_t layerBit(const std::string& name);

struct Mesh {
    std::string name;   // kit mesh, /Game/ItsHistory/World/Kit/<name>
    uint32_t layer = 0; // one Layer bit
};

struct Band {
    bool hasLo = false, hasHi = false;
    float lo = 0.f, hi = 0.f;
    bool contains(float v) const { return (!hasLo || v >= lo) && (!hasHi || v < hi); }
    bool open() const { return !hasLo && !hasHi; }
};

struct Placement {
    uint32_t mesh = 0;
    float location[3] = {0.f, 0.f, 0.f};   // cm, UE axes, kit pivot (bottom-left-back)
    float rotation[3] = {0.f, 0.f, 0.f};   // pitch, yaw, roll in degrees
    float scale[3] = {1.f, 1.f, 1.f};
    float wearBias = 0.f;                  // per-instance custom data 0 (added to the master's Wear)
    float tint = 0.f;                      // custom data 1
    float failsBelow = 0.f;                // custom data 2
    Band upkeep;                           // town upkeep 0..1
    Band lotWear;                          // its lot's building Wear 0..100
    int32_t lot = -1;                      // index into Dressing::lots, -1 = street prop
};

struct Dressing {
    std::string scope;
    float previewUpkeep = 0.7f, previewLotWear = 15.f;
    std::vector<Mesh> meshes;
    std::vector<std::string> lots;         // lot addresses ("2 Church Lane"), sorted
    std::vector<Placement> placements;
};

// Parses the whole file. False (with a message naming the line) on any malformed line.
bool parse(const std::string& text, Dressing& out, std::string& error);

// Does the placement exist at this town state? lotWear is its lot's building Wear 0..100
// (ignored for street props).
bool visible(const Placement& p, float upkeep, float lotWear);

// Wear the runtime writes into custom data 0 for one placement: street props age with the town,
// saturate((1 - upkeep) * townWearGain + wearBias) (Data/World/street_dressing.json contract);
// trees (M_ITH_Foliage already folds town upkeep in itself) get the bias alone.
float instanceWear(const Dressing& d, const Placement& p, float upkeep);
constexpr float kTownWearGain = 0.9f;

// Placement indices to show, grouped by mesh (result[mesh index]), in file order.
// lotWear[i] = Wear 0..100 of Dressing::lots[i]; a missing or negative entry uses previewLotWear.
std::vector<std::vector<uint32_t>> select(const Dressing& d, float upkeep, const std::vector<float>& lotWear,
                                          uint32_t layers = kAllLayers);

} // namespace ihw
