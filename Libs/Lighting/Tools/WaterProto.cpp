// its_history_water_proto: headless look at the Falls and the river (LGT-05).
//   --dump-config                 print the C++ defaults as Data/Lighting/water.json
//   --config <file>               read a tuned water.json first
//   --light-config <file>         read a tuned lighting.json first
//   --water <day> [--seed N] [--flood] [--season S] [--weather W]
//                                 one played day, hour by hour (S 0..3, W a weather name)
//   --seasons                     each season at dawn, noon and dusk, clear weather
#include "ItsHistoryLighting/Water.h"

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

static bool readFile(const char* path, std::string& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

static void printWater(double clock, const LightState& l, const WaterState& w) {
  std::printf("%5.2f  %-8s rain %.2f elev %5.1f | flow %.2f level %.2f speed %.2f turb %.2f runoff %5.2f  ice %.2f/%.2f"
              " icicles %.2f  spray %.2f mist %.2f %s  rainbow %.2f  foam %.2f tint %s ripple %.2f roar %.2f\n",
              clock, toString(l.weather), l.rain, l.sunElevDeg, w.fallsFlow, w.riverLevel, w.riverSpeed, w.turbidity,
              w.runoff, w.riverIce, w.fallsIce, w.icicles, w.spray, w.mist, hex(w.mistColor).c_str(), w.rainbow,
              w.foam, hex(w.tint).c_str(), w.ripple, w.roar);
}

int main(int argc, char** argv) {
  WaterConfig wc = defaultWaterConfig();
  Config lc = defaultConfig();
  uint64_t seed = 1;
  bool flood = false;
  int forceSeason = -1, forceWeather = -1;
  for (int i = 1; i < argc; ++i) {
    std::string err, text;
    if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed = std::strtoull(argv[++i], nullptr, 10);
    else if (!std::strcmp(argv[i], "--flood")) flood = true;
    else if (!std::strcmp(argv[i], "--season") && i + 1 < argc) forceSeason = std::atoi(argv[++i]);
    else if (!std::strcmp(argv[i], "--weather") && i + 1 < argc) {
      Weather w;
      if (!weatherFromString(argv[++i], w)) { std::fprintf(stderr, "unknown weather %s\n", argv[i]); return 2; }
      forceWeather = int(w);
    } else if (!std::strcmp(argv[i], "--config") && i + 1 < argc) {
      if (!readFile(argv[++i], text) || !loadWaterConfig(text, wc, err)) {
        std::fprintf(stderr, "%s: %s\n", argv[i], err.empty() ? "unreadable" : err.c_str());
        return 1;
      }
    } else if (!std::strcmp(argv[i], "--light-config") && i + 1 < argc) {
      if (!readFile(argv[++i], text) || !loadConfig(text, lc, err)) {
        std::fprintf(stderr, "%s: %s\n", argv[i], err.empty() ? "unreadable" : err.c_str());
        return 1;
      }
    }
  }
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--dump-config") { std::fputs(dumpWaterConfig(wc).c_str(), stdout); return 0; }
    if (a == "--water" && i + 1 < argc) {
      Input in;
      in.worldSeed = seed;
      in.playedDay = std::atoll(argv[++i]);
      in.forceSeason = forceSeason;
      in.forceWeather = forceWeather;
      const DayWeather dw = weatherForDay(lc, seed, in.playedDay, forceWeather, forceSeason);
      std::printf("played day %lld: %s, %s%s\n", (long long)in.playedDay, toString(dw.season), toString(dw.type),
                  flood ? ", sim flood" : "");
      WaterInput wi = waterInputFor(in, &lc);
      wi.simFlood = flood;
      for (int k = 0; k < 48; ++k) {
        in.clockHour = lc.dawnClockHour + k * 0.5;
        if (in.clockHour >= 24) in.clockHour -= 24;
        const LightState l = evaluate(lc, in);
        printWater(in.clockHour, l, evaluateWater(wc, l, wi));
      }
      return 0;
    }
    if (a == "--seasons") {
      for (int s = 0; s < 4; ++s) {
        const double hours[] = {clockHourAtSunElevation(lc, Season(s), 3.0, true), noonClockHour(lc),
                                clockHourAtSunElevation(lc, Season(s), 3.0, false)};
        for (double hr : hours) {
          Input in;
          in.worldSeed = seed;
          in.forceSeason = s;
          in.forceWeather = int(Weather::Clear);
          in.clockHour = hr;
          const LightState l = evaluate(lc, in);
          std::printf("%-6s ", toString(Season(s)));
          printWater(hr, l, evaluateWater(wc, l, waterInputFor(in, &lc)));
        }
      }
      return 0;
    }
  }
  std::fprintf(stderr, "usage: its_history_water_proto [--config f] [--light-config f] [--seed N] "
                       "(--dump-config | --seasons | --water D [--flood] [--season S] [--weather W])\n");
  return 2;
}
