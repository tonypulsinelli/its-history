// Edge inputs for Libs/Cinematics (the time-skip plan, sampling, cues, tuning JSON).
#include "Common.h"

#include "ItsHistoryCinematics/TimeSkip.h"

using namespace ihcine;

namespace {

const std::vector<qa::Known> kKnown = {
    {"CIN-1", "NaN times: liftPose(s=NaN) returns a NaN camera; planTimeSkip(preRollSeconds=NaN) sets liftSkipped NaN and "
              "drops the whole Lift beat; sampleTimeSkip(plan, NaN) converts NaN to int (UB). std::min/std::max let NaN through"},
    {"CIN-2", "loop skip: the camera snaps back at Loop -> Descend; the Loop beat pushes 8% toward the target, Descend "
              "restarts from the un-pushed liftFrom (TimeSkip.cpp Beat::Descend uses p.liftFrom)"},
    {"CIN-3", "bellStrikes(gapYears) overflows int (gapYears + 5) near INT_MAX, and planTimeSkip's gap "
              "(toYear - fromYear) overflows for far-apart years: UB"},
    {"CIN-4", "applyTuningJson accepts trailing text after the closing brace (\"{} junk\" is OK)"},
    {"CIN-5", "with seasonYearsCap not a whole number the seasons no longer land on the birth season"},
    {"CIN-6", "SkipKind::Gap with toYear <= fromYear (gap 0, or a negative gap clamped to 0): the grade cuts from the old "
              "life's to the new life's in one frame at Lift -> Title (Title assumes years rolled)"},
};

double len(const Vec3& a, const Vec3& b) {
  const double dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
  return std::sqrt(dx * dx + dy * dy + dz * dz);
}
bool finiteV(const Vec3& v) { return qa::finite(v.x) && qa::finite(v.y) && qa::finite(v.z); }
bool finitePose(const CameraPose& p) {
  return finiteV(p.position) && finiteV(p.target) && qa::finite(p.fovDeg) && qa::finite(p.fstop) && qa::finite(p.focusCm);
}

SkipInput randomInput(qa::SplitMix& rng, SkipKind kind, int gap) {
  SkipInput in;
  in.kind = kind;
  in.fromYear = rng.irange(1900, 2100);
  in.toYear = in.fromYear + gap;
  in.populationBefore = rng.irange(0, 400);
  in.populationAfter = rng.irange(0, 400);
  const int seasons[] = {0, 1, 2, 3, -1, 4, 7, -13, 1000};
  in.startSeason = seasons[rng.next() % 9];
  in.endSeason = seasons[rng.next() % 9];
  const int nh = int(rng.next() % 4 == 0 ? rng.irange(0, 300) : rng.irange(0, 6));
  for (int i = 0; i < nh; ++i) {
    SkipHeadline hl;
    hl.fact = int64_t(rng.next() % 1000) - 10;
    hl.year = in.fromYear + rng.irange(-3, gap > 0 ? gap + 3 : 3);
    hl.significance = rng.next() % 7 == 0 ? rng.edgy(0, 1) : rng.unit();
    if (std::isnan(hl.significance)) hl.significance = 0.5;  // NaN breaks any sort's ordering by definition
    in.headlines.push_back(hl);
  }
  const int nb = int(rng.next() % 5 == 0 ? rng.irange(0, 2000) : rng.irange(0, 8));
  for (int i = 0; i < nb; ++i) {
    SkipBuilding b;
    b.id = i % 3 == 0 ? qa::edgeInts()[size_t(i) % qa::edgeInts().size()] : rng.irange(-5, 100000);
    b.wearBefore = rng.unit();
    b.wearAfter = rng.unit();
    in.buildings.push_back(b);
  }
  const double R = rng.next() % 6 == 0 ? 1e9 : 30000;
  in.townCentre = {rng.range(-R, R), rng.range(-R, R), rng.range(-1000, 1000)};
  in.deathPlace = rng.next() % 5 == 0 ? in.townCentre : Vec3{rng.range(-R, R), rng.range(-R, R), rng.range(0, 500)};
  in.birthPlace = rng.next() % 5 == 0 ? in.deathPlace : Vec3{rng.range(-R, R), rng.range(-R, R), rng.range(0, 500)};
  const double radii[] = {30000, 0, 1, 1e7, 5000};
  in.townRadiusCm = radii[rng.next() % 5];
  in.hasStartPose = rng.next() & 1;
  if (in.hasStartPose) {
    in.startPose.position = {in.deathPlace.x + rng.range(-3000, 3000), in.deathPlace.y + rng.range(-3000, 3000),
                             in.deathPlace.z + rng.range(50, 2000)};
    in.startPose.target = in.deathPlace;
    in.startPose.fovDeg = rng.range(20, 90);
  }
  const double rolls[] = {0, 0.5, 1.4, 2.5, 100, -1, 1e300};
  in.preRollSeconds = rolls[rng.next() % 7];
  in.reduceMotion = rng.next() % 4 == 0;
  return in;
}

void checkPlan(qa::Harness& h, const SkipInput& in, const SkipTuning& t, const char* tag) {
  const SkipPlan p = planTimeSkip(in, t);
  char id[200];
  std::snprintf(id, sizeof id, "%s kind=%d years %d->%d heads=%zu bld=%zu preRoll=%g rm=%d startPose=%d", tag, int(in.kind),
                in.fromYear, in.toYear, in.headlines.size(), in.buildings.size(), in.preRollSeconds, int(in.reduceMotion),
                int(in.hasStartPose));

  h.check(qa::finite(p.duration) && p.duration >= 0, "plan.duration", nullptr, "%s: duration %g", id, p.duration);
  h.check(p.gapYears >= 0 && (in.kind != SkipKind::Loop || p.gapYears == 0), "plan.gap", nullptr, "%s: gap %d", id, p.gapYears);
  // Beats in order, contiguous, covering [0, duration], in the documented shape.
  bool contiguous = !p.beats.empty() && p.beats.front().start == 0 && p.beats.back().end == p.duration;
  for (size_t i = 0; i < p.beats.size(); ++i) {
    contiguous = contiguous && p.beats[i].end >= p.beats[i].start;
    if (i) contiguous = contiguous && p.beats[i].start == p.beats[i - 1].end;
  }
  h.check(contiguous, "plan.beatsCover", nullptr, "%s: beats do not cover [0, duration]", id);
  std::string shape;
  for (const Segment& s : p.beats) shape += std::string(beatName(s.beat)) + " ";
  const char* want = in.kind == SkipKind::Loop ? "loop descend "
                     : in.kind == SkipKind::RunEnd ? (p.gapYears > 0 ? "lift years title epilogue " : "lift title epilogue ")
                                                    : (p.gapYears > 0 ? "lift years title descend " : "lift title descend ");
  h.check(shape == want, "plan.shape", nullptr, "%s: beats '%s' want '%s'", id, shape.c_str(), want);
  // Cues: in time order, inside the plan.
  for (size_t i = 0; i < p.cues.size(); ++i) {
    h.check(p.cues[i].time >= 0 && p.cues[i].time <= p.duration, "plan.cueInside", nullptr, "%s: cue %s at %g of %g", id,
            p.cues[i].id.c_str(), p.cues[i].time, p.duration);
    if (i) h.check(p.cues[i].time >= p.cues[i - 1].time, "plan.cueOrder", nullptr, "%s: cues out of order", id);
  }
  // Cards: at most maxCards, one per year, in the gap, in order, not overlapping, before the title.
  h.check(int(p.cards.size()) <= std::max(0, t.maxCards), "plan.maxCards", nullptr, "%s: %zu cards", id, p.cards.size());
  for (size_t i = 0; i < p.cards.size(); ++i) {
    const HeadlineCard& c = p.cards[i];
    h.check(c.year >= p.fromYear && c.year <= p.toYear && c.headline >= 0 && size_t(c.headline) < in.headlines.size(),
            "plan.cardYear", nullptr, "%s: card %zu year %d", id, i, c.year);
    h.check(c.end > c.start && c.end <= p.titleStart + 1e-9, "plan.cardWindow", nullptr, "%s: card %zu [%g, %g] title %g", id, i,
            c.start, c.end, p.titleStart);
    if (i)
      h.check(c.start >= p.cards[i - 1].end && c.year > p.cards[i - 1].year, "plan.cardOrder", nullptr,
              "%s: card %zu overlaps or repeats a year", id, i);
  }
  int headlineCues = 0, bells = 0;
  for (const Cue& c : p.cues) {
    headlineCues += c.id == "skip.headline";
    bells += c.id == "skip.bell";
  }
  h.check(headlineCues == int(p.cards.size()), "plan.cardCues", nullptr, "%s: %d headline cues for %zu cards", id, headlineCues,
          p.cards.size());
  if (p.gapYears > 0) h.check(bells >= 1 && bells <= 8, "plan.bells", nullptr, "%s: %d bells", id, bells);
  for (size_t i = 1; i < p.yearKeys.size(); ++i)
    h.check(p.yearKeys[i].t >= p.yearKeys[i - 1].t && p.yearKeys[i].progress >= p.yearKeys[i - 1].progress, "plan.yearKeys",
            nullptr, "%s: year key %zu goes backwards", id, i);
  h.check(p.buildings.size() == in.buildings.size(), "plan.buildings", nullptr, "%s: %zu tracks for %zu buildings", id,
          p.buildings.size(), in.buildings.size());
  if (!qa::finite(p.duration) || p.beats.empty()) return;

  // cuesBetween partitions the cues.
  {
    const size_t total = cuesBetween(p, -1, p.duration).size();
    size_t parts = 0;
    double t0 = -1;
    for (int k = 1; k <= 37; ++k) {
      const double t1 = k == 37 ? p.duration : p.duration * k / 37.0;
      parts += cuesBetween(p, t0, t1).size();
      t0 = t1;
    }
    h.check(total == p.cues.size() && parts == total, "cuesBetween.partition", nullptr, "%s: %zu cues, whole %zu, parts %zu", id,
            p.cues.size(), total, parts);
  }

  // Frames.
  const int N = 400;
  double prevProg = -1, prevSeq = -1;
  int prevYear = std::numeric_limits<int>::min();
  for (int k = -2; k <= N + 2; ++k) {
    const double tt = p.duration * double(k) / N;
    const SkipFrame f = sampleTimeSkip(p, tt);
    const double sum = f.oldGrade + f.echo + f.newGrade;
    h.check(qa::in01(f.oldGrade) && qa::in01(f.echo) && qa::in01(f.newGrade) && std::fabs(sum - 1) < 1e-9, "frame.grades", nullptr,
            "%s t=%g: old %g echo %g new %g", id, tt, f.oldGrade, f.echo, f.newGrade);
    h.check(qa::in01(f.beatAlpha) && qa::in01(f.sequenceAlpha) && qa::in01(f.yearsProgress) && qa::in01(f.fade) &&
                qa::in01(f.cardAlpha),
            "frame.alphas", nullptr, "%s t=%g: beat %g seq %g years %g fade %g card %g", id, tt, f.beatAlpha, f.sequenceAlpha,
            f.yearsProgress, f.fade, f.cardAlpha);
    h.check(f.time >= 0 && f.time <= p.duration, "frame.timeClamped", nullptr, "%s: sample(%g).time = %g", id, tt, f.time);
    h.check(f.seasonPhase >= 0 && f.seasonPhase < 4, "frame.season", nullptr, "%s t=%g: seasonPhase %g", id, tt, f.seasonPhase);
    h.check(f.yearShown >= p.fromYear && f.yearShown <= p.toYear, "frame.year", nullptr, "%s t=%g: year %d", id, tt, f.yearShown);
    h.check(f.card >= -1 && f.card < int(p.cards.size()), "frame.card", nullptr, "%s t=%g: card %d", id, tt, f.card);
    h.check(finitePose(f.camera), "frame.camera", nullptr, "%s t=%g: camera not finite", id, tt);
    h.check(f.yearsProgress >= prevProg && f.sequenceAlpha >= prevSeq && f.yearShown >= prevYear, "frame.monotonic", nullptr,
            "%s t=%g: progress %g after %g, year %d after %d", id, tt, f.yearsProgress, prevProg, f.yearShown, prevYear);
    prevProg = f.yearsProgress;
    prevSeq = f.sequenceAlpha;
    prevYear = f.yearShown;
  }
  const SkipFrame end = sampleTimeSkip(p, p.duration);
  h.check(end.beat == Beat::Done || p.duration == 0, "frame.done", nullptr, "%s: last frame beat %s", id, beatName(end.beat));
  if (in.kind != SkipKind::Loop) h.check(end.yearShown == p.toYear, "frame.endYear", nullptr, "%s: ends on %d", id, end.yearShown);
  if (p.gapYears > 0) {
    const double s = sampleTimeSkip(p, p.titleStart).seasonPhase;
    const bool whole = t.seasonYearsCap == std::floor(t.seasonYearsCap) || p.gapYears <= t.seasonYearsCap;
    const double d = std::fabs(s - p.endSeason);
    h.check(d < 1e-6 || d > 4 - 1e-6, "frame.birthSeason", whole ? nullptr : "CIN-5",
            "%s seasonYearsCap=%g: season at title %g want %d", id, t.seasonYearsCap, s, p.endSeason);
  }
  for (double weird : {qa::kInf, -qa::kInf, 1e300, -1e300}) {
    const SkipFrame f = sampleTimeSkip(p, weird);
    h.check(f.time >= 0 && f.time <= p.duration && finitePose(f.camera), "frame.weirdTime", nullptr, "%s: sample(%g)", id, weird);
  }
  // Camera and grade continuity at beat boundaries (reduce motion cuts on purpose, under a fade).
  if (!p.reduceMotion) {
    for (size_t i = 1; i < p.beats.size(); ++i) {
      const double b = p.beats[i].start;
      if (b <= 0 || b >= p.duration) continue;
      const double eps = 1e-7;
      const SkipFrame a = sampleTimeSkip(p, b - eps), c = sampleTimeSkip(p, b + eps);
      const double jump = len(a.camera.position, c.camera.position);
      // Rounding, plus up to 2 cm where a town radius under 1 cm makes dirXY fall back.
      const double tol = std::max(1.0, len(a.camera.position, a.camera.target)) * 1e-4 + 3.0;
      const bool loopCut = p.beats[i - 1].beat == Beat::Loop && p.beats[i].beat == Beat::Descend;
      h.check(jump < tol, "frame.cameraContinuous", loopCut ? "CIN-2" : nullptr, "%s: camera jumps %.1f cm at %s -> %s (t=%g)", id,
              jump, beatName(p.beats[i - 1].beat), beatName(p.beats[i].beat), b);
      const double gj = std::fabs(a.oldGrade - c.oldGrade) + std::fabs(a.newGrade - c.newGrade) + std::fabs(a.echo - c.echo);
      const bool zeroGap = in.kind == SkipKind::Gap && p.gapYears == 0;
      h.check(gj < 1e-3, "frame.gradeContinuous", zeroGap ? "CIN-6" : nullptr, "%s: grade jumps %g at %s -> %s", id, gj, beatName(p.beats[i - 1].beat),
              beatName(p.beats[i].beat));
    }
  }
  // Pre-roll continues seamlessly.
  if (in.kind != SkipKind::Loop && qa::finite(in.preRollSeconds) && p.beats.front().end > 0) {
    const CameraPose held = liftPose(in, t, in.preRollSeconds);
    h.check(len(held.position, sampleTimeSkip(p, 0).camera.position) < 1e-6 * std::max(1.0, len(held.position, Vec3{})),
            "liftPose.seamless", nullptr, "%s: lift pose and plan start differ", id);
  }
  // Buildings.
  for (size_t i = 0; i < p.buildings.size() && i < 50; ++i) {
    const BuildingTrack& b = p.buildings[i];
    const double lo = std::min(b.wearBefore, b.wearAfter), hi = std::max(b.wearBefore, b.wearAfter);
    for (int k = 0; k <= 20; ++k) {
      const double w = buildingWearAt(p, i, p.duration * k / 20.0);
      h.check(w >= lo - 1e-12 && w <= hi + 1e-12, "buildingWear.between", nullptr, "%s: building %zu wear %g", id, i, w);
    }
    h.check(buildingWearAt(p, i, p.duration) == b.wearAfter, "buildingWear.end", nullptr, "%s: building %zu does not end worn", id, i);
  }
  h.check(buildingWearAt(p, p.buildings.size(), 0) == 0 && buildingWearAt(p, size_t(-1), 1) == 0, "buildingWear.oob", nullptr,
          "out-of-range index");
  // Determinism.
  const SkipPlan q = planTimeSkip(in, t);
  bool same = q.duration == p.duration && q.cues.size() == p.cues.size() && q.cards.size() == p.cards.size();
  for (int k = 0; k <= 20 && same; ++k) {
    const SkipFrame a = sampleTimeSkip(p, p.duration * k / 20), b = sampleTimeSkip(q, p.duration * k / 20);
    same = qa::same(a.camera.position.x, b.camera.position.x) && qa::same(a.echo, b.echo) && a.yearShown == b.yearShown;
  }
  h.check(same, "plan.deterministic", nullptr, "%s: two plans differ", id);
}

void plans(qa::Harness& h) {
  qa::SplitMix rng(0xC1E);
  const SkipTuning def = defaultSkipTuning();
  const int gaps[] = {0, 1, 2, 3, 5, 12, 34, 80, 81, 500, 10000, -5};
  for (SkipKind kind : {SkipKind::Gap, SkipKind::Loop, SkipKind::RunEnd})
    for (int gap : gaps)
      for (int rep = 0; rep < 12; ++rep) checkPlan(h, randomInput(rng, kind, gap), def, "default");
  // Odd tunings a designer could write in timeskip.json (all >= 0, as the loader requires).
  SkipTuning zero = def;
  zero.liftSeconds = zero.titleSeconds = zero.descendSeconds = zero.loopHoldSeconds = zero.loopDescendSeconds = 0;
  zero.epilogueSeconds = zero.cardSeconds = zero.headlineDwellSeconds = zero.bellMinSpacingSeconds = 0;
  zero.maxCards = 0;
  SkipTuning big = def;
  big.maxCards = 8;
  big.cardSeconds = 30;
  big.seasonYearsCap = 12.5;
  big.orbitDegreesMax = 100000;
  big.wearSpread = 5;
  big.echoDuringYears = 3;
  big.preRollMaxFraction = 7;
  for (const SkipTuning* t : {&zero, &big})
    for (SkipKind kind : {SkipKind::Gap, SkipKind::Loop, SkipKind::RunEnd})
      for (int gap : {0, 2, 80}) checkPlan(h, randomInput(rng, kind, gap), *t, t == &zero ? "zero-tuning" : "big-tuning");
  // NaN pre-roll (the game's timer before the sim answered).
  {
    SkipInput in = randomInput(rng, SkipKind::Gap, 30);
    in.reduceMotion = false;
    in.preRollSeconds = qa::kNaN;
    const SkipPlan p = planTimeSkip(in, def);
    h.check(qa::finite(p.liftSkipped) && p.beats.front().end > 0, "plan.nanPreRoll", "CIN-1",
            "planTimeSkip(preRollSeconds=NaN): liftSkipped %g, lift beat %g s", p.liftSkipped, p.beats.front().end);
    const CameraPose lp = liftPose(in, def, qa::kNaN);
    h.check(finitePose(lp), "liftPose.nan", "CIN-1", "liftPose(s=NaN).position.x = %g", lp.position.x);
  }
  // sampleTimeSkip(NaN) converts NaN to int (UB): probe only.
  if (h.probe("CIN-1", "sampleTimeSkip(plan, NaN)")) {
    const SkipPlan p = planTimeSkip(randomInput(rng, SkipKind::Gap, 30), def);
    const SkipFrame f = sampleTimeSkip(p, qa::kNaN);
    h.probed("CIN-1", !(f.time >= 0 && f.time <= p.duration), "sampleTimeSkip(plan, NaN).time is NaN");
  }
  for (double s : {-1.0, 0.0, 1e300, qa::kInf, -qa::kInf}) {
    SkipInput in = randomInput(rng, SkipKind::Gap, 30);
    double fade = -1;
    const CameraPose lp = liftPose(in, def, s, &fade);
    h.check(finitePose(lp) && qa::in01(fade), "liftPose.edge", nullptr, "liftPose(s=%g) fade %g", s, fade);
  }
  // Far-apart years (the sim's year is an int).
  if (h.probe("CIN-3", "planTimeSkip(fromYear=-2000000000, toYear=2000000000) / bellStrikes(INT_MAX)")) {
    SkipInput in;
    in.fromYear = -2000000000;
    in.toYear = 2000000000;
    const SkipPlan p = planTimeSkip(in, def);
    h.probed("CIN-3", p.gapYears < 0 || bellStrikes(std::numeric_limits<int>::max()) != 8, "gap or bells wrapped");
  }
  for (int g : qa::edgeInts()) {
    if (g > std::numeric_limits<int>::max() - 5) continue;  // CIN-3
    const int b = bellStrikes(g);
    h.check(b >= 1 && b <= 8, "bellStrikes.range", nullptr, "bellStrikes(%d) = %d", g, b);
  }
  double prev = -1;
  for (int g = -10; g <= 1000; ++g) {
    const double y = yearsSeconds(def, g);
    h.check(y >= prev && qa::finite(y), "yearsSeconds.monotonic", nullptr, "yearsSeconds(%d) = %g after %g", g, y, prev);
    prev = y;
  }
  h.check(yearsSeconds(def, 2) == 5.0 && yearsSeconds(def, 80) == 14.0, "yearsSeconds.anchors", nullptr, "2 -> %g, 80 -> %g",
          yearsSeconds(def, 2), yearsSeconds(def, 80));
  for (int id : qa::edgeInts()) {
    const double w = wearWindowHash(id);
    h.check(w >= 0 && w < 1 && w == wearWindowHash(id), "wearWindowHash.range", nullptr, "wearWindowHash(%d) = %g", id, w);
  }
  for (int b = -1; b <= 8; ++b) h.check(beatName(Beat(b)) && beatName(Beat(b))[0], "beatName", nullptr, "beatName(%d)", b);
}

void tuningJson(qa::Harness& h) {
  const SkipTuning def = defaultSkipTuning();
  const std::string text = tuningToJson(def);
  {
    SkipTuning t;
    t.liftSeconds = 99;
    std::string err;
    const bool ok = applyTuningJson(text, t, err);
    h.check(ok && tuningToJson(t) == text, "tuning.roundTrip", nullptr, "defaults do not round-trip: %s", err.c_str());
  }
  // Every truncation and random byte flips: never crash; a failure leaves the tuning alone.
  qa::SplitMix rng(0x7E5);
  auto tryText = [&](const std::string& s, const char* what) {
    SkipTuning t = def;
    t.cardSeconds = 1.25;
    const std::string before = tuningToJson(t);
    std::string err;
    const bool ok = applyTuningJson(s, t, err);
    if (!ok) {
      h.check(tuningToJson(t) == before, "tuning.failUnchanged", nullptr, "%s: a failed load changed the tuning", what);
      h.check(!err.empty(), "tuning.failMessage", nullptr, "%s: failed without a message", what);
    } else {
      h.check(t.maxCards >= 0 && t.maxCards <= 8 && !t.yearsSecondsByGap.empty(), "tuning.okSane", nullptr,
              "%s: accepted maxCards %d, %zu points", what, t.maxCards, t.yearsSecondsByGap.size());
    }
    return ok;
  };
  for (size_t cut = 0; cut <= text.rfind('}'); ++cut) {
    char what[64];
    std::snprintf(what, sizeof what, "defaults cut at byte %zu", cut);
    const bool ok = tryText(text.substr(0, cut), what);
    h.check(!ok, "tuning.truncated", nullptr, "%s was accepted", what);
  }
  for (int i = 0; i < 3000; ++i) {
    std::string s = text;
    const int flips = 1 + int(rng.next() % 4);
    for (int f = 0; f < flips; ++f) s[size_t(rng.next() % s.size())] = char(rng.next() & 0xFF);
    tryText(s, "byte flips");
  }
  struct Case { const char* text; bool ok; };
  const Case cases[] = {
      {"{}", true}, {"", false}, {"{", false}, {"}", false}, {"[]", false}, {"{\"liftSeconds\": -1}", false},
      {"{\"liftSeconds\": nan}", false}, {"{\"liftSeconds\": inf}", false}, {"{\"liftSeconds\": 1e999}", false},
      {"{\"maxCards\": 9}", false}, {"{\"maxCards\": 1e300}", false}, {"{\"maxCards\": 8}", true},
      {"{\"nope\": 1}", false}, {"{\"yearsSecondsByGap\": []}", false}, {"{\"yearsSecondsByGap\": [[2, 5], [2, 6]]}", false},
      {"{\"yearsSecondsByGap\": [[2, -5]]}", false}, {"{\"yearsSecondsByGap\": [[2, 5]]}", true},
      {"{\"liftSeconds\": 1,}", false}, {"{\"_doc\": \"\\\"\", \"liftSeconds\": 2}", true}, {"{\"liftSeconds\" 2}", false},
      {"{\"_doc\": \"unterminated", false},
  };
  for (const Case& c : cases) {
    const bool ok = tryText(c.text, c.text);
    h.check(ok == c.ok, "tuning.cases", nullptr, "applyTuningJson(%s) = %d, want %d", c.text, int(ok), int(c.ok));
  }
  h.check(!tryText("{} junk", "{} junk"), "tuning.trailing", "CIN-4", "applyTuningJson(\"{} junk\") accepted");
  {
    const std::string deep(100000, '[');
    tryText("{\"yearsSecondsByGap\": " + deep, "100k open brackets");
    const std::string longKey = "{\"" + std::string(1 << 20, 'k') + "\": 1}";
    tryText(longKey, "1 MiB key");
  }
}

}  // namespace

int main(int argc, char** argv) {
  qa::Harness h("cinematics", kKnown, argc, argv);
  plans(h);
  tuningJson(h);
  return h.finish();
}
