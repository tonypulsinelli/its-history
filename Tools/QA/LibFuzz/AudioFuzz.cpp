// Edge inputs for Libs/Audio (motif, mood/ambience params, director beds, footsteps).
#include "Common.h"

#include "ItsHistoryAudio/AudioState.h"
#include "ItsHistoryAudio/Director.h"
#include "ItsHistoryAudio/Motif.h"

using namespace iha;

namespace {

const std::vector<qa::Known> kKnown = {
    {"AUD-1", "director/tape functions return NaN for a NaN or infinite input (hour, upkeep, age, dt): "
              "clamp01 in Director.cpp and std::min/max in tapeWearForAge pass NaN through"},
    {"AUD-2", "tonicForLife(lifeIndex) overflows int (5 * i) for lifeIndex > INT_MAX/5: UB, tonic leaves 57..68"},
};

bool bedsOk(const BedMix& m) {
  return qa::in01(m.stageMusic) && qa::in01(m.timeSkipMusic) && qa::in01(m.thrivingDay) && qa::in01(m.thrivingNight) &&
         qa::in01(m.decayedDay) && qa::in01(m.decayedNight);
}

void director(qa::Harness& h) {
  // nightAmount: 0..1, periodic in 24 h, full night at midnight, day at noon.
  for (double hr : qa::edgeDoubles()) {
    const double n = nightAmount(hr);
    const bool sane = qa::finite(hr);
    h.check(qa::in01(n), "nightAmount.range", sane ? nullptr : "AUD-1", "nightAmount(%g) = %g", hr, n);
  }
  for (int i = -48; i <= 72; ++i) {
    const double hr = i * 0.5;
    const double a = nightAmount(hr), b = nightAmount(hr + 24.0);
    h.check(std::fabs(a - b) < 1e-12, "nightAmount.periodic", nullptr, "nightAmount(%g)=%g vs (%g)=%g", hr, a, hr + 24, b);
  }
  h.check(nightAmount(0) == 1.0 && nightAmount(12) == 0.0 && nightAmount(24) == 1.0, "nightAmount.anchors", nullptr,
          "nightAmount(0/12/24) = %g/%g/%g", nightAmount(0), nightAmount(12), nightAmount(24));
  {
    double prev = 2;
    for (double hr = 5; hr <= 7.0001; hr += 0.05) {
      const double n = nightAmount(hr);
      h.check(n <= prev, "nightAmount.dawnFalls", nullptr, "nightAmount(%g)=%g after %g", hr, n, prev);
      prev = n;
    }
    prev = -1;
    for (double hr = 19; hr <= 21.0001; hr += 0.05) {
      const double n = nightAmount(hr);
      h.check(n >= prev, "nightAmount.duskRises", nullptr, "nightAmount(%g)=%g after %g", hr, n, prev);
      prev = n;
    }
  }

  // decayMix: 0..1, worse upkeep or fewer people never make the street less decayed.
  for (double up : qa::edgeDoubles()) {
    for (int pop : qa::edgeInts()) {
      const double d = decayMix(up, pop);
      h.check(qa::in01(d), "decayMix.range", qa::finite(up) ? nullptr : "AUD-1", "decayMix(%g, %d) = %g", up, pop, d);
    }
  }
  for (int pop = 0; pop <= 300; pop += 5) {
    double prev = 2;
    for (double up = 0; up <= 1.0001; up += 0.05) {
      const double d = decayMix(up, pop);
      h.check(d <= prev + 1e-12, "decayMix.monotonicUpkeep", nullptr, "decayMix(%g, %d)=%g after %g", up, pop, d, prev);
      prev = d;
    }
  }

  // bedMix: gains 0..1, equal-power (sum of squares of the four street beds = street^2),
  // phases as documented.
  const Phase phases[] = {Phase::Boot, Phase::Living, Phase::Dying, Phase::TimeSkip, Phase::Reborn, Phase::Ended, Phase(200)};
  qa::SplitMix rng(0xA0D10);
  for (int iter = 0; iter < 4000; ++iter) {
    DirectorInput in;
    in.phase = phases[iter % 7];
    in.stage = LifeStage(rng.irange(0, 6));
    in.paused = rng.next() & 1;
    const bool edge = iter % 3 == 0;
    in.hour = edge ? rng.edgy(0, 24) : rng.range(-48, 72);
    in.townUpkeep = edge ? rng.edgy(0, 1) : rng.range(-0.5, 1.5);
    in.population = edge ? qa::edgeInts()[size_t(iter) % qa::edgeInts().size()] : rng.irange(-10, 400);
    const BedMix m = bedMix(in);
    const bool sane = qa::finite(in.hour) && qa::finite(in.townUpkeep);
    h.check(bedsOk(m), "bedMix.range", sane ? nullptr : "AUD-1", "bedMix(phase=%d hour=%g upkeep=%g pop=%d)", int(in.phase),
            in.hour, in.townUpkeep, in.population);
    if (!sane) continue;
    double street = 0;
    switch (in.phase) {
      case Phase::Living: case Phase::Reborn: street = 1; break;
      case Phase::Dying: street = 0.5; break;
      default: street = 0; break;
    }
    const double power = m.thrivingDay * m.thrivingDay + m.thrivingNight * m.thrivingNight + m.decayedDay * m.decayedDay +
                         m.decayedNight * m.decayedNight;
    h.check(std::fabs(power - street * street) < 1e-9, "bedMix.equalPower", nullptr,
            "bedMix(phase=%d hour=%.17g upkeep=%.17g pop=%d) power %.17g want %g", int(in.phase), in.hour, in.townUpkeep,
            in.population, power, street * street);
    if (in.phase == Phase::Boot || in.phase == Phase::Ended || int(in.phase) == 200)
      h.check(m.stageMusic == 0 && m.timeSkipMusic == 0 && power == 0, "bedMix.silent", nullptr, "phase %d not silent",
              int(in.phase));
    if (in.phase == Phase::TimeSkip)
      h.check(m.stageMusic == 0 && power == 0 && m.timeSkipMusic == 1, "bedMix.timeSkip", nullptr,
              "TimeSkip plays street/stage music");
    if (in.phase == Phase::Living)
      h.check(m.stageMusic == (in.paused ? 0.6 : 1.0), "bedMix.paused", nullptr, "Living paused=%d stageMusic=%g", int(in.paused),
              m.stageMusic);
    const BedMix again = bedMix(in);
    h.check(qa::same(again.thrivingDay, m.thrivingDay) && qa::same(again.decayedNight, m.decayedNight), "bedMix.deterministic",
            nullptr, "two calls differ");
  }

  // approach: moves by at most dt/seconds, never overshoots, lands on the target.
  for (double cur : {0.0, 1.0, 0.5, -3.0}) {
    for (double tgt : {0.0, 1.0, 0.25}) {
      for (double dt : {0.0, -1.0, 0.016, 1.0, 1e9, qa::kNaN, qa::kInf}) {
        for (double sec : {0.0, -1.0, 3.0, 1e-300, qa::kInf, qa::kNaN}) {
          const double r = approach(cur, tgt, dt, sec);
          const bool sane = qa::finite(dt) && qa::finite(sec);
          const double lo = cur < tgt ? cur : tgt, hi = cur < tgt ? tgt : cur;
          h.check(r >= lo && r <= hi, "approach.between", sane ? nullptr : "AUD-1", "approach(%g, %g, dt=%g, s=%g) = %g", cur,
                  tgt, dt, sec, r);
          if (sane && sec > 0 && dt > 0 && qa::finite(sec))
            h.check(std::fabs(r - cur) <= dt / sec + 1e-12, "approach.rate", nullptr, "approach(%g, %g, %g, %g) = %g moved too far",
                    cur, tgt, dt, sec, r);
        }
      }
    }
  }
  {
    double v = 0;
    int frames = 0;
    while (v < 1.0 && frames < 1000) {
      v = approach(v, 1.0, 1.0 / 60.0, kBedFadeSeconds);
      ++frames;
    }
    h.check(v == 1.0 && frames >= 179 && frames <= 181, "approach.fadeTime", nullptr, "a full fade took %d frames at 60 Hz", frames);
  }

  // Footsteps: names, 1..4, never the same twice in a row per surface, deterministic.
  const char* names[] = {nullptr, "", "P", "PM", "PM_", "pm_", "PM_Grass", "pm_GRASS", "Grass", "dirt", "MUD", "Asphalt",
                         "stone", "Tile", "floor", "Planks", "gravel", "sand", "carpet", "PM_PM_Grass", "Grass ",
                         "\xff\xfe", "unknown_material"};
  for (const char* n : names) {
    const Surface s = surfaceFromName(n);
    h.check(s < Surface::Count, "surfaceFromName.valid", nullptr, "surfaceFromName(%s) = %d", n ? n : "null", int(s));
  }
  h.check(surfaceFromName("PM_Grass") == Surface::Grass && surfaceFromName("Mud") == Surface::Grass &&
              surfaceFromName("Planks") == Surface::Wood && surfaceFromName("Tile") == Surface::Concrete &&
              surfaceFromName("Gravel") == Surface::Gravel && surfaceFromName("x") == Surface::Concrete,
          "surfaceFromName.map", nullptr, "documented names map wrong");
  {
    std::string longName(1 << 20, 'g');
    h.check(surfaceFromName(longName.c_str()) == Surface::Concrete, "surfaceFromName.long", nullptr, "1 MiB name");
  }
  for (Surface s : {Surface::Grass, Surface::Concrete, Surface::Wood, Surface::Gravel, Surface::Count, Surface(250)})
    h.check(surfaceName(s) && surfaceName(s)[0], "surfaceName.nonEmpty", nullptr, "surfaceName(%d)", int(s));
  for (uint32_t seed : {0u, 1u, 2u, 0xFFFFFFFFu, 0x80000000u}) {
    FootstepPicker a(seed), b(seed);
    int last[256] = {};
    int seen[5] = {};
    for (int i = 0; i < 4000; ++i) {
      const Surface s = Surface((i * 7 + i / 3) % 6 == 5 ? 250 : (i * 7 + i / 3) % 6);
      const int pa = a.next(s), pb = b.next(s);
      h.check(pa == pb, "footstep.deterministic", nullptr, "seed %u step %d: %d vs %d", seed, i, pa, pb);
      h.check(pa >= 1 && pa <= kFootstepVariations, "footstep.range", nullptr, "seed %u step %d: %d", seed, i, pa);
      const size_t key = size_t(s) < size_t(Surface::Count) ? size_t(s) : size_t(Surface::Concrete);
      h.check(pa != last[key], "footstep.noRepeat", nullptr, "seed %u step %d surface %d repeats %d", seed, i, int(s), pa);
      last[key] = pa;
      if (pa >= 1 && pa <= 4) ++seen[pa];
    }
    h.check(seen[1] > 400 && seen[2] > 400 && seen[3] > 400 && seen[4] > 400, "footstep.spread", nullptr,
            "seed %u: %d/%d/%d/%d", seed, seen[1], seen[2], seen[3], seen[4]);
  }
  {
    FootstepPicker z(0), one(1);
    bool eq = true;
    for (int i = 0; i < 50; ++i) eq = eq && z.next(Surface::Wood) == one.next(Surface::Wood);
    h.check(eq, "footstep.seed0", nullptr, "seed 0 should behave as seed 1 (reseed maps 0 to 1)");
  }
}

void motif(qa::Harness& h) {
  for (int i : qa::edgeInts()) {
    if (i > std::numeric_limits<int>::max() / 5) {
      if (h.probe("AUD-2", "tonicForLife(2147483647)")) {
        const int t = tonicForLife(i);
        h.probed("AUD-2", !(t >= 57 && t <= 68), "tonicForLife(INT_MAX) left 57..68");
      }
      continue;
    }
    const int t = tonicForLife(i);
    h.check(t >= 57 && t <= 68, "tonicForLife.range", nullptr, "tonicForLife(%d) = %d", i, t);
  }
  for (int i = 0; i < 24; ++i) {
    const int a = tonicForLife(i), b = tonicForLife(i + 1);
    h.check(((b - a) % 12 + 12) % 12 == 5, "tonicForLife.fourth", nullptr, "life %d->%d: %d->%d not a fourth", i, i + 1, a, b);
    h.check(tonicForLife(i) == tonicForLife(i + 12), "tonicForLife.cycle", nullptr, "life %d vs %d", i, i + 12);
  }

  const DeathKind kinds[] = {DeathKind::None, DeathKind::OldAge, DeathKind::Illness, DeathKind::Accident, DeathKind::Violence,
                             DeathKind::Childbirth, DeathKind::Other, DeathKind(99)};
  for (DeathKind d : kinds) {
    for (RebirthKind r : {RebirthKind::Normal, RebirthKind::CausalLoop, RebirthKind(7)}) {
      for (int life : {0, 1, 11, 12, -5, 100000}) {
        LifeContext c;
        c.lifeIndex = life;
        c.previousDeath = d;
        c.rebirth = r;
        const Motif m = motifForLife(c);
        h.check(m.head == motifHead() && m.head.size() == 4, "motif.headInvariant", nullptr, "life %d death %d", life, int(d));
        h.check(!m.tail.empty(), "motif.tailNonEmpty", nullptr, "life %d death %d rebirth %d", life, int(d), int(r));
        for (int n : m.midiNotes()) h.check(n >= 0 && n <= 127, "motif.midi", nullptr, "note %d", n);
        h.check(m.totalEighths() > 0, "motif.length", nullptr, "life %d", life);
        const Motif w = wrongStoryVariant(m), e = extinctionVariant(m);
        h.check(w.head.size() == 4 && w.head[2].degree == 1, "motif.wrongStory", nullptr, "flat 2 missing");
        h.check(e.head.size() == 3 && e.tail.empty(), "motif.extinction", nullptr, "extinction shape");
      }
    }
  }
  const Motif cr = creditsResolution(62);
  h.check(!cr.tail.empty() && cr.tail.back().degree == 0, "motif.credits", nullptr, "credits must end on the tonic");

  // ledger: at most maxEntries, most recent kept, oldest first.
  std::vector<LifeContext> lives;
  for (int i = 0; i < 1000; ++i) {
    LifeContext c;
    c.lifeIndex = i;
    c.previousDeath = kinds[size_t(i) % 7];
    lives.push_back(c);
  }
  for (int maxE : {0, 1, 4, 999, 1000, 1001, -1, std::numeric_limits<int>::max(), std::numeric_limits<int>::min()}) {
    for (size_t n : {size_t(0), size_t(1), size_t(4), size_t(1000)}) {
      const std::vector<LifeContext> sub(lives.begin(), lives.begin() + long(n));
      const auto l = ledger(sub, maxE);
      const size_t want = maxE <= 0 ? 0 : (size_t(maxE) < n ? size_t(maxE) : n);
      h.check(l.size() == want, "ledger.size", nullptr, "ledger(%zu lives, %d) = %zu entries, want %zu", n, maxE, l.size(), want);
      if (!l.empty() && n > 0)
        h.check(l.back().tonicMidi == tonicForLife(int(n) - 1), "ledger.recent", nullptr, "last entry is not the latest life");
    }
  }

  // The sim's death kinds and causes map as the bible says.
  struct K { const char* name; DeathKind want; };
  const K simKinds[] = {{"illness", DeathKind::Illness}, {"old age", DeathKind::OldAge}, {"childbirth", DeathKind::Childbirth},
                        {"accident", DeathKind::Accident}, {"killed", DeathKind::Violence}, {"suicide", DeathKind::Other},
                        {"none", DeathKind::Other}, {"", DeathKind::Other}, {"OLD AGE", DeathKind::OldAge},
                        {"killed ", DeathKind::Other}};
  for (const K& k : simKinds)
    h.check(deathKindFromSimKind(k.name) == k.want, "deathKindFromSimKind", nullptr, "\"%s\" -> %d want %d", k.name,
            int(deathKindFromSimKind(k.name)), int(k.want));
  // Every causeOfDeath string Sim/Private/Life.cpp writes today.
  const K causes[] = {{"Infant illness", DeathKind::Illness}, {"Old age", DeathKind::OldAge}, {"Illness", DeathKind::Illness},
                      {"Influenza", DeathKind::Illness}, {"Heart failure", DeathKind::Illness}, {"Cancer", DeathKind::Illness},
                      {"Pneumonia", DeathKind::Illness}, {"Childbirth", DeathKind::Childbirth},
                      {"Car accident", DeathKind::Accident}, {"Fall", DeathKind::Accident}, {"Drowning", DeathKind::Accident},
                      {"Fire", DeathKind::Accident}, {"Killed by Ada Marsh", DeathKind::Violence}, {"", DeathKind::Other}};
  for (const K& k : causes)
    h.check(deathKindFromCause(k.name, false) == k.want, "deathKindFromCause.sim", nullptr, "\"%s\" -> %d want %d", k.name,
            int(deathKindFromCause(k.name, false)), int(k.want));
  h.check(deathKindFromCause("Fall", true) == DeathKind::Violence, "deathKindFromCause.killedBy", nullptr, "killedByAnother wins");
  {
    std::string big(1 << 20, 'x');
    big += "pneumonia";
    h.check(deathKindFromCause(big, false) == DeathKind::Illness, "deathKindFromCause.long", nullptr, "1 MiB cause");
  }

  // Tape wear: fresh at 0, worn by 90, clamped, finite.
  for (double age : qa::edgeDoubles()) {
    const TapeWear t = tapeWearForAge(age);
    // Age is clamped to 0..100 (a = age / 90, so 100 wears a little past 90).
    const bool ok = qa::inRange(t.wowDepthCents, 2, 29.2) && qa::inRange(t.flutterCents, 0.5, 5.5) &&
                    qa::inRange(t.lowpassHz, 5000, 18000) && qa::inRange(t.hissDb, -72, -47.5);
    h.check(ok, "tapeWear.range", qa::finite(age) ? nullptr : "AUD-1", "tapeWearForAge(%g) = wow %g lp %g hiss %g", age,
            t.wowDepthCents, t.lowpassHz, t.hissDb);
  }
  {
    double prevLp = 1e9;
    for (double age = 0; age <= 100; age += 1) {
      const TapeWear t = tapeWearForAge(age);
      h.check(t.lowpassHz <= prevLp, "tapeWear.monotonic", nullptr, "lowpass rises at age %g", age);
      prevLp = t.lowpassHz;
    }
  }

  // Time-skip cue: 1..8 strikes, rewind grows with the gap.
  double prevRewind = -1;
  int prevBells = 0;
  for (int gap : {-1000, -1, 0, 1, 2, 4, 5, 14, 15, 80, 500, 1000000000, std::numeric_limits<int>::max(),
                  std::numeric_limits<int>::min()}) {
    const TimeSkipCue c = timeSkipCue(gap);
    h.check(c.bellStrikes >= 1 && c.bellStrikes <= 8, "timeSkipCue.bells", nullptr, "timeSkipCue(%d).bellStrikes = %d", gap,
            c.bellStrikes);
    h.check(qa::finite(c.rewindSeconds) && c.rewindSeconds >= 3.0, "timeSkipCue.rewind", nullptr, "timeSkipCue(%d).rewind = %g",
            gap, c.rewindSeconds);
    if (gap >= 0 && gap != std::numeric_limits<int>::min()) {
      h.check(c.rewindSeconds >= prevRewind && c.bellStrikes >= prevBells, "timeSkipCue.monotonic", nullptr,
              "timeSkipCue(%d) shrank", gap);
      prevRewind = c.rewindSeconds;
      prevBells = c.bellStrikes;
    }
  }
}

void mood(qa::Harness& h) {
  qa::SplitMix rng(0xA0D11);
  for (int iter = 0; iter < 3000; ++iter) {
    Snapshot s;
    s.stage = LifeStage(rng.irange(0, 6));
    s.ageYears = rng.edgy(0, 100);
    s.hour = iter % 4 == 0 ? qa::edgeInts()[size_t(iter / 4) % qa::edgeInts().size()] : rng.irange(-30, 60);
    s.social = rng.edgy(0, 1);
    s.romance = rng.edgy(0, 1);
    s.mischief = rng.edgy(0, 1);
    s.conflict = rng.edgy(0, 1);
    s.grief = rng.edgy(0, 1);
    s.uncanny = rng.edgy(0, 1);
    s.celebration = rng.edgy(0, 1);
    s.population = iter % 5 == 0 ? qa::edgeInts()[size_t(iter) % qa::edgeInts().size()] : rng.irange(0, 400);
    s.trust = rng.edgy(0, 1);
    s.cultureRomance = rng.edgy(0, 1);
    s.prosperity = rng.edgy(0, 1);
    s.fear = rng.edgy(0, 1);
    s.memory = rng.edgy(0, 1);
    const int nb = iter % 50 == 0 ? 20000 : rng.irange(0, 6);
    for (int b = 0; b < nb; ++b) s.nearby.push_back({rng.edgy(0, 100), rng.edgy(0, 60), bool(rng.next() & 1)});
    s.churchCondition = rng.edgy(0, 100);
    s.cameraHeight = rng.edgy(0, 1);
    for (int m = 0; m <= int(Mood::Count); ++m) {
      const AudioParams p = computeParams(s, Mood(m == int(Mood::Count) ? 0 : m));
      bool ok = qa::in01(p.intensity) && qa::in01(p.miniature);
      for (double x : p.musicLayers) ok = ok && qa::in01(x);
      for (double x : p.amb) ok = ok && qa::in01(x);
      h.check(ok, "computeParams.range", nullptr, "iter %d mood %d: intensity %g miniature %g", iter, m, p.intensity, p.miniature);
      const bool tapeOk = qa::finite(p.tape.lowpassHz) && qa::finite(p.tape.wowDepthCents);
      h.check(tapeOk, "computeParams.tape", qa::finite(s.ageYears) ? nullptr : "AUD-1", "ageYears=%g -> lowpass %g", s.ageYears,
              p.tape.lowpassHz);
      h.check(p.churchBellActive == (s.population >= 20 && s.churchCondition >= 40.0), "computeParams.bell", nullptr,
              "pop %d church %g -> %d", s.population, s.churchCondition, int(p.churchBellActive));
      if (m == 0) {
        const AudioParams q = computeParams(s, Mood::Calm);
        h.check(qa::same(p.amb[0], q.amb[0]) && qa::same(p.intensity, q.intensity), "computeParams.deterministic", nullptr,
                "iter %d", iter);
      }
    }
    MoodSelector sel;
    for (int f = 0; f < 10; ++f) {
      const Mood m = sel.update(s, rng.edgy(0, 0.1));
      h.check(m < Mood::Count, "MoodSelector.valid", nullptr, "mood %d", int(m));
    }
    h.check(moodName(Mood(rng.irange(0, 255))) != nullptr, "moodName.nonNull", nullptr, "null name");
  }
  // Hysteresis: a challenger takes over only after holdSeconds (Grief/Uncanny at once).
  {
    Snapshot s;
    s.social = 1.0;
    MoodSelector sel(0.15, 4.0);
    int switched = -1;
    for (int f = 0; f < 10; ++f)
      if (sel.update(s, 1.0) == Mood::Social && switched < 0) switched = f;
    h.check(switched == 3, "MoodSelector.hold", nullptr, "Social took over at frame %d (want 3: after 4 s)", switched);
    Snapshot g;
    g.grief = 1.0;
    MoodSelector sg;
    h.check(sg.update(g, 0.0) == Mood::Grief, "MoodSelector.griefInstant", nullptr, "grief not instant");
    Snapshot weak;
    weak.social = 0.35 / 0.8 + 0.1 / 0.8; // beats Calm by 0.1 < margin
    MoodSelector sw;
    Mood m = Mood::Calm;
    for (int f = 0; f < 100; ++f) m = sw.update(weak, 1.0);
    h.check(m == Mood::Calm, "MoodSelector.margin", nullptr, "a challenger under the margin took over");
  }
  for (int hr : qa::edgeInts()) {
    const TimeOfDay t = timeOfDayForHour(hr);
    h.check(int(t) <= 3, "timeOfDay.valid", nullptr, "timeOfDayForHour(%d) = %d", hr, int(t));
    if (hr < std::numeric_limits<int>::max() - 24)
      h.check(timeOfDayForHour(hr + 24) == t, "timeOfDay.periodic", nullptr, "timeOfDayForHour(%d) vs +24", hr);
  }
  for (double c : qa::edgeDoubles()) {
    const double d = decayAmountForCondition(c);
    h.check(qa::in01(d), "decayAmount.range", nullptr, "decayAmountForCondition(%g) = %g", c, d);
  }
  h.check(decayAmountForCondition(100) == 0 && decayAmountForCondition(5) == 1, "decayAmount.anchors", nullptr,
          "100 -> %g, 5 -> %g", decayAmountForCondition(100), decayAmountForCondition(5));
}

}  // namespace

int main(int argc, char** argv) {
  qa::Harness h("audio", kKnown, argc, argv);
  director(h);
  motif(h);
  mood(h);
  return h.finish();
}
