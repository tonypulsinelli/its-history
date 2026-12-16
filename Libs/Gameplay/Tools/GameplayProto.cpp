// Headless gameplay prototype. IT'S HISTORY - a game by Apoth/TP.
//
//   its_history_gameplay_proto                 life-length table + one played day per stage
//   its_history_gameplay_proto --config F      same, with Data/Gameplay JSON loaded over the defaults
//   its_history_gameplay_proto --dump-config   print the defaults as JSON (Data/Gameplay/gameplay.json)
//   its_history_gameplay_proto --seed N        person seed for the day traces (default 1)
#include "ItsHistoryGameplay/Gameplay.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

using namespace ihg;

static const double kSecPerSimDay[3] = {12.0 * 3600 / (80 * 364.0), 18.0 * 3600 / (80 * 364.0),
                                        24.0 * 3600 / (80 * 364.0)};
static const char* kPreset[3] = {"Brisk", "Standard", "Unhurried"};
static const double kPresetHours[3] = {12, 18, 24};

static void lifeTable(const GameplayConfig& cfg) {
  const LifeModel life;
  std::printf("Life length for an 80-year life (real hours)\n");
  std::printf("%-10s %8s %10s %10s %10s %12s\n", "preset", "raw", "lean-back", "skipper", "scale", "calibrated");
  for (int p = 0; p < 3; ++p) {
    GameplayConfig c = cfg;
    c.pacing.normalScale = 1.0;
    const double raw = kPresetHours[p];
    const LifeEstimate lean = estimateLife(c, life, kSecPerSimDay[p], 80, PlayStyle::LeanBack);
    const LifeEstimate skip = estimateLife(c, life, kSecPerSimDay[p], 80, PlayStyle::Skipper);
    const double scale = calibrateNormalScale(c, life, kSecPerSimDay[p], 80, raw);
    c.pacing.normalScale = scale;
    const LifeEstimate cal = estimateLife(c, life, kSecPerSimDay[p], 80, PlayStyle::LeanBack);
    const LifeEstimate calSkip = estimateLife(c, life, kSecPerSimDay[p], 80, PlayStyle::Skipper);
    std::printf("%-10s %8.1f %10.1f %10.1f %10.2f %6.1f/%5.1f\n", kPreset[p], raw, lean.realHours, skip.realHours,
                scale, cal.realHours, calSkip.realHours);
  }
  GameplayConfig c = cfg;
  const SeasonClock clock(c.clock);
  std::printf("\nStandard: one played hour at Normal = %.1f real s (raw), one played day = %.1f real min (raw)\n",
              clock.realSecondsPerPlayedHour(kSecPerSimDay[1]),
              clock.realSecondsPerPlayedHour(kSecPerSimDay[1]) * 24 / 60);
  std::printf("calibrated column = lean-back / skipper at the scale that makes lean-back hit the preset\n\n");
}

