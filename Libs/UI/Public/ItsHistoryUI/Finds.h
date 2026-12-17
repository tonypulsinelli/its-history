#pragma once
// Notebook "Finds" (card UI-26): what this life has found and read that a past
// self left behind or that tells of one: headstones, registers, letters, deeds,
// diaries, newspapers, the Almanac, and the homes a past self lived in.
//
// Knowledge-gated: only records THIS life has read (ink, any reader may know
// them) are listed with their words. A home is listed only once this life has
// stood near it and felt it, and then only as a feeling (pencil: "Only you
// feel it."), never as a fact the character can say. Echo amber marks the finds
// that touch a past self.
//
// Engine-independent and sim-free like GameplayCards: plain inputs mirror the
// Unreal views (FIHRecordView, FIHBuildingView). The record's words are the
// sim's Record::text as written (Narrative renders them): line breaks kept,
// nothing re-cased, every line through safeText, and a suicide's method never
// shown (withoutSuicideMethodIfPresent when the subject died by suicide).
#include <string>
#include <vector>

namespace ih {
namespace ui {

// Same order as EIHRecordKind.
enum class FindKind : unsigned char {
  BirthRecord, DeathRecord, MarriageRecord, Deed, Newspaper, Diary, Letter, DeadLetter, Headstone, Almanac, Will
};

struct FindInput {
  int id = -1;
  FindKind kind = FindKind::Diary;
  std::string title;      // FIHRecordView::Title (may be empty)
  std::string text;       // FIHRecordView::Text, as the sim wrote it
  int yearWritten = 0;
  std::string place;      // the building's name, empty when unknown
  double condition = 100; // 0..100; worn pages read "hard to read in places"
  bool echo = false;      // about or by a past self
  // The subject's full name and whether they died by suicide (the method never shows).
  std::string subjectName;
  bool subjectSuicide = false;
  int readOrder = 0;      // larger = shown higher (the caller's order: read or written, newest first)
};

struct FoundHomeInput {
  int buildingId = -1;
  std::string name;       // "14 Wren Street"
  int feltOrder = 0;      // when this life first felt it: larger = later
};

struct FindRowVM {
  int id = -1;
  std::string heading;    // "From the Register of Deaths" (per kind)
  std::string title;
  std::vector<std::string> lines; // the record's words, one entry per line
  std::string meta;       // "Written in 1987 · Town Hall"
  std::string wear;       // "Hard to read in places." or empty
  bool echo = false;
  std::string echoLine;   // under an amber find, else empty
};

struct FoundHomeRowVM {
  int buildingId = -1;
  std::string name;
  std::string line;       // "You lived here once. Only you feel it."
};

struct FindsVM {
  std::string header;          // tab label: "Finds"
  std::string empty;           // nothing found yet
  bool isEmpty = true;
  std::vector<FindRowVM> finds;     // amber first, then the most recently read
  std::string homesHeader;
  std::vector<FoundHomeRowVM> homes; // most recently felt first
};

// Narrative's ui_strings.json ids, with the English used when a key is missing.
struct FindsWords {
  std::string header = "Finds";
  // English defaults = Narrative's first variant of each ui_strings.json id (NAR-18).
  std::string empty = "Nothing here yet. The town keeps more than it lets on.";
  std::string echo = "This one feels like yours.";
  std::string homesHeader = "Houses that felt like home";
  std::string homeLine = "You lived here once. Only you feel it.";
  std::string wear = "Hard to read in places.";
  std::vector<std::string> kindHeadings; // by FindKind; empty or short = defaults
};

// Default heading for a record kind ("From the Register of Deaths").
std::string findKindHeading(FindKind kind);
// The ui_strings.json id for a kind's heading: "notebook_record_death_record".
std::string findKindKey(FindKind kind);

FindsVM buildFinds(const std::vector<FindInput>& records, const std::vector<FoundHomeInput>& homes,
                   const FindsWords& words = FindsWords());

// Every string a FindsVM shows, for the content checks.
std::vector<std::string> findsStrings(const FindsVM& vm);

}  // namespace ui
}  // namespace ih
