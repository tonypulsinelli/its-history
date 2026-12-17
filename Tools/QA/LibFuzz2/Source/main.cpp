// qa_libfuzz2: deterministic edge-input drivers for Libs/Gameplay, Libs/NPC,
// Libs/Build, Libs/UI and Libs/Animation (It's History, a game by Apoth/TP).
//
//   qa_libfuzz2 [--lib all|gameplay|npc|build|ui|animation] [--seed S] [--scale N]
//
// Prints FAIL for a new problem (exit 1) and KNOWN for a filed finding (exit 0).
#include "Common.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

int main(int argc, char** argv) {
  std::string lib = "all";
  uint64_t seed = 1;
  int scale = 1;
  for (int i = 1; i < argc; ++i) {
    const bool more = i + 1 < argc;
    if (!std::strcmp(argv[i], "--lib") && more) lib = argv[++i];
    else if (!std::strcmp(argv[i], "--seed") && more) seed = std::strtoull(argv[++i], nullptr, 10);
    else if (!std::strcmp(argv[i], "--scale") && more) scale = std::atoi(argv[++i]);
    else {
      std::fprintf(stderr, "usage: %s [--lib all|gameplay|npc|build|ui|animation] [--seed S] [--scale N]\n", argv[0]);
      return 2;
    }
  }
  if (scale < 1) scale = 1;
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
  int fails = 0;
  bool any = false;
  struct Driver { const char* name; int (*fn)(uint64_t, int); };
  const Driver drivers[] = {{"gameplay", qa::runGameplay}, {"npc", qa::runNpc}, {"build", qa::runBuild},
                            {"ui", qa::runUi}, {"animation", qa::runAnimation}};
  for (const Driver& d : drivers) {
    if (lib != "all" && lib != d.name) continue;
    any = true;
    std::printf("== %s (seed %llu, scale %d)\n", d.name, (unsigned long long)seed, scale);
    fails += d.fn(seed, scale);
  }
  if (!any) { std::fprintf(stderr, "unknown --lib %s\n", lib.c_str()); return 2; }
  std::printf("%s: %d new failure(s)\n", fails ? "QA LIBFUZZ2 FAILED" : "QA LIBFUZZ2 PASSED", fails);
  return fails ? 1 : 0;
}
