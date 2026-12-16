#include "ItsHistoryGameplay/Omens.h"

namespace ihg {

static double frac(double have, double need) {
  if (need <= 0) return have > 0 ? 1.0 : 0.0;
  const double f = have / need;
  return f < 0 ? 0 : (f > 1 ? 1 : f);
}

double omenProgress(const std::string& kind, int param, const OmenCounts& c) {
  if (kind == "friends") return frac(c.friendsNow, param);
  if (kind == "enemy") return c.hasEnemy ? 1.0 : 0.0;
  if (kind == "married") return c.married ? 1.0 : 0.0;
  if (kind == "child") return frac(c.children, param);
  if (kind == "age") return frac(c.ageYears, param);
  if (kind == "diaries") return frac(c.diaries, param);
  if (kind == "past_headstone") return c.pastHeadstone ? 1.0 : 0.0;
  if (kind == "past_record") return c.pastRecord ? 1.0 : 0.0;
  if (kind == "past_story") return c.pastStory ? 1.0 : 0.0;
  if (kind == "home_again") return c.homeAgain ? 1.0 : 0.0;
  return 0.0;
}

double signIntensity(const SignsConfig& cfg, double p) {
  if (p < cfg.signsFrom) return 0.0;
  if (p >= 1.0) return 1.0;
  const double span = 1.0 - cfg.signsFrom;
  // Starts faint (0.2) so the first sign is noticeable, then climbs.
  return span > 0 ? 0.2 + 0.8 * (p - cfg.signsFrom) / span : 1.0;
}

} // namespace ihg
