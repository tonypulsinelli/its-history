// its_history_lighting_interior_proto: headless look at indoor light (LGT-08).
//   --dump-interior            print the C++ defaults as Data/Lighting/interior.json
//   --config <file>            read a tuned interior.json first
//   --interior [--room R] [--season S] [--window AZ] [--size W] [--upkeep U]
//              [--asleep-from H] [--empty] [--seed N] [--day D] [--house H]
//                              one room through a clear day, hour by hour
#include "ItsHistoryLighting/Interior.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

using namespace ihl;

static std::string hex(const Rgb& c) {
  auto b = [](double v) { int x = int(v * 255.0 + 0.5); return x < 0 ? 0 : (x > 255 ? 255 : x); };
  char buf[8];
  std::snprintf(buf, sizeof buf, "#%02X%02X%02X", b(c.r), b(c.g), b(c.b));
  return buf;
}

int main(int argc, char** argv) {
  InteriorConfig c = defaultInteriorConfig();
  InteriorInput in;
  in.occupied = true;
  int season = 1;
  double asleepFrom = 23.5, wakeAt = 6.5;
  bool run = false;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    const bool more = i + 1 < argc;
    if (a == "--config" && more) {
      std::ifstream f(argv[++i], std::ios::binary);
      std::stringstream ss;
      ss << f.rdbuf();
      std::string err;
      if (!loadInteriorConfig(ss.str(), c, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    } else if (a == "--dump-interior") {
      std::fputs(dumpInteriorConfig(c).c_str(), stdout);
      return 0;
    } else if (a == "--interior") run = true;
    else if (a == "--room" && more) {
      if (!roomKindFromString(argv[++i], in.room)) { std::fprintf(stderr, "unknown room %s\n", argv[i]); return 2; }
    } else if (a == "--season" && more) season = std::atoi(argv[++i]) & 3;
    else if (a == "--window" && more) in.windowAzimuthDeg = std::atof(argv[++i]);
    else if (a == "--size" && more) in.windowSize = std::atof(argv[++i]);
    else if (a == "--upkeep" && more) in.upkeep = std::atof(argv[++i]);
    else if (a == "--asleep-from" && more) asleepFrom = std::atof(argv[++i]);
    else if (a == "--empty") in.occupied = false;
    else if (a == "--seed" && more) in.worldSeed = std::strtoull(argv[++i], nullptr, 10);
    else if (a == "--day" && more) in.playedDay = std::atoll(argv[++i]);
    else if (a == "--house" && more) in.houseId = std::atoi(argv[++i]);
  }
  if (!run) {
    std::fprintf(stderr, "usage: its_history_lighting_interior_proto [--config f] (--dump-interior | --interior "
                         "[--room living] [--season 0..3] [--window AZ] [--size W] [--upkeep U] [--asleep-from H] "
                         "[--empty] [--seed N] [--day D] [--house H])\n");
    return 2;
  }
  const Config lc = defaultConfig();
  std::printf("%s, window %.0f deg size %.2f upkeep %.2f, %s, season %s, house %d\n", toString(in.room),
              in.windowAzimuthDeg, in.windowSize, in.upkeep, in.occupied ? "occupied" : "empty",
              toString(Season(season)), int(in.houseId));
  for (int k = 0; k < 48; ++k) {
    Input o;
    o.worldSeed = in.worldSeed;
    o.playedDay = in.playedDay;
    o.forceSeason = season;
    o.forceWeather = int(Weather::Clear);
    o.clockHour = lc.dawnClockHour + k * 0.5;
    if (o.clockHour >= 24.0) o.clockHour -= 24.0;
    in.asleep = o.clockHour >= asleepFrom || o.clockHour < wakeAt;
    const InteriorLight L = evaluateInterior(c, evaluate(lc, o), in);
    std::printf("%5.2f %s day %.3f %s patch %.2f amb %.3f  lamps %.2f %s%s cd %5.1f flick %.2f  tv %.2f  "
                "window %.2f %s  ev %+.2f\n",
                o.clockHour, in.asleep ? "z" : " ", L.daylight, hex(L.daylightColor).c_str(), L.sunPatch, L.ambient,
                L.lamps, hex(L.lampColor).c_str(), L.fluorescent ? "F" : " ", L.lampCandela, L.lampFlicker, L.tv,
                L.windowEmissive, hex(L.windowColor).c_str(), L.exposureBias);
  }
  return 0;
}
