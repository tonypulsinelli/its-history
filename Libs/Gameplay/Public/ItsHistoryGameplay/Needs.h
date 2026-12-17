// Needs, moodlets and mood. Needs are 0..1 and drain each played hour by life
// stage; activities refill them. Mood (-1..1) = weighted needs + moodlets, and
// its band is what the rest of gameplay reads. Nothing dies of a need: at the
// bottom a need only weighs on mood harder and Autopilot goes for it.
#pragma once

#include "ItsHistoryGameplay/Config.h"

#include <array>
#include <string>
#include <vector>

namespace ihg {

struct ActiveMoodlet {
  std::string id;
  double value = 0.0;
  double hoursLeft = 0.0;
};

// Multipliers on the normal drain while doing something (stances use them).
struct DrainScale {
  std::array<double, kNeedCount> scale{{1, 1, 1, 1, 1, 1}};
};

class Needs {
public:
  Needs() { values_.fill(0.8); }

  double get(Need n) const { return values_[size_t(n)]; }
  void set(Need n, double v);
  const std::array<double, kNeedCount>& values() const { return values_; }
  const std::vector<ActiveMoodlet>& moodlets() const { return moodlets_; }

  // Advance `hours` played hours. `activity` may be null (idle). Adds the
  // activity's per-hour deltas, subtracts the stage's drain (scaled), ticks
  // moodlets down and records the hours spent in each mood band.
  // Zero, negative and NaN hours do nothing; more than kMaxTickHours (inf
  // included) counts as kMaxTickHours. Safety limits, not tuning.
  static constexpr double kMaxTickHours = 100000.0;
  static constexpr double kSettleAfterHours = 1000.0;
  void tick(const GameplayConfig& cfg, Stage stage, double hours, const ActivityDef* activity = nullptr,
            const DrainScale* drain = nullptr);

  // Starts a moodlet by id from the config (refreshes its timer if active).
  // False if the id is unknown.
  bool addMoodlet(const GameplayConfig& cfg, const std::string& id);
  bool hasMoodlet(const std::string& id) const;

  double mood(const GameplayConfig& cfg) const;            // -1..1
  MoodBand band(const GameplayConfig& cfg) const;
  double modifier(const GameplayConfig& cfg) const;        // added to odds and performance
  bool critical(const GameplayConfig& cfg, Need n) const;  // below mood.criticalBelow
  // The need that most wants attention (lowest value x weight-adjusted), for
  // Autopilot and the HUD's nudge.
  Need mostUrgent(const GameplayConfig& cfg) const;

  // Hours spent in each band since the last resetSeasonStats (health reads it).
  const std::array<double, kMoodBandCount>& bandHours() const { return bandHours_; }
  double miserableShare() const;
  void resetSeasonStats() { bandHours_.fill(0.0); }

private:
  // True when another step of this activity would change no need.
  bool settled(const GameplayConfig& cfg, Stage stage, const ActivityDef* activity, const DrainScale* drain) const;

  std::array<double, kNeedCount> values_{};
  std::vector<ActiveMoodlet> moodlets_;
  std::array<double, kMoodBandCount> bandHours_{};
};

MoodBand bandFor(const MoodConfig& cfg, double mood);
double modifierFor(const MoodConfig& cfg, MoodBand b);

} // namespace ihg
