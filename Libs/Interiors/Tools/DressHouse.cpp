// Dresses the proof cases (Proof.h: House A's three lives, then the storefront, diner and
// school) and prints what a visitor would find (a game by Apoth/TP). Owner: Interiors (INT).
//
//   its_history_interiors_dress                    # read every look
//   its_history_interiors_dress --write DIR        # write DIR/<recipe>_<look>.json (Unreal reads these)
//   its_history_interiors_dress --check DIR        # fail if DIR's files are stale (ctest runs this)
//   its_history_interiors_dress --data DIR ...     # another Data/Interiors
#include "ItsHistoryInteriors/Interiors.h"
#include "Proof.h"

#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#ifndef IHI_DATA_DIR
#define IHI_DATA_DIR "Data/Interiors"
#endif

namespace {

bool readAll(const std::string& path, std::string& out) {
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (f == nullptr) return false;
  char buf[4096];
  size_t n = 0;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
  std::fclose(f);
  return true;
}

bool writeAll(const std::string& path, const std::string& text) {
  std::FILE* f = std::fopen(path.c_str(), "wb");
  if (f == nullptr) return false;
  bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
  return std::fclose(f) == 0 && ok;
}

void story(const ihi::Data& data, const ihi::proof::Case& c, const ihi::Result& r) {
  std::printf("\n== %s %s: Wear %.0f, stage %s, look %s%s\n", c.house.recipe.c_str(), c.name.c_str(), c.house.wear,
              r.stage.c_str(), r.look.c_str(), c.house.occupants.empty() ? " (nobody here)" : "");
  std::printf("   tags:");
  for (const std::string& t : r.tags) std::printf(" %s", t.c_str());
  std::printf("\n   params:");
  for (const ihi::ParamValue& p : r.params) std::printf(" %s=%.2f", p.name.c_str(), p.value);
  int furniture = 0, clutter = 0, records = 0, tipped = 0, covered = 0, echo = 0;
  std::map<std::string, int> byGroup;
  for (const ihi::Placement& p : r.placements) {
    if (p.kind == ihi::Kind::Furniture) ++furniture;
    if (p.kind == ihi::Kind::Clutter) {
      ++clutter;
      ++byGroup[p.group];
    }
    if (p.kind == ihi::Kind::Record) ++records;
    if (p.tilt) ++tipped;
    if (p.covered) ++covered;
    if (p.echo) ++echo;
  }
  std::printf("\n   %d furniture (%d carried off, %d knocked over, %d under sheets), %d clutter, %d records, %d Echo\n",
              furniture, r.taken, tipped, covered, clutter, records, echo);
  std::printf("   clutter:");
  for (const auto& g : byGroup) std::printf(" %s x%d", g.first.c_str(), g.second);
  std::printf("\n");
  for (const ihi::Placement& p : r.placements) {
    if (p.kind == ihi::Kind::Clutter && !p.echo) continue;
    const ihi::Prop* prop = data.prop(p.prop);
    const ihi::Room* room = data.room(c.house.recipe, p.room);
    std::printf("   - %-14s %s%s%s%s%s\n", room ? room->label.c_str() : p.room.c_str(), prop ? prop->label.c_str() : p.prop.c_str(),
                p.tilt ? " (knocked over)" : "", p.covered ? " (under a dust sheet)" : "",
                p.hidden ? " (tucked away)" : "", p.echo ? " [Echo]" : "");
  }
}

} // namespace

int main(int argc, char** argv) {
  std::string dataDir = IHI_DATA_DIR, writeDir, checkDir;
  for (int i = 1; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--data") && i + 1 < argc) dataDir = argv[++i];
    else if (!std::strcmp(argv[i], "--write") && i + 1 < argc) writeDir = argv[++i];
    else if (!std::strcmp(argv[i], "--check") && i + 1 < argc) checkDir = argv[++i];
    else {
      std::fprintf(stderr, "usage: %s [--data DIR] [--write DIR | --check DIR]\n", argv[0]);
      return 2;
    }
  }
  ihi::Data data;
  std::string error;
  if (!ihi::loadDir(dataDir, data, error)) {
    std::fprintf(stderr, "%s\n", error.c_str());
    return 1;
  }
  int stale = 0;
  for (const ihi::proof::Case& c : ihi::proof::cases()) {
    ihi::Result r = ihi::dress(data, c.house);
    std::string json = ihi::toJson(r, c.house);
    std::string file = c.house.recipe + "_" + c.name + ".json";
    if (!writeDir.empty()) {
      if (!writeAll(writeDir + "/" + file, json)) {
        std::fprintf(stderr, "cannot write %s/%s\n", writeDir.c_str(), file.c_str());
        return 1;
      }
    } else if (!checkDir.empty()) {
      std::string old;
      if (!readAll(checkDir + "/" + file, old) || old != json) {
        std::printf("STALE %s/%s: run its_history_interiors_dress --write %s\n", checkDir.c_str(), file.c_str(),
                    checkDir.c_str());
        ++stale;
      }
    } else {
      story(data, c, r);
    }
    std::printf("Interior hash %s_%s %016" PRIx64 "\n", c.house.recipe.c_str(), c.name.c_str(), ihi::resultHash(r, c.house));
  }
  return stale ? 1 : 0;
}
