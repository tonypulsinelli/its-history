// Headless preview of the time-skip plan. IT'S HISTORY - a game by Apoth/TP.
//   its_history_cinematics_proto                    plan a 34-year gap and print it
//   its_history_cinematics_proto --gap N            any gap (0 = a causal loop)
//   its_history_cinematics_proto --run-end          nobody left to be born as
//   its_history_cinematics_proto --reduce-motion    Settings > Reduce motion
//   its_history_cinematics_proto --dump-tuning      print Data/Cinematics/timeskip.json
//   its_history_cinematics_proto --tuning FILE      plan with a tuning file
#include "ItsHistoryCinematics/TimeSkip.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

using namespace ihcine;

int main(int argc, char** argv) {
  SkipTuning tuning = defaultSkipTuning();
  int gap = 34;
  bool runEnd = false, reduce = false;
  for (int i = 1; i < argc; ++i) {
    if (!std::strcmp(argv[i], "--dump-tuning")) {
      std::fputs(tuningToJson(tuning).c_str(), stdout);
      return 0;
    } else if (!std::strcmp(argv[i], "--gap") && i + 1 < argc) {
      gap = std::atoi(argv[++i]);
    } else if (!std::strcmp(argv[i], "--run-end")) {
      runEnd = true;
    } else if (!std::strcmp(argv[i], "--reduce-motion")) {
      reduce = true;
    } else if (!std::strcmp(argv[i], "--tuning") && i + 1 < argc) {
      std::ifstream f(argv[++i], std::ios::binary);
      std::stringstream ss;
      ss << f.rdbuf();
      std::string err;
      if (!f || !applyTuningJson(ss.str(), tuning, err)) {
        std::fprintf(stderr, "tuning: %s\n", err.empty() ? "can't read file" : err.c_str());
        return 1;
      }
    } else {
      std::fprintf(stderr, "unknown argument %s\n", argv[i]);
      return 1;
    }
  }

  SkipInput in;
  in.kind = runEnd ? SkipKind::RunEnd : (gap == 0 ? SkipKind::Loop : SkipKind::Gap);
  in.fromYear = 61;
  in.toYear = 61 + gap;
  in.populationBefore = 212;
  in.populationAfter = 188;
  in.startSeason = 2;
  in.endSeason = 0;
  in.deathPlace = {4200, -1800, 0};
  in.birthPlace = {-2600, 3100, 0};
  in.townRadiusCm = 30000;
  in.reduceMotion = reduce;
  for (int k = 0; k < 8; ++k) in.headlines.push_back(SkipHeadline{100 + k, 61 + (gap * (k + 1)) / 9, 0.3 + 0.08 * ((k * 5) % 8)});
  for (int b = 0; b < 6; ++b) in.buildings.push_back(SkipBuilding{b, 0.1 * b, 0.1 * b + 0.3});

  const SkipPlan p = planTimeSkip(in, tuning);
  std::printf("kind=%s gap=%d duration=%.2fs years=%.2fs bells=%d\n",
              in.kind == SkipKind::Loop ? "loop" : (in.kind == SkipKind::RunEnd ? "run_end" : "gap"), p.gapYears,
              p.duration, p.gapYears > 0 ? yearsSeconds(tuning, p.gapYears) : 0.0, p.gapYears > 0 ? bellStrikes(p.gapYears) : 0);
  for (const Segment& s : p.beats) std::printf("  beat %-8s %6.2f .. %6.2f\n", beatName(s.beat), s.start, s.end);
  for (const HeadlineCard& c : p.cards) std::printf("  card fact=%lld year=%d %6.2f .. %6.2f\n", (long long)c.fact, c.year, c.start, c.end);
  for (const Cue& c : p.cues) std::printf("  cue %6.2f %s %d\n", c.time, c.id.c_str(), c.arg);
  std::printf("  t      beat      year  pop  season  old  echo  new  fade card  cam(x,y,z)\n");
  for (double t = 0; t <= p.duration + 1e-9; t += 0.5) {
    const SkipFrame f = sampleTimeSkip(p, t);
    std::printf("  %5.1f  %-8s  %4d  %3d  %5.2f  %4.2f  %4.2f  %4.2f  %4.2f  %3d  (%.0f, %.0f, %.0f)\n", t, beatName(f.beat),
                f.yearShown, f.populationShown, f.seasonPhase, f.oldGrade, f.echo, f.newGrade, f.fade, f.card,
                f.camera.position.x, f.camera.position.y, f.camera.position.z);
  }
  return 0;
}
