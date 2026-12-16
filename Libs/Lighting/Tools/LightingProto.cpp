// its_history_lighting_proto: headless look at the light and weather.
//   --dump-config              print the C++ defaults as Data/Lighting/lighting.json
//   --config <file>            read a tuned lighting.json first
//   --script                   the light script (4 seasons x every half hour, clear) as JSON for the look-dev page
//   --calendar <days> [--seed N]  each played day's weather
//   --shots                    LGT-01: the 12 shot hours (season, dawn/noon/dusk)
//   --day <d> [--seed N] [--sim-storm] [--sim-flood]
//                              one played day, hour by hour (optionally under the sim's storm / flood)
#include "ItsHistoryLighting/Lighting.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace ihl;

static std::string hex(const Rgb& c) {
  auto b = [](double v) { int x = int(v * 255.0 + 0.5); return x < 0 ? 0 : (x > 255 ? 255 : x); };
  char buf[8];
  std::snprintf(buf, sizeof buf, "#%02X%02X%02X", b(c.r), b(c.g), b(c.b));
  return buf;
}

static void printState(const LightState& s, double clock, bool json) {
  if (json) {
    std::printf("{\"hour\":%.2f,\"elev\":%.2f,\"az\":%.1f,\"sun\":%.3f,\"sunColor\":\"%s\",\"sky\":%.3f,"
                "\"fog\":%.4f,\"fogColor\":\"%s\",\"mie\":%.2f,\"cloud\":%.2f,\"exposure\":%.2f,\"night\":%.2f,"
                "\"street\":%.2f,\"windows\":%.2f,\"moon\":%.3f,\"rain\":%.2f,\"snow\":%.2f,\"wet\":%.2f,"
                "\"snowCover\":%.2f,\"fogAmt\":%.2f,\"wind\":%.2f,\"weather\":\"%s\"}",
                clock, s.sunElevDeg, s.sunAzimuthDeg, s.sunIntensity, hex(s.sunColor).c_str(), s.skyIntensity,
                s.fogDensity, hex(s.fogColor).c_str(), s.mieScale, s.cloudCover, s.exposureBias, s.nightAlpha,
                s.streetLights, s.windowLights, s.moonIntensity, s.rain, s.snow, s.wet, s.snowCover, s.fog,
                s.wind, toString(s.weather));
  } else {
    std::printf("%5.2f  elev %6.1f az %5.1f  sun %.2f %s  sky %.2f  fog %.4f %s  cloud %.2f  night %.2f  lamps %.2f"
                "  %-8s rain %.2f snow %.2f wind %.2f  wet %.2f snowCover %.2f\n",
                clock, s.sunElevDeg, s.sunAzimuthDeg, s.sunIntensity, hex(s.sunColor).c_str(), s.skyIntensity,
                s.fogDensity, hex(s.fogColor).c_str(), s.cloudCover, s.nightAlpha, s.streetLights,
                toString(s.weather), s.rain, s.snow, s.wind, s.wet, s.snowCover);
  }
}

int main(int argc, char** argv) {
  Config c = defaultConfig();
  uint64_t seed = 1;
  bool simStorm = false, simFlood = false;
  for (int i = 1; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--sim-storm")) simStorm = true;
    if (!std::strcmp(argv[i], "--sim-flood")) simFlood = true;
    if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed = std::strtoull(argv[++i], nullptr, 10);
    if (!std::strcmp(argv[i], "--config") && i + 1 < argc) {
      std::ifstream f(argv[++i], std::ios::binary);
      std::stringstream ss;
      ss << f.rdbuf();
      std::string err;
      if (!loadConfig(ss.str(), c, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 1; }
    }
  }
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    if (a == "--dump-config") { std::fputs(dumpConfig(c).c_str(), stdout); return 0; }
    if (a == "--shots") {
      for (const ProofShot& p : proofShots(c)) {
        Input in;
        in.forceSeason = int(p.season);
        in.forceWeather = int(p.weather);
        in.clockHour = p.clockHour;
        const LightState s = evaluate(c, in);
        std::printf("%-22s clock %5.2f  ", p.name.c_str(), p.clockHour);
        printState(s, p.clockHour, false);
      }
      return 0;
    }
    if (a == "--script") {
      std::printf("{\"seasons\":[");
      for (int s = 0; s < 4; ++s) {
        std::printf("%s{\"id\":\"%s\",\"noon\":%.2f,\"sunrise\":%.2f,\"sunset\":%.2f,\"hours\":[", s ? "," : "",
                    toString(Season(s)), noonClockHour(c), clockHourAtSunElevation(c, Season(s), 0, true),
                    clockHourAtSunElevation(c, Season(s), 0, false));
        for (int k = 0; k < 48; ++k) {
          Input in;
          in.forceSeason = s;
          in.forceWeather = int(Weather::Clear);
          in.clockHour = k * 0.5;
          if (k) std::printf(",");
          printState(evaluate(c, in), in.clockHour, true);
        }
        std::printf("]}");
      }
      std::printf("],\"shots\":[");
      std::vector<ProofShot> all = proofShots(c);
      for (const ProofShot& p : weatherShots(c, seed, 0)) all.push_back(p);
      bool first = true;
      for (const ProofShot& p : all) {
        Input in;
        in.worldSeed = seed;
        in.forceSeason = int(p.season);
        in.forceWeather = int(p.weather);
        in.clockHour = p.clockHour;
        std::printf("%s{\"name\":\"%s\",\"season\":\"%s\",\"state\":", first ? "" : ",", p.name.c_str(),
                    toString(p.season));
        printState(evaluate(c, in), p.clockHour, true);
        std::printf("}");
        first = false;
      }
      std::printf("]}\n");
      return 0;
    }
    if (a == "--calendar" && i + 1 < argc) {
      const int days = std::atoi(argv[++i]);
      int counts[4][int(Weather::Count)] = {};
      for (int d = 0; d < days; ++d) {
        const DayWeather w = weatherForDay(c, seed, d);
        counts[int(w.season)][int(w.type)]++;
        if (days <= 40)
          std::printf("day %3d  %-6s %-8s window %5.2f..%5.2f h after dawn  wind toward %3.0f deg\n", d,
                      toString(w.season), toString(w.type), w.start, w.end, w.windDirDeg);
      }
      for (int s = 0; s < 4; ++s) {
        std::printf("%-6s", toString(Season(s)));
        for (int w = 0; w < int(Weather::Count); ++w) std::printf("  %s %d", toString(Weather(w)), counts[s][w]);
        std::printf("\n");
      }
      return 0;
    }
    if (a == "--day" && i + 1 < argc) {
      Input in;
      in.worldSeed = seed;
      in.playedDay = std::atoll(argv[++i]);
      in.simStorm = simStorm;
      in.simFlood = simFlood;
      const DayWeather w = weatherForDay(c, seed, in.playedDay);
      std::printf("played day %lld: %s, %s%s%s\n", (long long)in.playedDay, toString(w.season), toString(w.type),
                  simStorm ? (w.season == Season::Winter ? " -> sim storm (blizzard)" : " -> sim storm") : "",
                  simFlood ? " + sim flood" : "");
      for (int k = 0; k < 48; ++k) {
        in.clockHour = c.dawnClockHour + k * 0.5;
        if (in.clockHour >= 24) in.clockHour -= 24;
        printState(evaluate(c, in), in.clockHour, false);
      }
      return 0;
    }
  }
  std::fprintf(stderr, "usage: its_history_lighting_proto [--config f] [--seed N] "
                       "(--dump-config | --script | --shots | --calendar N | --day D [--sim-storm] [--sim-flood])\n");
  return 2;
}
