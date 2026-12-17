#include "ItsHistoryAudio/AudioState.h"

#include <algorithm>
#include <cmath>

namespace iha {

namespace {
// NaN counts as 0 (std::min/max would pass it through).
double clamp01(double x) { return x > 0.0 ? (x < 1.0 ? x : 1.0) : 0.0; }
double smooth(double e0, double e1, double x) {
  const double t = clamp01((x - e0) / (e1 - e0));
  return t * t * (3.0 - 2.0 * t);
}
} // namespace

const char* moodName(Mood m) {
  switch (m) {
    case Mood::Calm: return "Calm";
    case Mood::Social: return "Social";
    case Mood::Tender: return "Tender";
    case Mood::Mischief: return "Mischief";
    case Mood::Tension: return "Tension";
    case Mood::Grief: return "Grief";
    case Mood::Uncanny: return "Uncanny";
    case Mood::Celebration: return "Celebration";
    case Mood::Count: break;
  }
  return "?";
}

TimeOfDay timeOfDayForHour(int hour) {
  const int h = ((hour % 24) + 24) % 24;
  if (h >= 5 && h < 11) return TimeOfDay::Morning;
  if (h >= 11 && h < 17) return TimeOfDay::Afternoon;
  if (h >= 17 && h < 21) return TimeOfDay::Evening;
  return TimeOfDay::Night;
}

std::array<double, size_t(Mood::Count)> moodScores(const Snapshot& s) {
  std::array<double, size_t(Mood::Count)> sc{};
  // Calm is the floor every other mood has to beat. A frightened town is
  // less calm even when nothing is happening to you.
  sc[size_t(Mood::Calm)] = 0.35 - 0.1 * clamp01(s.fear);
  sc[size_t(Mood::Social)] = s.social * 0.8;
  sc[size_t(Mood::Tender)] = s.romance * 0.9;
  sc[size_t(Mood::Mischief)] = s.mischief;
  sc[size_t(Mood::Tension)] = s.conflict + 0.15 * clamp01(s.fear) * s.conflict;
  sc[size_t(Mood::Grief)] = s.grief * 1.1;          // grief outranks most things
  sc[size_t(Mood::Uncanny)] = s.uncanny * 1.05;
  sc[size_t(Mood::Celebration)] = s.celebration * 0.95;
  return sc;
}

Mood MoodSelector::update(const Snapshot& s, double dt) {
  const auto sc = moodScores(s);
  size_t best = 0;
  for (size_t i = 1; i < sc.size(); ++i)
    if (sc[i] > sc[best]) best = i; // ties keep the lower index: deterministic
  const Mood top = Mood(best);
  if (top == current_) {
    challengerTime_ = 0;
    return current_;
  }
  if (sc[best] < sc[size_t(current_)] + margin_) {
    challengerTime_ = 0;
    return current_;
  }
  if (top != challenger_) {
    challenger_ = top;
    challengerTime_ = 0;
  }
  challengerTime_ += dt;
  // Grief and Uncanny land at once: they mark moments, not drifts.
  const bool instant = top == Mood::Grief || top == Mood::Uncanny;
  if (instant || challengerTime_ >= hold_) {
    current_ = top;
    challengerTime_ = 0;
  }
  return current_;
}

double decayAmountForCondition(double condition) {
  return clamp01((100.0 - condition) / 95.0);
}

AudioParams computeParams(const Snapshot& s, Mood mood) {
  AudioParams p;
  p.mood = mood;
  const auto sc = moodScores(s);
  p.intensity = clamp01(0.2 + 0.8 * sc[size_t(mood)]);

  // Vertical layers: bed always, rhythm from intensity, melody mid, colour top.
  p.musicLayers[0] = 1.0;
  p.musicLayers[1] = smooth(0.25, 0.55, p.intensity);
  p.musicLayers[2] = smooth(0.15, 0.45, p.intensity);
  p.musicLayers[3] = smooth(0.6, 0.9, p.intensity);
  if (mood == Mood::Grief || mood == Mood::Uncanny) p.musicLayers[1] = 0; // no pulse

  const StageVoice v = voiceForStage(s.stage);
  p.bpm = v.bpm;
  p.tape = tapeWearForAge(s.ageYears);

  // Ambience
  const TimeOfDay tod = timeOfDayForHour(s.hour);
  const double pop = clamp01(s.population / 300.0);
  const bool day = tod == TimeOfDay::Morning || tod == TimeOfDay::Afternoon;
  auto& a = p.amb;
  double decayNear = 0, upkeepNear = 0, weightSum = 0;
  for (const auto& b : s.nearby) {
    const double w = 1.0 / (1.0 + (b.distance / 15.0) * (b.distance / 15.0));
    const double d = decayAmountForCondition(b.condition);
    decayNear += w * d;
    upkeepNear += w * (1.0 - d) * (b.occupied ? 1.0 : 0.3);
    weightSum += w;
  }
  if (weightSum > 0) { decayNear /= weightSum; upkeepNear /= weightSum; }
  const double emptiness = 1.0 - smooth(0.0, 0.5, pop);

  a[size_t(AmbLayer::Air)] = 0.35 + 0.45 * emptiness + 0.2 * decayNear;
  a[size_t(AmbLayer::Birds)] = (tod == TimeOfDay::Morning ? 0.9 : day ? 0.6 : tod == TimeOfDay::Evening ? 0.35 : 0.05) * (1.0 - 0.5 * decayNear);
  a[size_t(AmbLayer::Insects)] = (tod == TimeOfDay::Night ? 0.8 : tod == TimeOfDay::Evening ? 0.5 : 0.1) + 0.2 * decayNear;
  a[size_t(AmbLayer::Walla)] = pop * (day ? 1.0 : 0.4) * (1.0 - 0.6 * clamp01(s.fear)) * (0.6 + 0.4 * s.trust);
  a[size_t(AmbLayer::Kids)] = pop * (day ? 1.0 : 0.1) * clamp01(0.4 + s.cultureRomance) * (1.0 - clamp01(s.fear));
  a[size_t(AmbLayer::Traffic)] = pop * (0.3 + 0.7 * s.prosperity) * (tod == TimeOfDay::Night ? 0.3 : 1.0);
  a[size_t(AmbLayer::Upkeep)] = upkeepNear * (day ? 1.0 : 0.5);
  a[size_t(AmbLayer::Decay)] = decayNear;
  a[size_t(AmbLayer::Crows)] = smooth(0.4, 0.85, decayNear) + 0.3 * emptiness;
  a[size_t(AmbLayer::Landmarks)] = smooth(0.0, 0.15, pop);
  for (double& x : a) x = clamp01(x);

  p.churchBellActive = s.population >= 20 && s.churchCondition >= 40.0;
  // Diorama mix fades in above 40% camera height.
  p.miniature = smooth(0.4, 0.95, s.cameraHeight);
  return p;
}

} // namespace iha
