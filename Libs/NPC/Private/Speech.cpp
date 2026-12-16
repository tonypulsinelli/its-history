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

} // namespace ihnpc
