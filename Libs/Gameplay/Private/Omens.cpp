#include "ItsHistoryGameplay/Omens.h"

#include "ItsHistoryGameplay/Rng.h"
#include "Json.h"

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
  if (kind == "enemy") return c.hasEnemy ? 1.0 : (c.enemyNear < 0 ? 0.0 : (c.enemyNear > 1 ? 1.0 : c.enemyNear));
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

SignBand omenNearBand(const std::string& kind, int param, const OmenCounts& c) {
  if (kind == "married") return c.coupled ? SignBand::Strong : (c.courting ? SignBand::Faint : SignBand::None);
  if (kind == "child") {
    const int need = param < 1 ? 1 : param;
    return need >= 2 && c.children == need - 1 ? SignBand::Faint : SignBand::None;
  }
  if (kind == "past_headstone") return c.knowsPastHeadstone ? SignBand::Faint : SignBand::None;
  if (kind == "past_record")
    return c.pastRecordAtHome ? SignBand::Strong : (c.knowsPastRecord ? SignBand::Faint : SignBand::None);
  if (kind == "past_story")
    return c.pastStoryAtHome ? SignBand::Strong : (c.pastStoryNearby ? SignBand::Faint : SignBand::None);
  return SignBand::None;
}

// Intensity starts faint (kFaintFloor) so the first sign is noticeable, then climbs.
static const double kFaintFloor = 0.2;

double bandFloorProgress(const SignsConfig& cfg, SignBand band) {
  switch (band) {
  case SignBand::None: return 0.0;
  case SignBand::Faint: return cfg.signsFrom;
  case SignBand::Strong: {
    const double t = (cfg.strongFrom - kFaintFloor) / (1.0 - kFaintFloor);
    return cfg.signsFrom + (t < 0 ? 0.0 : t) * (1.0 - cfg.signsFrom);
  }
  case SignBand::Peak: return 1.0;
  }
  return 0.0;
}

double omenProgress(const SignsConfig& cfg, const std::string& kind, int param, const OmenCounts& c) {
  const double raw = omenProgress(kind, param, c);
  const double floor = bandFloorProgress(cfg, omenNearBand(kind, param, c));
  return floor > raw ? floor : raw;
}

double signIntensity(const SignsConfig& cfg, double p) {
  if (p < cfg.signsFrom) return 0.0;
  if (p >= 1.0) return 1.0;
  const double span = 1.0 - cfg.signsFrom;
  return span > 0 ? kFaintFloor + (1.0 - kFaintFloor) * (p - cfg.signsFrom) / span : 1.0;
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
  r.progress = met ? 1.0 : omenProgress(cfg, kind, param, c);
  r.intensity = signIntensity(cfg, r.progress);
  r.band = signBand(cfg, r.intensity);
  // A step's band is a floor: the progress round trip can land a hair under it
  // with tuned signsFrom/strongFrom, so never read lower than the step itself.
  if (!met) {
    const SignBand near = omenNearBand(kind, param, c);
    if (int(near) > int(r.band)) r.band = near;
  }
  // Peak is the sim's word: counts can reach 1 up to a week before the sim's
  // weekly check marks the omen met, and until then the hint stays Strong.
  if (!met && r.band == SignBand::Peak) r.band = SignBand::Strong;
  return r;
}

// --- hint lines -----------------------------------------------------------------------------

const SignHints* SignHintBank::find(const std::string& omenId) const {
  for (const SignHints& h : omens)
    if (h.omen == omenId) return &h;
  return nullptr;
}

namespace {

void readLines(const json::Value* arr, std::vector<SignHintLine>& out) {
  if (!arr || arr->type != json::Value::Type::Array) return;
  for (const json::Value& l : arr->items) {
    if (l.type != json::Value::Type::Object) continue;
    const json::Value* text = l.get("text");
    if (!text || text->type != json::Value::Type::String || text->s.empty()) continue;
    const json::Value* channel = l.get("channel");
    SignHintLine line;
    line.channel = channel && channel->type == json::Value::Type::String ? channel->s : std::string();
    line.text = text->s;
    out.push_back(line);
  }
}

void readOmen(const std::string& id, const json::Value& o, SignHintBank& bank) {
  if (id.empty() || o.type != json::Value::Type::Object) return;
  const json::Value* hints = o.get("hints");
  if (!hints || hints->type != json::Value::Type::Object) return;
  SignHints h;
  h.omen = id;
  readLines(hints->get("faint"), h.faint);
  readLines(hints->get("strong"), h.strong);
  if (!h.faint.empty() || !h.strong.empty()) bank.omens.push_back(h);
}

} // namespace

bool parseSignHints(const std::string& text, SignHintBank& out, std::string& error) {
  json::Value root;
  if (!json::parse(text, root, error)) return false;
  const json::Value* schema = root.type == json::Value::Type::Object ? root.get("schema") : nullptr;
  if (!schema || schema->type != json::Value::Type::String || schema->s.rfind("its-history/narrative/rare_events@", 0) != 0) {
    error = "not an its-history/narrative/rare_events file";
    return false;
  }
  SignHintBank bank;
  const json::Value* omens = root.get("almanacOmens");
  if (omens && omens->type == json::Value::Type::Object) {
    for (const auto& f : omens->fields) {
      if (f.first == "omens" && f.second.type == json::Value::Type::Array) {
        for (const json::Value& o : f.second.items) {
          const json::Value* id = o.type == json::Value::Type::Object ? o.get("id") : nullptr;
          if (id && id->type == json::Value::Type::String) readOmen(id->s, o, bank);
        }
      } else {
        readOmen(f.first, f.second, bank); // almanacOmens.<omen id>.hints
      }
    }
  }
  out = bank;
  return true;
}

const SignHintLine* pickSignHint(const SignHintBank& bank, const SignsConfig& cfg, const std::string& omenId,
                                 SignBand band, double ageYears, uint64_t personSeed, int omenIndex) {
  if (band != SignBand::Faint && band != SignBand::Strong) return nullptr;
  if (ageYears < cfg.hintsFromAge) return nullptr;
  const SignHints* h = bank.find(omenId);
  if (!h) return nullptr;
  const std::vector<SignHintLine>& lines = band == SignBand::Faint ? h->faint : h->strong;
  if (lines.empty()) return nullptr;
  const uint64_t tag = band == SignBand::Faint ? salt("sign_hint_faint") : salt("sign_hint_strong");
  size_t i = size_t(roll01(personSeed, int64_t(omenIndex), tag) * double(lines.size()));
  if (i >= lines.size()) i = lines.size() - 1;
  return &lines[i];
}

} // namespace ihg
