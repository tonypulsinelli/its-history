// Small self-contained tests for the audio core.
// Run: cmake -S Libs/Audio -B build/audio && cmake --build build/audio && ctest --test-dir build/audio
#include <cstring>
#include "ItsHistoryAudio/AudioState.h"
#include "ItsHistoryAudio/Director.h"
#include "ItsHistoryAudio/Motif.h"

#include <cmath>
#include <cstdio>
#include <limits>
#include <set>
#include <string>

using namespace iha;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond)                                                       \
  do {                                                                    \
    if (cond) ++g_pass;                                                   \
    else { ++g_fail; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
  } while (0)

static void headIsInvariant() {
  for (int life = 0; life < 30; ++life) {
    Motif m = motifForLife({life, DeathKind::Accident, RebirthKind::Normal});
    CHECK(m.head == motifHead());
  }
  // pickup + one 4/4 bar
  int e = 0;
  for (const Note& n : motifHead()) e += n.eighths;
  CHECK(e == 9);
}

static void tailsFillOneBar() {
  const DeathKind kinds[] = {DeathKind::None, DeathKind::OldAge, DeathKind::Illness, DeathKind::Accident,
                             DeathKind::Violence, DeathKind::Childbirth, DeathKind::Other};
  for (DeathKind k : kinds) {
    int e = 0;
    for (const Note& n : motifTail(k, RebirthKind::Normal)) e += n.eighths;
    CHECK(e == 8);
  }
  int e = 0;
  for (const Note& n : motifTail(DeathKind::OldAge, RebirthKind::CausalLoop)) e += n.eighths;
  CHECK(e == 8);
}

static void threadNeverTiesOffDuringARun() {
  const DeathKind kinds[] = {DeathKind::None, DeathKind::OldAge, DeathKind::Illness, DeathKind::Accident,
                             DeathKind::Violence, DeathKind::Childbirth, DeathKind::Other};
  for (DeathKind k : kinds)
    for (RebirthKind r : {RebirthKind::Normal, RebirthKind::CausalLoop})
      CHECK(motifTail(k, r).back().degree != 0);
  CHECK(creditsResolution(62).tail.back().degree == 0);
}

static void loopTailIsHeadReversed() {
  auto t = motifTail(DeathKind::None, RebirthKind::CausalLoop);
  const auto& h = motifHead();
  CHECK(t.size() == h.size());
  for (size_t i = 0; i < t.size(); ++i) CHECK(t[i].degree == h[h.size() - 1 - i].degree);
}

static void keysWalkFourthsAndStayInRegister() {
  CHECK(tonicForLife(0) == 62); // D
  CHECK(tonicForLife(1) == 67); // G
  CHECK(tonicForLife(2) == 60); // C
  CHECK(tonicForLife(3) == 65); // F
  CHECK(tonicForLife(12) == 62); // full circle after 12 lives
  std::set<int> pcs;
  for (int i = 0; i < 12; ++i) {
    int t = tonicForLife(i);
    CHECK(t >= 57 && t <= 68);
    pcs.insert(t % 12);
  }
  CHECK(pcs.size() == 12); // every key visited once per cycle
}

static void causesMap() {
  CHECK(deathKindFromCause("Old age", false) == DeathKind::OldAge);
  CHECK(deathKindFromCause("Illness", false) == DeathKind::Illness);
  CHECK(deathKindFromCause("Accident", false) == DeathKind::Accident);
  CHECK(deathKindFromCause("Fell from the mill roof", false) == DeathKind::Accident);
  CHECK(deathKindFromCause("Childbirth", false) == DeathKind::Childbirth);
  CHECK(deathKindFromCause("Accident", true) == DeathKind::Violence);
  CHECK(deathKindFromCause("something odd", false) == DeathKind::Other);
  // every cause the sim produces today (origin/sim-core Life.cpp)
  CHECK(deathKindFromCause("Infant fever", false) == DeathKind::Illness);
  CHECK(deathKindFromCause("Influenza", false) == DeathKind::Illness);
  CHECK(deathKindFromCause("Heart failure", false) == DeathKind::Illness);
  CHECK(deathKindFromCause("Drowning", false) == DeathKind::Accident);
  CHECK(deathKindFromCause("Infant illness", false) == DeathKind::Illness);
  CHECK(deathKindFromCause("Pneumonia", false) == DeathKind::Illness);
  CHECK(deathKindFromCause("Car accident", false) == DeathKind::Accident);
  CHECK(deathKindFromCause("Fall", false) == DeathKind::Accident);
  CHECK(deathKindFromCause("Fire", false) == DeathKind::Accident);
  CHECK(deathKindFromCause("Killed by Walter Hale", false) == DeathKind::Violence);
  CHECK(deathKindFromCause("Killed by Fluellen Hart", false) == DeathKind::Violence);
  // the sim's own deathKind names (Person::deathKind toString)
  CHECK(deathKindFromSimKind("old age") == DeathKind::OldAge);
  CHECK(deathKindFromSimKind("illness") == DeathKind::Illness);
  CHECK(deathKindFromSimKind("accident") == DeathKind::Accident);
  CHECK(deathKindFromSimKind("killed") == DeathKind::Violence);
  CHECK(deathKindFromSimKind("childbirth") == DeathKind::Childbirth);
  CHECK(deathKindFromSimKind("suicide") == DeathKind::Other);
}

static void variants() {
  Motif m = motifForLife({0, DeathKind::None, RebirthKind::Normal});
  Motif w = wrongStoryVariant(m);
  CHECK(w.head[2].degree == 1);
  Motif e = extinctionVariant(m);
  CHECK(e.head.size() == 3 && e.tail.empty());
  std::vector<LifeContext> past;
  for (int i = 0; i < 6; ++i) past.push_back({i, DeathKind::OldAge, RebirthKind::Normal});
  auto l = ledger(past, 4);
  CHECK(l.size() == 4);
  CHECK(l.front().tonicMidi == tonicForLife(2));
}

static void tapeAgesAndTimeSkipScales() {
  TapeWear young = tapeWearForAge(5), old = tapeWearForAge(85);
  CHECK(old.wowDepthCents > young.wowDepthCents);
  CHECK(old.lowpassHz < young.lowpassHz);
  CHECK(timeSkipCue(2).bellStrikes == 1);
  CHECK(timeSkipCue(34).bellStrikes == 3);
  CHECK(timeSkipCue(80).bellStrikes == 8);
  CHECK(timeSkipCue(80).rewindSeconds > timeSkipCue(10).rewindSeconds);
}

static void moodHysteresis() {
  MoodSelector sel(0.15, 4.0);
  Snapshot s;
  CHECK(sel.update(s, 1.0) == Mood::Calm);
  s.mischief = 0.9;
  CHECK(sel.update(s, 1.0) == Mood::Calm);   // must hold 4s
  sel.update(s, 2.0);
  CHECK(sel.update(s, 1.5) == Mood::Mischief);
  s.mischief = 0; s.grief = 0.8;
  CHECK(sel.update(s, 0.1) == Mood::Grief);  // grief lands at once
}

static void ambienceFollowsTheTown() {
  Snapshot thriving; thriving.population = 280; thriving.nearby = {{95, 5, true}, {90, 12, true}};
  Snapshot dying;    dying.population = 12;     dying.nearby = {{15, 5, false}, {3, 12, false}};
  AudioParams a = computeParams(thriving, Mood::Calm), b = computeParams(dying, Mood::Calm);
  CHECK(a.amb[size_t(AmbLayer::Walla)] > b.amb[size_t(AmbLayer::Walla)]);
  CHECK(b.amb[size_t(AmbLayer::Decay)] > a.amb[size_t(AmbLayer::Decay)]);
  CHECK(b.amb[size_t(AmbLayer::Crows)] > a.amb[size_t(AmbLayer::Crows)]);
  CHECK(b.amb[size_t(AmbLayer::Air)] > a.amb[size_t(AmbLayer::Air)]);
  CHECK(a.churchBellActive && !b.churchBellActive);
  Snapshot ruinedChurch = thriving; ruinedChurch.churchCondition = 30;
  CHECK(!computeParams(ruinedChurch, Mood::Calm).churchBellActive);
  Snapshot hi = thriving; hi.cameraHeight = 1.0;
  CHECK(computeParams(hi, Mood::Calm).miniature > 0.99);
  CHECK(computeParams(thriving, Mood::Calm).miniature == 0.0);
}

static bool near(double a, double b, double eps = 1e-9) { return std::fabs(a - b) < eps; }

static void directorBeds() {
  // Day and night, with smooth twilight.
  CHECK(nightAmount(12) == 0.0 && nightAmount(0) == 1.0 && nightAmount(23) == 1.0);
  CHECK(nightAmount(6) > 0.0 && nightAmount(6) < 1.0 && nightAmount(20) > 0.0 && nightAmount(20) < 1.0);
  CHECK(nightAmount(36) == nightAmount(12) && nightAmount(-1) == nightAmount(23));
  // Thriving vs decayed: worn buildings or an emptied town.
  CHECK(decayMix(1.0, 250) == 0.0);
  CHECK(decayMix(0.05, 250) == 1.0);
  CHECK(decayMix(1.0, 20) == 1.0);
  CHECK(decayMix(0.6, 250) > 0.3 && decayMix(0.6, 250) < 0.5);
  // Equal power: the street keeps its loudness through both crossfades.
  for (double hour : {3.0, 6.0, 12.0, 20.0})
    for (double upkeep : {1.0, 0.7, 0.4, 0.1}) {
      DirectorInput in; in.phase = Phase::Living; in.hour = hour; in.townUpkeep = upkeep; in.population = 200;
      BedMix m = bedMix(in);
      double power = m.thrivingDay * m.thrivingDay + m.thrivingNight * m.thrivingNight +
                     m.decayedDay * m.decayedDay + m.decayedNight * m.decayedNight;
      CHECK(near(power, 1.0, 1e-6));
      CHECK(m.stageMusic == 1.0 && m.timeSkipMusic == 0.0);
    }
  DirectorInput in; in.hour = 12; in.townUpkeep = 1; in.population = 200;
  in.phase = Phase::Living; in.paused = true; CHECK(bedMix(in).stageMusic == 0.6 && bedMix(in).thrivingDay == 1.0);
  in.paused = false;
  in.phase = Phase::Dying;    CHECK(bedMix(in).stageMusic == 0.0 && near(bedMix(in).thrivingDay, 0.5));
  in.phase = Phase::TimeSkip; CHECK(bedMix(in).thrivingDay == 0.0 && bedMix(in).timeSkipMusic == 1.0);
  in.phase = Phase::Reborn;   CHECK(bedMix(in).stageMusic == 0.0 && bedMix(in).thrivingDay == 1.0);
  in.phase = Phase::Ended;    CHECK(bedMix(in).thrivingDay == 0.0 && bedMix(in).stageMusic == 0.0);
  // Slew.
  CHECK(near(approach(0, 1, 1, 4), 0.25) && approach(0.9, 1, 1, 4) == 1.0);
  CHECK(near(approach(1, 0, 0.5, 2), 0.75) && approach(0.1, 0, 1, 2) == 0.0);
  CHECK(approach(0.3, 1, 0.1, 0) == 1.0 && approach(0.3, 1, 0, 2) == 0.3);
}

static void footsteps() {
  CHECK(surfaceFromName("grass") == Surface::Grass && surfaceFromName("GRAVEL") == Surface::Gravel);
  CHECK(surfaceFromName("Asphalt") == Surface::Concrete && surfaceFromName("Planks") == Surface::Wood);
  CHECK(surfaceFromName("Dirt") == Surface::Grass && surfaceFromName("lava") == Surface::Concrete);
  CHECK(surfaceFromName(nullptr) == Surface::Concrete);
  CHECK(surfaceFromName("PM_Grass") == Surface::Grass && surfaceFromName("pm_wood") == Surface::Wood);
  CHECK(surfaceFromName("P") == Surface::Concrete && surfaceFromName("") == Surface::Concrete);
  { // Interleaved surfaces never repeat per surface either.
    FootstepPicker p(7); int lastG = 0, lastW = 0, rep = 0;
    for (int i = 0; i < 100; ++i) { int g = p.next(Surface::Grass), w = p.next(Surface::Wood);
      if (g == lastG || w == lastW) ++rep; lastG = g; lastW = w; }
    CHECK(rep == 0);
  }
  CHECK(std::string(surfaceName(Surface::Wood)) == "Wood");
  FootstepPicker a(1234), b(1234);
  std::set<int> seen;
  int prev = 0, repeats = 0, differ = 0;
  for (int i = 0; i < 200; ++i) {
    int x = a.next(Surface::Wood), y = b.next(Surface::Wood);
    CHECK(x >= 1 && x <= kFootstepVariations);
    if (x != y) ++differ;
    if (x == prev) ++repeats;
    prev = x; seen.insert(x);
  }
  CHECK(differ == 0 && repeats == 0 && int(seen.size()) == kFootstepVariations);
  FootstepPicker c(99); int fromC = 0; for (int i = 0; i < 8; ++i) fromC = fromC * 5 + c.next(Surface::Grass);
  FootstepPicker d(1234); int fromD = 0; for (int i = 0; i < 8; ++i) fromD = fromD * 5 + d.next(Surface::Grass);
  CHECK(fromC != fromD); // seeds matter
}

static void skipCues() {
  CHECK(skipCueAction("skip.lift") == SkipAction::Lift);
  CHECK(skipCueAction("skip.years") == SkipAction::StartYears);
  CHECK(skipCueAction("Skip.Bell") == SkipAction::Bell); // FName may change case
  CHECK(skipCueAction("skip.title") == SkipAction::Title);
  CHECK(skipCueAction("skip.descend") == SkipAction::Descend);
  CHECK(skipCueAction("skip.land") == SkipAction::Land);
  CHECK(skipCueAction("skip.loop") == SkipAction::Loop);
  CHECK(skipCueAction("skip.headline") == SkipAction::None);
  CHECK(skipCueAction("skip.end") == SkipAction::None && skipCueAction(nullptr) == SkipAction::None);
  CHECK(bellPitch(0) == 1.0 && bellPitch(4) == 1.0 && bellPitch(1) != bellPitch(2) && bellPitch(-3) == 1.0);
  for (int i = 0; i < 8; ++i) CHECK(bellPitch(i) > 0.95 && bellPitch(i) < 1.05);
}

// QA fuzz findings (2026-12-16): non-finite input must not reach the mixer,
// and huge life indices must not overflow.
static void edgeInputs() {
  const double inf = std::numeric_limits<double>::infinity(), nan = std::numeric_limits<double>::quiet_NaN();
  for (double bad : {nan, inf, -inf}) {
    CHECK(std::isfinite(nightAmount(bad)));
    CHECK(std::isfinite(decayMix(bad, 200)));
    CHECK(std::isfinite(approach(bad, 1, 0.1, 2)) && std::isfinite(approach(0.5, bad, 0.1, 2)));
    CHECK(std::isfinite(approach(0.5, 1, bad, 2)) && std::isfinite(approach(0.5, 1, 0.1, bad)));
    DirectorInput in; in.phase = Phase::Living; in.hour = bad; in.townUpkeep = bad;
    BedMix m = bedMix(in);
    CHECK(std::isfinite(m.thrivingDay) && std::isfinite(m.decayedNight) && std::isfinite(m.stageMusic));
    TapeWear t = tapeWearForAge(bad);
    CHECK(std::isfinite(t.wowDepthCents) && std::isfinite(t.lowpassHz) && std::isfinite(t.hissDb));
    CHECK(std::isfinite(decayAmountForCondition(bad)));
  }
  CHECK(tonicForLife(1000000000) >= 57 && tonicForLife(1000000000) <= 68);
  CHECK(tonicForLife(2147483647) >= 57 && tonicForLife(2147483647) <= 68);
  for (int i = 0; i < 24; ++i) CHECK(tonicForLife(i) == tonicForLife(i + 12 * 1000));
}

static void weather() {
  WeatherInput dry; WeatherMix d = weatherMix(dry);
  CHECK(d.rainLight == 0 && d.rainHeavy == 0 && d.wind == 0 && d.drips == 0 && d.snow == 0 && d.streetDuck == 1);
  WeatherInput drizzle; drizzle.rain = 0.25; WeatherMix z = weatherMix(drizzle);
  CHECK(z.rainLight > 0.5 && z.rainHeavy < 0.2 && z.streetDuck < 1);
  WeatherInput pour; pour.rain = 1; pour.wind = 0.8; WeatherMix p = weatherMix(pour);
  CHECK(p.rainHeavy == 1.0 && p.rainLight < 1e-9 && p.streetDuck >= 0.35 && p.streetDuck < 0.5);
  CHECK(near(z.rainLight * z.rainLight + z.rainHeavy * z.rainHeavy, 1.0, 1e-6)); // equal power once present
  WeatherInput after; after.wet = 0.8; CHECK(weatherMix(after).drips > 0.9);
  WeatherInput afterRain = after; afterRain.rain = 0.5; CHECK(weatherMix(afterRain).drips == 0.0);
  WeatherInput snowy; snowy.snow = 0.6; WeatherMix s = weatherMix(snowy);
  CHECK(s.snow == 1.0 && s.streetDuck < 0.7 && s.rainLight == 0);
  WeatherInput blizzard; blizzard.snow = 1; blizzard.rain = 1; blizzard.wind = 1;
  CHECK(weatherMix(blizzard).streetDuck == 0.35);
  const double nan = std::numeric_limits<double>::quiet_NaN();
  WeatherInput junk; junk.rain = nan; junk.wind = nan; junk.wet = nan; junk.snow = nan;
  WeatherMix j = weatherMix(junk); CHECK(std::isfinite(j.streetDuck) && j.rainLight == 0 && j.drips == 0);
  // Thunder: deterministic, both kinds occur, delay = distance / speed of sound.
  int nearCount = 0, farCount = 0, v1 = 0, v2 = 0;
  for (int i = 0; i < 200; ++i) {
    Thunder a = thunderForStrike(42, i, 0.5), b = thunderForStrike(42, i, 0.5);
    CHECK(a.isNear == b.isNear && a.delaySeconds == b.delaySeconds && a.variation == b.variation);
    CHECK(a.delaySeconds > 0.8 && a.delaySeconds < 12.0 && a.gain > 0.6 && a.gain <= 1.0);
    CHECK(a.isNear == (a.delaySeconds < 1200.0 / 343.0));
    (a.isNear ? nearCount : farCount)++;
    (a.variation == 1 ? v1 : v2)++;
  }
  CHECK(nearCount > 10 && farCount > 10 && v1 > 50 && v2 > 50);
  int nearStorm = 0;
  for (int i = 0; i < 200; ++i) nearStorm += thunderForStrike(42, i, 1.0).isNear ? 1 : 0;
  CHECK(nearStorm > nearCount); // a fierce storm strikes closer
  // In the bed mix: weather follows the phase and ducks the street.
  DirectorInput live; live.phase = Phase::Living; live.hour = 12; live.population = 200; live.weather.rain = 1;
  BedMix lm = bedMix(live);
  CHECK(lm.rainHeavy == 1.0 && lm.thrivingDay < 0.5 && lm.thrivingDay >= 0.35 - 1e-9);
  live.phase = Phase::TimeSkip; CHECK(bedMix(live).rainHeavy == 0.0);
  live.phase = Phase::Dying; CHECK(near(bedMix(live).rainHeavy, 0.5));
  DirectorInput fair; fair.phase = Phase::Living; fair.hour = 12; fair.population = 200;
  CHECK(bedMix(fair).thrivingDay == 1.0 && bedMix(fair).rainLight == 0.0);
}

static void vehicles() {
  CHECK(vehicleFamilyFromName("VEH_Car80s") == VehicleFamily::Car80s);
  CHECK(vehicleFamilyFromName("veh_bus") == VehicleFamily::Bus && vehicleFamilyFromName("EV") == VehicleFamily::EV);
  CHECK(vehicleFamilyFromName("VEH_Hovercraft") == VehicleFamily::Unknown && vehicleFamilyFromName(nullptr) == VehicleFamily::Unknown);
  CHECK(std::string(vehicleFamilyName(VehicleFamily::CarModern)) == "CarModern");
  // Every family's events match the manifest's keys (VEH_<Family>_Idle/_Drive).
  for (VehicleFamily f : {VehicleFamily::Car80s, VehicleFamily::Car90s, VehicleFamily::CarModern, VehicleFamily::Truck, VehicleFamily::Bus}) {
    CHECK(std::string(vehicleIdleEvent(f)) == std::string("VEH_") + vehicleFamilyName(f) + "_Idle");
    CHECK(std::string(vehicleDriveEvent(f)) == std::string("VEH_") + vehicleFamilyName(f) + "_Drive");
  }
  CHECK(std::string(vehicleIdleEvent(VehicleFamily::EV)).empty() && std::string(vehicleDriveEvent(VehicleFamily::EV)) == "VEH_EV_Drive");
  CHECK(std::string(vehicleDriveEvent(VehicleFamily::Bike)) == "VEH_Bike_Freewheel" && std::string(vehicleHornEvent(VehicleFamily::Bike)) == "VEH_Bike_Bell");
  CHECK(std::string(vehicleHornEvent(VehicleFamily::Bus)) == "VEH_Horn_Bus" && std::string(vehicleHornEvent(VehicleFamily::EV)) == "VEH_Horn_Modern");
  // Parked is silent; waiting idles; cruising drives; equal power across the change.
  VehicleVoice parked = vehicleVoice(VehicleFamily::Car80s, 0, false, VehicleMode::Parked, 0.5);
  CHECK(parked.idle == 0 && parked.drive == 0 && parked.rattle == 0);
  VehicleVoice wait = vehicleVoice(VehicleFamily::Car80s, 0, false, VehicleMode::Waiting, 0);
  CHECK(wait.idle == 1 && wait.drive == 0 && near(wait.pitch, 0.8));
  VehicleVoice cruise = vehicleVoice(VehicleFamily::Car80s, 12, false, VehicleMode::Driving, 0);
  CHECK(cruise.idle < 1e-9 && cruise.drive == 1 && near(cruise.pitch, 0.8 + 12.0 / 25.0));
  VehicleVoice mid = vehicleVoice(VehicleFamily::Truck, 3.5, false, VehicleMode::Driving, 0);
  CHECK(near(mid.idle * mid.idle + mid.drive * mid.drive, 1.0, 1e-9));
  CHECK(vehicleVoice(VehicleFamily::Bus, 40, false, VehicleMode::Driving, 0).pitch == 1.6);
  // EV: silent standing, whine when moving. Bike: only while rolling.
  CHECK(vehicleVoice(VehicleFamily::EV, 0, false, VehicleMode::Waiting, 0).drive == 0);
  CHECK(vehicleVoice(VehicleFamily::EV, 8, false, VehicleMode::Driving, 0).drive == 1);
  CHECK(vehicleVoice(VehicleFamily::Bike, 0, false, VehicleMode::Waiting, 0).drive == 0);
  CHECK(vehicleVoice(VehicleFamily::Bike, 5, false, VehicleMode::Driving, 0).drive == 1);
  // Rattle follows wear, louder braking; NaN speed is treated as stopped.
  VehicleVoice worn = vehicleVoice(VehicleFamily::Car80s, 10, false, VehicleMode::Driving, 0.8);
  VehicleVoice wornBrake = vehicleVoice(VehicleFamily::Car80s, 10, true, VehicleMode::Driving, 0.8);
  CHECK(worn.rattle > 0.7 && wornBrake.rattle == 1.0 && vehicleVoice(VehicleFamily::Car80s, 10, false, VehicleMode::Driving, 0).rattle == 0);
  VehicleVoice junk = vehicleVoice(VehicleFamily::Car90s, std::numeric_limits<double>::quiet_NaN(), false, VehicleMode::Driving, std::numeric_limits<double>::quiet_NaN());
  CHECK(junk.idle == 1 && junk.rattle == 0 && std::isfinite(junk.pitch));
}

static void scenes() {
  using namespace iha;
  CHECK(sceneCueAction("death.settle") == SceneAction::DeathSettle);
  CHECK(sceneCueAction("death.music_stop") == SceneAction::MusicStop);
  CHECK(sceneCueAction("Death.Silence") == SceneAction::Silence);
  CHECK(sceneCueAction("death.release") == SceneAction::Release);
  CHECK(sceneCueAction("birth.motif") == SceneAction::BirthMotif);
  CHECK(sceneCueAction("birth.breath") == SceneAction::Breath);
  CHECK(sceneCueAction("birth.face") == SceneAction::Face);
  CHECK(sceneCueAction("birth.echo") == SceneAction::Echo);
  CHECK(sceneCueAction("birth.handoff") == SceneAction::Handoff);
  CHECK(sceneCueAction("milestone.in") == SceneAction::MilestoneIn);
  CHECK(sceneCueAction("milestone.out") == SceneAction::MilestoneOut);
  CHECK(sceneCueAction("milestone.wedding") == SceneAction::MilestoneCue);
  CHECK(sceneCueAction("milestone.") == SceneAction::None);
  CHECK(sceneCueAction("skip.land") == SceneAction::None);
  CHECK(sceneCueAction("") == SceneAction::None);
  CHECK(sceneCueAction(nullptr) == SceneAction::None);

  CHECK(deathKindFromSceneArg(0) == DeathKind::None);
  CHECK(deathKindFromSceneArg(1) == DeathKind::Illness);
  CHECK(deathKindFromSceneArg(2) == DeathKind::OldAge);
  CHECK(deathKindFromSceneArg(3) == DeathKind::Childbirth);
  CHECK(deathKindFromSceneArg(4) == DeathKind::Accident);
  CHECK(deathKindFromSceneArg(5) == DeathKind::Violence);
  CHECK(deathKindFromSceneArg(6) == DeathKind::Other); // suicide: neutral
  CHECK(deathKindFromSceneArg(-3) == DeathKind::Other);
  CHECK(std::strcmp(birthMotifEvent(DeathKind::Other, false), "SCN_Birth_None") == 0);
  CHECK(std::strcmp(birthMotifEvent(DeathKind::Violence, false), "SCN_Birth_Violence") == 0);
  CHECK(std::strcmp(birthMotifEvent(DeathKind::OldAge, true), "SCN_Birth_Loop") == 0);
  // Suicide's tail is the same as no tail at all: the music never marks it.
  CHECK(motifTail(DeathKind::Other, RebirthKind::Normal) == motifTail(DeathKind::None, RebirthKind::Normal));

  // The motif climbs to each life's key.
  CHECK(motifPitchForLife(0) == 1.0);
  for (int i = 0; i < 40; ++i) {
    const double r = motifPitchForLife(i);
    const int n = tonicForLife(i) - tonicForLife(0);
    // r^12 == 2^n (checked by repeated multiplication, no pow)
    double r12 = 1.0;
    for (int k = 0; k < 12; ++k) r12 *= r;
    double two = 1.0;
    for (int k = 0; k < (n < 0 ? -n : n); ++k) two *= 2.0;
    if (n < 0) two = 1.0 / two;
    CHECK(r12 > two * 0.999999 && r12 < two * 1.000001);
    CHECK(r >= 0.74 && r <= 1.42);
  }
  CHECK(motifPitchForLife(-5) == 1.0);
  CHECK(facePitch(0) == 1.0 && facePitch(1) > 1.0 && facePitch(2) > facePitch(1) && facePitch(3) == 1.0);
  CHECK(facePitch(-1) == 1.0);

  CHECK(std::strcmp(milestoneEvent("milestone.school_bell"), "Milestone.SchoolBell") == 0);
  CHECK(std::strcmp(milestoneEvent("graduated"), "Milestone.Proud") == 0);
  CHECK(std::strcmp(milestoneEvent("milestone.Loss"), "Milestone.Sorrow") == 0);
  CHECK(std::strcmp(milestoneEvent("milestone.recognize_grave"), "Milestone.Echo") == 0);
  CHECK(std::strcmp(milestoneEvent("milestone.omen"), "Milestone.Echo") == 0);
  CHECK(std::strcmp(milestoneEvent("milestone.first_word"), "Milestone.Tender") == 0);
  CHECK(std::strcmp(milestoneEvent("milestone.something_new"), "Milestone.Tender") == 0);
  CHECK(std::strcmp(milestoneEvent(nullptr), "Milestone.Tender") == 0);

  SceneDuck d;
  d = sceneDuckAfter(SceneAction::MusicStop, d);
  CHECK(d.music == 0.0 && d.street == 1.0);
  d = sceneDuckAfter(SceneAction::Silence, d);
  CHECK(d.music == 0.0 && d.street == 0.0);
  d = sceneDuckAfter(SceneAction::Release, d); // stays silent into the time-skip
  CHECK(d.music == 0.0 && d.street == 0.0);
  d = sceneDuckAfter(SceneAction::Handoff, d);
  CHECK(d.music == 1.0 && d.street == 1.0);
  d = sceneDuckAfter(SceneAction::MilestoneIn, d);
  CHECK(d.music == kMilestoneMusic && d.street == kMilestoneStreet);
  d = sceneDuckAfter(SceneAction::MilestoneCue, d);
  CHECK(d.music == kMilestoneMusic);
  d = sceneDuckAfter(SceneAction::MilestoneOut, d);
  CHECK(d.music == 1.0 && d.street == 1.0);
}

static void indoors() {
  using namespace iha;
  DirectorInput in;
  in.phase = Phase::Living;
  in.hour = 12;
  in.weather.rain = 0.9;
  in.weather.wind = 0.8;
  const BedMix out = bedMix(in);
  CHECK(out.rainRoof == 0.0 && out.windHouse == 0.0);
  CHECK(out.rainHeavy > 0.5 && out.wind > 0.2);
  in.indoors = 1.0;
  const BedMix inside = bedMix(in);
  CHECK(inside.rainHeavy < 1e-9 && inside.rainLight < 1e-9 && inside.wind < 1e-9);
  CHECK(inside.rainRoof > 0.8 && inside.rainRoof <= 1.0);
  CHECK(inside.windHouse > 0.2);
  // The street goes behind the walls, not silent.
  const double streetOut = out.thrivingDay + out.decayedDay, streetIn = inside.thrivingDay + inside.decayedDay;
  CHECK(streetIn > 0.0 && streetIn < streetOut * 0.4);
  // Half in (a doorway): both sides, equal power.
  in.indoors = 0.5;
  const BedMix door = bedMix(in);
  CHECK(door.rainHeavy > 0.3 && door.rainRoof > 0.3);
  // Light rain is a patter on the roof; no rain, no roof.
  in.indoors = 1.0;
  in.weather.rain = 0.15;
  const BedMix patter = bedMix(in);
  CHECK(patter.rainRoof > 0.0 && patter.rainRoof < inside.rainRoof);
  in.weather.rain = 0.0;
  CHECK(bedMix(in).rainRoof == 0.0);
  // Nothing indoors outside Living/Dying/Reborn.
  in.weather.rain = 0.9;
  in.phase = Phase::TimeSkip;
  CHECK(bedMix(in).rainRoof == 0.0 && bedMix(in).windHouse == 0.0);
  // Edge inputs.
  in.phase = Phase::Living;
  in.indoors = std::numeric_limits<double>::quiet_NaN();
  CHECK(bedMix(in).rainRoof == 0.0);
  in.indoors = 7.0;
  CHECK(bedMix(in).rainHeavy < 1e-9);
  CHECK(indoorStreetGain(0.0) == 1.0 && indoorStreetGain(1.0) == kIndoorStreet && indoorStreetGain(-2.0) == 1.0);
}

int main() {
  headIsInvariant();
  tailsFillOneBar();
  threadNeverTiesOffDuringARun();
  loopTailIsHeadReversed();
  keysWalkFourthsAndStayInRegister();
  causesMap();
  variants();
  tapeAgesAndTimeSkipScales();
  moodHysteresis();
  ambienceFollowsTheTown();
  directorBeds();
  footsteps();
  skipCues();
  edgeInputs();
  weather();
  vehicles();
  scenes();
  indoors();
  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
