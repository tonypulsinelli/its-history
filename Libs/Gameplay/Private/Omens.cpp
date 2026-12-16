#include "ItsHistoryGameplay/Omens.h"

namespace ihg {

const char* const kOmenKinds[kOmenKindCount] = {
    "friends", "enemy", "married", "child", "age", "diaries", "past_headstone", "past_record", "past_story", "home_again",
};

bool isKnownOmenKind(const std::string& kind) {
  for (const char* k : kOmenKinds)
    if (kind == k) return true;
  return false;
}

static double frac(double have, double need) {
  if (need <= 0) return have > 0 ? 1.0 : 0.0;
  const double f = have / need;
  return f < 0 ? 0 : (f > 1 ? 1 : f);
}

double omenProgress(const std::string& kind, int param, const OmenCounts& c) {
  if (kind == "friends") return frac(c.friendsNow, param);
  if (kind == "enemy") return c.hasEnemy ? 1.0 : 0.0;
  if (kind == "married") return c.married ? 1.0 : 0.0;
  if (kind == "child") return frac(c.children, param < 1 ? 1 : param);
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

const char* toString(SignBand b) {
  switch (b) {
  case SignBand::None: return "none";
  case SignBand::Faint: return "faint";
  case SignBand::Strong: return "strong";
  case SignBand::Peak: return "peak";
  }
  return "none";
}

SignBand signBand(const SignsConfig& cfg, double i) {
  if (i <= 0.0) return SignBand::None;
  if (i >= 1.0) return SignBand::Peak;
  return i < cfg.strongFrom ? SignBand::Faint : SignBand::Strong;
}

SignReading readSign(const SignsConfig& cfg, const std::string& kind, int param, const OmenCounts& c, bool met) {
  SignReading r;
  r.progress = met ? 1.0 : omenProgress(kind, param, c);
  r.intensity = signIntensity(cfg, r.progress);
  r.band = signBand(cfg, r.intensity);
  // Peak is the sim's word: counts can reach 1 up to a week before the sim's
  // weekly check marks the omen met, and until then the hint stays Strong.
  if (!met && r.band == SignBand::Peak) r.band = SignBand::Strong;
  return r;
}

} // namespace ihg
