// Notebook "Finds" (UI-26): records this life has read, and homes it has felt.
#include "ItsHistoryUI/Finds.h"

#include "ItsHistoryUI/UIText.h"

#include <algorithm>

#include "ItsHistoryUI/ContentSafety.h"

namespace ih {
namespace ui {

namespace {

constexpr size_t kMaxLines = 40;      // a register page, a letter: never a wall
constexpr size_t kMaxLineBytes = 600; // one line of a newspaper column at most
constexpr size_t kMaxFinds = 200;
constexpr size_t kMaxHomes = 50;
constexpr double kWornBelow = 40.0;

// Narrative's ui_strings.json ids are lowercase snake_case: "notebook_record_death_record".
const char* const kKindKeys[] = {"birth_record", "death_record", "marriage_record", "deed", "newspaper", "diary",
                                 "letter", "dead_letter", "headstone", "almanac", "will"};
constexpr size_t kKinds = sizeof(kKindKeys) / sizeof(kKindKeys[0]);

size_t kindIndex(FindKind k) {
  const size_t i = static_cast<size_t>(k);
  return i < kKinds ? i : static_cast<size_t>(FindKind::Diary);
}

bool blank(const std::string& s) { return s.find_first_not_of(" \t\r\n") == std::string::npos; }

// Cuts at a UTF-8 character boundary.
std::string clip(const std::string& s, size_t maxBytes) {
  if (s.size() <= maxBytes) return s;
  size_t cut = maxBytes;
  while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) --cut;
  return s.substr(0, cut) + "...";
}

std::vector<std::string> recordLines(const FindInput& r) {
  std::string text = r.text;
  if (r.subjectSuicide && !r.subjectName.empty()) text = withoutSuicideMethodIfPresent(text, r.subjectName);
  // One intimate word anywhere and the page says only that something private happened.
  if (containsIntimateWording(text)) return {safeText(text)};
  std::vector<std::string> lines;
  size_t start = 0;
  while (start <= text.size() && lines.size() < kMaxLines) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(start, end - start);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    lines.push_back(safeText(clip(line, kMaxLineBytes)));
    start = end + 1;
  }
  const bool cut = start < text.size() && lines.size() >= kMaxLines;
  while (!lines.empty() && blank(lines.back())) lines.pop_back();
  if (cut) lines.push_back("...");
  while (!lines.empty() && blank(lines.front())) lines.erase(lines.begin());
  return lines;
}

// A Narrative row, or blank when that shared table isn't loaded (never the raw key).
std::string narr(const std::string& key) { return uiPattern(key) ? tr(key) : std::string(); }

}  // namespace

std::string findKindHeading(FindKind kind) {
  return narr("strings.notebook_record_" + std::string(kKindKeys[kindIndex(kind)]) + ".text");
}

std::string findKindKey(FindKind kind) { return std::string("notebook_record_") + kKindKeys[kindIndex(kind)]; }

FindsVM buildFinds(const std::vector<FindInput>& records, const std::vector<FoundHomeInput>& homes,
                   const FindsWords& words) {
  FindsVM vm;
  vm.header = safeText(blank(words.header) ? narr("strings.notebook_finds_header.text") : words.header);
  vm.empty = safeText(blank(words.empty) ? narr("strings.notebook_finds_empty.text.v0") : words.empty);
  vm.homesHeader = safeText(blank(words.homesHeader) ? narr("strings.notebook_finds_house_header.text") : words.homesHeader);
  const std::string echoWords = blank(words.echo) ? narr("strings.notebook_finds_echo.text.v0") : words.echo;
  const std::string wearWords = blank(words.wear) ? tr("ui.notebook.finds_wear") : words.wear;
  const std::string homeWords = blank(words.homeLine) ? tr("ui.notebook.finds_home_line") : words.homeLine;

  std::vector<const FindInput*> order;
  for (const FindInput& r : records) {
    if (r.id < 0) continue;
    if (std::any_of(order.begin(), order.end(), [&r](const FindInput* o) { return o->id == r.id; })) continue;
    order.push_back(&r);
  }
  // Amber first, then the most recently read; ties by id so the page is stable.
  std::stable_sort(order.begin(), order.end(), [](const FindInput* a, const FindInput* b) {
    if (a->echo != b->echo) return a->echo;
    if (a->readOrder != b->readOrder) return a->readOrder > b->readOrder;
    return a->id < b->id;
  });
  for (const FindInput* r : order) {
    if (vm.finds.size() >= kMaxFinds) break;
    FindRowVM row;
    row.id = r->id;
    const size_t k = kindIndex(r->kind);
    const std::string custom = k < words.kindHeadings.size() ? words.kindHeadings[k] : std::string();
    row.heading = safeText(blank(custom) ? findKindHeading(r->kind) : custom);
    row.title = safeText(clip(r->title, 200));
    row.lines = recordLines(*r);
    std::string meta;
    if (r->yearWritten > 0) meta = tr("ui.skip.year", {{"year", r->yearWritten}});
    const std::string place = safeText(clip(r->place, 120));
    if (!blank(place)) meta = meta.empty() ? place : tr("ui.notebook.finds_meta", {{"year", meta}, {"place", place}});
    row.meta = meta;
    if (r->condition < kWornBelow) row.wear = safeText(wearWords);
    row.echo = r->echo;
    if (r->echo) row.echoLine = safeText(echoWords);
    vm.finds.push_back(std::move(row));
  }

  std::vector<const FoundHomeInput*> homeOrder;
  for (const FoundHomeInput& h : homes) {
    if (h.buildingId < 0) continue;
    if (std::any_of(homeOrder.begin(), homeOrder.end(),
                    [&h](const FoundHomeInput* o) { return o->buildingId == h.buildingId; }))
      continue;
    homeOrder.push_back(&h);
  }
  std::stable_sort(homeOrder.begin(), homeOrder.end(), [](const FoundHomeInput* a, const FoundHomeInput* b) {
    if (a->feltOrder != b->feltOrder) return a->feltOrder > b->feltOrder;
    return a->buildingId < b->buildingId;
  });
  for (const FoundHomeInput* h : homeOrder) {
    if (vm.homes.size() >= kMaxHomes) break;
    FoundHomeRowVM row;
    row.buildingId = h->buildingId;
    row.name = safeText(clip(h->name, 120));
    row.line = safeText(homeWords);
    vm.homes.push_back(std::move(row));
  }
  vm.isEmpty = vm.finds.empty() && vm.homes.empty();
  return vm;
}

std::vector<std::string> findsStrings(const FindsVM& vm) {
  std::vector<std::string> out = {vm.header, vm.empty, vm.homesHeader};
  for (const FindRowVM& r : vm.finds) {
    out.push_back(r.heading);
    out.push_back(r.title);
    out.insert(out.end(), r.lines.begin(), r.lines.end());
    out.push_back(r.meta);
    out.push_back(r.wear);
    out.push_back(r.echoLine);
  }
  for (const FoundHomeRowVM& h : vm.homes) {
    out.push_back(h.name);
    out.push_back(h.line);
  }
  return out;
}

}  // namespace ui
}  // namespace ih