// Plays one played day for a stage with Autopilot and the pacing director, and
// prints what the character does each hour.
static void traceDay(const GameplayConfig& cfg, Stage stage, double age, uint64_t seed) {
  const SeasonClock clock(cfg.clock);
  Needs needs;
  const bool enrolled = age >= 5 && age < 18;
  const bool employed = age >= 18 && age < 65;
  const Obligation ob = obligationFor(cfg, stage, enrolled, employed);
  const int64_t playedDay = int64_t(age * clock.playedDaysPerYear());
  std::printf("-- %s, age %.0f, %s %s --\n", toString(stage), age, toString(clock.at(clock.firstSimDay(playedDay)).season),
              ob.kind == ObligationKind::School ? "(school)" : ob.kind == ObligationKind::Work ? "(work)" : "");
  std::string doing;
  double left = 0;
  const ActivityDef* cur = nullptr;
  double calm = 0;
  for (int h = 0; h < 24; ++h) {
    const double clockHour = cfg.clock.dawnHour + h;
    const double ch = clockHour >= 24 ? clockHour - 24 : clockHour;
    Activity act = Activity::Awake;
    DrainScale drain;
    if (ob.covers(ch)) {
      act = Activity::Working;
      doing = ob.kind == ObligationKind::School ? "at school (head down)" : "at work (head down)";
      cur = nullptr;
      const StanceDef* st = cfg.stance(Stance::HeadDown);
      drain.scale[size_t(Need::Energy)] = st->energyDrain;
      drain.scale[size_t(Need::Fun)] = st->funDrain;
    } else if (left <= 0) {
      AutopilotContext ctx;
      ctx.stage = stage;
      ctx.clockHour = ch;
      ctx.companyNearby = ch >= 17 && ch < 22;
      ctx.familyHome = ch >= 17 && ch < 20;
      cur = autopilotPick(cfg, clock, needs, ctx);
      left = cur ? cur->hours : 1.0;
      if (cur && cur->sleep && clock.isNight(stage, ch)) left = clock.hoursUntilWake(stage, ch);
      doing = cur ? cur->label : "idle";
      if (cur && !cur->moodlet.empty()) needs.addMoodlet(cfg, cur->moodlet);
    }
    if (cur && cur->sleep) act = Activity::Asleep;
    PacingInput pi;
    pi.stage = stage;
    pi.activity = act;
    pi.mood = needs.band(cfg);
    pi.calmHours = calm;
    const PacingOutput po = direct(cfg.pacing, pi);
    std::printf("  %5.0f:00  %-24s mood %-9s speed %-6s%s\n", ch, doing.c_str(), toString(needs.band(cfg)),
                toString(po.speed), po.offerSkip ? "  [Skip ahead]" : "");
    needs.tick(cfg, stage, 1.0, ob.covers(ch) ? nullptr : cur, ob.covers(ch) ? &drain : nullptr);
    left -= 1.0;
    calm = act == Activity::Awake ? calm + 1 : 0;
  }
  if (ob.kind != ObligationKind::None) {
    SeasonInput in;
    in.stance = Stance::HeadDown;
    in.moodModifier = needs.modifier(cfg);
    in.personSeed = seed;
    in.seasonIndex = playedDay;
    const double p = seasonPerformance(cfg, in);
    std::printf("  season performance %.2f, grade %c\n", p, grade(cfg.career, p));
  }
  std::printf("\n");
}

int main(int argc, char** argv) {
  GameplayConfig cfg = defaultGameplayConfig();
  uint64_t seed = 1;
  bool dump = false;
  for (int i = 1; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--dump-config")) dump = true;
    else if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) {
      // Whole decimal number only, like the sim run (QA-LF-GPL): "abc" is not seed 0.
      const char* v = argv[++i];
      char* end = nullptr;
      errno = 0;
      const unsigned long long n = std::strtoull(v, &end, 10);
      if (*v < '0' || *v > '9' || errno == ERANGE || *end != '\0') {
        std::fprintf(stderr, "bad --seed %s\n", v);
        return 2;
      }
      seed = uint64_t(n);
    }
    else if (!std::strcmp(argv[i], "--config") && i + 1 < argc) {
      std::ifstream f(argv[++i], std::ios::binary);
      std::stringstream ss;
      ss << f.rdbuf();
      std::string err;
      if (!f || !applyGameplayJson(ss.str(), cfg, err)) {
        std::fprintf(stderr, "config: %s\n", err.empty() ? "can't read file" : err.c_str());
        return 2;
      }
    } else {
      std::fprintf(stderr, "usage: %s [--config F] [--seed N] [--dump-config]\n", argv[0]);
      return 2;
    }
  }
  const std::string bad = validate(cfg);
  if (!bad.empty()) { std::fprintf(stderr, "invalid config: %s\n", bad.c_str()); return 2; }
  if (dump) { std::fputs(gameplayConfigToJson(cfg).c_str(), stdout); return 0; }
  std::printf("IT'S HISTORY gameplay prototype - a game by Apoth/TP\n\n");
  lifeTable(cfg);
  traceDay(cfg, Stage::Child, 9, seed);
  traceDay(cfg, Stage::Adult, 34, seed);
  traceDay(cfg, Stage::Elder, 72, seed);
  return 0;
}
