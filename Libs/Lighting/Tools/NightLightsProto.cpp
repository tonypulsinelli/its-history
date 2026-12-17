// its_history_nightlights_proto: headless look at the night lights (LGT-06).
//   --dump-config            print the C++ defaults as Data/Lighting/nightlights.json
//   --evening [--season S] [--upkeep U] [--seed N] [--day D]
//                            hour by hour from 16:00 to 08:00: lamps 0..7 and houses 0..3
#include "ItsHistoryLighting/NightLights.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace ihl;

int main(int argc, char** argv) {
  bool dump = false, evening = false;
  int season = 2;
  double upkeep = 1.0;
  uint64_t seed = 1;
  long long day = 2;
  for (int i = 1; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--dump-config")) dump = true;
    else if (!std::strcmp(argv[i], "--evening")) evening = true;
    else if (!std::strcmp(argv[i], "--season") && i + 1 < argc) season = std::atoi(argv[++i]);
    else if (!std::strcmp(argv[i], "--upkeep") && i + 1 < argc) upkeep = std::atof(argv[++i]);
    else if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed = std::strtoull(argv[++i], nullptr, 10);
    else if (!std::strcmp(argv[i], "--day") && i + 1 < argc) day = std::atoll(argv[++i]);
  }
  const NightLightConfig c = defaultNightLightConfig();
  if (dump) {
    std::fputs(dumpNightLightConfig(c).c_str(), stdout);
    return 0;
  }
  if (!evening) {
    std::fprintf(stderr, "usage: %s --dump-config | --evening [--season S] [--upkeep U] [--seed N] [--day D]\n", argv[0]);
    return 2;
  }
  const Config light = defaultConfig();
  const InteriorConfig interior = defaultInteriorConfig();
  for (int q = 0; q <= 64; ++q) {
    const double clock = 16.0 + q * 0.25;
    Input in;
    in.worldSeed = seed;
    in.playedDay = day;
    in.clockHour = clock >= 24.0 ? clock - 24.0 : clock;
    in.forceSeason = season;
    in.forceWeather = 0;
    const LightState l = evaluate(light, in);
    std::printf("%5.2f street %.2f night %.2f | lamps", in.clockHour, l.streetLights, l.nightAlpha);
    for (int id = 0; id < 8; ++id) {
      StreetLampInput s;
      s.lampId = id;
      s.upkeep = upkeep;
      s.worldSeed = seed;
      s.playedDay = day;
      const StreetLamp lamp = evaluateStreetLamp(c, light, l, s);
      std::printf(" %s", lamp.dead ? " dead" : (lamp.cycling ? " cyc " : ""));
      if (!lamp.dead) std::printf("%.2f", lamp.level);
    }
    std::printf(" | houses");
    for (int h = 0; h < 4; ++h) {
      HouseWindowsInput w;
      w.houseId = h;
      w.occupied = h != 3;
      w.asleep = in.clockHour < 6.0 || in.clockHour >= 23.0;
      w.upkeep = upkeep;
      w.worldSeed = seed;
      w.playedDay = day;
      const HouseWindows hw = evaluateHouseWindows(c, interior, l, w);
      std::printf(" [%.2f x%.2f tv%.2f porch%.2f]", hw.litShare, hw.emissive, hw.tv, hw.porch);
    }
    std::printf("\n");
  }
  return 0;
}
