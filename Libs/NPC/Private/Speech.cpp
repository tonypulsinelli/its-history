// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
#include "ItsHistoryNPC/Speech.h"

#include "ItsHistoryNPC/Json.h"

#include "Hash.h"

namespace ihnpc {

using namespace detail;

bool TalkBank::empty() const {
  for (size_t b = 0; b < size_t(Band::Count); ++b)
    if (!opener[b].empty()) return false;
  return true;
}

namespace {
bool parseBand(const std::string& s, Band& out) {
  for (size_t b = 0; b < size_t(Band::Count); ++b) {
    if (s == toString(Band(b))) { out = Band(b); return true; }
  }
  return false;
}
void strings(const JsonValue* v, std::vector<std::string>& out) {
  if (!v || v->type != JsonValue::Type::Array) return;
  for (const JsonValue& s : v->array) if (s.type == JsonValue::Type::String && !s.string.empty()) out.push_back(s.string);
}
} // namespace

bool loadTalkBank(const std::string& text, TalkBank& out, std::string& error) {
  out = TalkBank();
  JsonValue root;
  if (!parseJson(text, root, error)) { error = "interactions.json: " + error; return false; }
  const JsonValue* list = root.get("interactions");
  if (!list || list->type != JsonValue::Type::Array) { error = "interactions.json: no interactions"; return false; }
  for (const JsonValue& i : list->array) {
    const JsonValue* id = i.get("id");
    if (!id || id->type != JsonValue::Type::String || id->string != "talk") continue;
    const JsonValue* lines = i.get("lines");
    if (!lines || lines->type != JsonValue::Type::Object) break;
    for (const auto& kv : lines->object) {
      Band b;
      if (!parseBand(kv.first, b)) continue; // a band this library doesn't know yet: skip, don't fail
      strings(kv.second.get("actor"), out.opener[size_t(b)]);
      strings(kv.second.get("reply"), out.reply[size_t(b)]);
    }
  }
  if (out.empty()) { error = "interactions.json: no talk lines"; return false; }
  return true;
}

bool fillTokens(const std::string& line, const std::map<std::string, std::string>& tokens, std::string& out) {
  std::string r;
  r.reserve(line.size() + 16);
  size_t k = 0;
  while (k < line.size()) {
    if (line[k] == '{') {
      const size_t close = line.find('}', k + 1);
      if (close == std::string::npos) return false;
      auto it = tokens.find(line.substr(k + 1, close - k - 1));
      if (it == tokens.end() || it->second.empty()) return false;
      r += it->second;
      k = close + 1;
    } else {
      r += line[k++];
    }
  }
  out = r;
  return true;
}

std::string pickLine(const TalkBank& bank, Band band, bool reply, const std::map<std::string, std::string>& tokens,
                     uint64_t salt) {
  if (size_t(band) >= size_t(Band::Count)) return std::string();
  // Narrative writes talk lines in pairs: reply[i] answers opener[i]. Pick the
  // pair (from a hashed start, the first whose lines can both be filled) and
  // say one side of it, so an opener and its reply with the same salt match.
  const std::vector<std::string>& open = bank.opener[size_t(band)];
  const std::vector<std::string>& back = bank.reply[size_t(band)];
  if (open.empty()) return std::string();
  const size_t n = open.size();
  const size_t start = size_t(mix(salt) % uint64_t(n));
  for (size_t k = 0; k < n; ++k) {
    const size_t i = (start + k) % n;
    std::string a, b;
    if (!fillTokens(open[i], tokens, a)) continue;
    const bool hasReply = i < back.size() && fillTokens(back[i], tokens, b);
    if (reply) {
      if (hasReply) return b;
      continue;
    }
    return a;
  }
  return std::string();
}

// --- npc_lines.json -----------------------------------------------------------

namespace {
const char* kFeelingNames[] = {"loved", "liked", "neutral", "disliked", "hated"};
const char* kLineKindNames[] = {"condolence", "condolenceReply", "weddingCongrats", "weddingCongratsReply",
                                "greeting", "greetingReply", "farewell", "remember"};
const char* kTimeNames[] = {"morning", "afternoon", "evening", "night"};
const char* kSeasonNames[] = {"spring", "summer", "autumn", "winter"};

void byName(const JsonValue* obj, const char* const* names, size_t count, std::vector<std::string>* out) {
  if (!obj || obj->type != JsonValue::Type::Object) return;
  for (size_t k = 0; k < count; ++k) strings(obj->get(names[k]), out[k]);
}

std::string pickFrom(const std::vector<std::string>& pool, const std::map<std::string, std::string>& tokens, uint64_t salt) {
  if (pool.empty()) return std::string();
  const size_t n = pool.size();
  const size_t start = size_t(mix(salt) % uint64_t(n));
  for (size_t k = 0; k < n; ++k) {
    std::string out;
    if (fillTokens(pool[(start + k) % n], tokens, out)) return out;
  }
  return std::string();
}
} // namespace

const char* toString(Feeling f) { return size_t(f) < size_t(Feeling::Count) ? kFeelingNames[size_t(f)] : "?"; }
const char* toString(LineKind k) { return size_t(k) < size_t(LineKind::Count) ? kLineKindNames[size_t(k)] : "?"; }

Feeling feelingOf(const Tuning& t, Band band, double affinity) {
  switch (band) {
    case Band::Close: return Feeling::Loved;
    case Band::Partner:
    case Band::Family:
      // Kin and spouses who can't stand each other still don't say "I love you".
      if (affinity <= t.bands.enemyAffinity) return Feeling::Hated;
      if (affinity <= t.bands.dislikedAffinity) return Feeling::Disliked;
      if (band == Band::Partner) return Feeling::Loved;
      return affinity >= t.bands.closeAffinity ? Feeling::Loved : Feeling::Liked;
    case Band::Enemy: return Feeling::Hated;
    case Band::Friend: return Feeling::Liked;
    default: return affinity <= t.bands.dislikedAffinity ? Feeling::Disliked : Feeling::Neutral;
  }
}

bool NpcLines::empty() const {
  for (size_t k = 0; k < size_t(LineKind::Count); ++k)
    for (size_t f = 0; f < size_t(Feeling::Count); ++f)
      if (!byFeeling[k][f].empty()) return false;
  return true;
}

bool loadNpcLines(const std::string& text, NpcLines& out, std::string& error) {
  out = NpcLines();
  JsonValue root;
  if (!parseJson(text, root, error)) { error = "npc_lines.json: " + error; return false; }
  const JsonValue* banks = root.get("banks");
  if (!banks || banks->type != JsonValue::Type::Object) { error = "npc_lines.json: no banks"; return false; }
  for (size_t k = 0; k < size_t(LineKind::Count); ++k) {
    const JsonValue* bank = banks->get(kLineKindNames[k]);
    if (!bank) continue; // a bank Narrative hasn't written: that kind stays wordless
    byName(bank->get("byBand"), kFeelingNames, size_t(Feeling::Count), out.byFeeling[k]);
    byName(bank->get("byBandChild"), kFeelingNames, size_t(Feeling::Count), out.child[k]);
    if (LineKind(k) == LineKind::Greeting) {
      byName(bank->get("byTimeOfDay"), kTimeNames, 4, out.timeOfDay);
      byName(bank->get("bySeason"), kSeasonNames, 4, out.season);
    }
  }
  if (out.empty()) { error = "npc_lines.json: no lines"; return false; }
  return true;
}

std::string pickNpcLine(const NpcLines& lines, LineKind kind, Feeling feeling, bool child,
                        const std::map<std::string, std::string>& tokens, uint64_t salt) {
  if (size_t(kind) >= size_t(LineKind::Count) || size_t(feeling) >= size_t(Feeling::Count)) return std::string();
  const std::vector<std::string>& kids = lines.child[size_t(kind)][size_t(feeling)];
  return pickFrom(child && !kids.empty() ? kids : lines.byFeeling[size_t(kind)][size_t(feeling)], tokens, salt);
}

std::string pickGreeting(const NpcLines& lines, const Tuning& t, Feeling feeling, int minute, Season season,
                         const std::map<std::string, std::string>& tokens, uint64_t salt) {
  const uint64_t h = mix(salt ^ 0x5851F42D4C957F2Dull);
  const double roll = double(h >> 11) * (1.0 / 9007199254740992.0);
  if (roll < t.greetingAsideShare) {
    // Half the asides are about the time of day, half about the season.
    const int m = ((minute % 1440) + 1440) % 1440;
    const size_t tod = m >= 300 && m < 720 ? 0 : m >= 720 && m < 1020 ? 1 : m >= 1020 && m < 1260 ? 2 : 3;
    const bool bySeason = (h & 1u) != 0;
    const std::vector<std::string>& pool = bySeason ? lines.season[size_t(season) & 3u] : lines.timeOfDay[tod];
    std::string aside = pickFrom(pool, tokens, salt);
    if (!aside.empty()) return aside;
  }
  return pickNpcLine(lines, LineKind::Greeting, feeling, false, tokens, salt);
}

} // namespace ihnpc
