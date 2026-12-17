// Tests for the Notebook's Finds page (Libs/UI Finds.cpp, card UI-26).
#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/Finds.h"
#include "TestFramework.h"

using namespace ih::ui;

namespace {
FindInput rec(int id, FindKind kind, const std::string& text, bool echo = false, int readOrder = 0) {
  FindInput r;
  r.id = id;
  r.kind = kind;
  r.text = text;
  r.echo = echo;
  r.readOrder = readOrder;
  return r;
}
}  // namespace

TEST_CASE(ui_finds_empty) {
  const FindsVM vm = buildFinds({}, {});
  CHECK(vm.isEmpty && vm.header == "Finds" && !vm.empty.empty());
  CHECK(vm.finds.empty() && vm.homes.empty());
}

TEST_CASE(ui_finds_lines_kept_as_written) {
  FindInput r = rec(3, FindKind::DeathRecord, "TOWN OF MARROW FALLS / REGISTER OF DEATHS\r\nAnn Bell, aged 34.\nBuried at St Mark's.\n\n");
  r.yearWritten = 61;
  r.place = "Town Hall";
  const FindsVM vm = buildFinds({r}, {});
  CHECK(!vm.isEmpty && vm.finds.size() == 1);
  const FindRowVM& row = vm.finds[0];
  CHECK(row.heading == "From the Register of Deaths");
  CHECK(row.lines.size() == 3);
  CHECK(row.lines[0] == "TOWN OF MARROW FALLS / REGISTER OF DEATHS"); // no re-casing, \r dropped
  CHECK(row.lines[1] == "Ann Bell, aged 34.");
  CHECK(row.meta == "Year 61 \xC2\xB7 Town Hall");
  CHECK(row.wear.empty() && !row.echo && row.echoLine.empty());
  CHECK(findKindKey(FindKind::DeathRecord) == "notebook_record_death_record");
  CHECK(findKindKey(FindKind::DeadLetter) == "notebook_record_dead_letter");
}

TEST_CASE(ui_finds_order_echo_first_then_latest) {
  const FindsVM vm = buildFinds({rec(1, FindKind::Newspaper, "a", false, 5), rec(2, FindKind::Headstone, "b", true, 1),
                                 rec(3, FindKind::Diary, "c", false, 9), rec(2, FindKind::Headstone, "dup", true, 7),
                                 rec(-1, FindKind::Diary, "bad")},
                                {});
  CHECK(vm.finds.size() == 3);
  CHECK(vm.finds[0].id == 2 && vm.finds[0].echo && vm.finds[0].echoLine == "This one feels like yours.");
  CHECK(vm.finds[0].heading == "Read at the cemetery" && vm.finds[0].lines[0] == "b"); // first copy kept
  CHECK(vm.finds[1].id == 3 && vm.finds[2].id == 1);
}

TEST_CASE(ui_finds_worn_and_custom_words) {
  FindInput r = rec(4, FindKind::Letter, "Dear you,");
  r.condition = 20;
  FindsWords w;
  w.kindHeadings.assign(11, "");
  w.kindHeadings[static_cast<size_t>(FindKind::Letter)] = "A letter in a drawer";
  const FindsVM vm = buildFinds({r}, {}, w);
  CHECK(vm.finds[0].wear == "Hard to read in places.");
  CHECK(vm.finds[0].heading == "A letter in a drawer");
  // An out-of-range kind falls back to a diary, never reads past the tables.
  FindInput odd = rec(5, static_cast<FindKind>(200), "x");
  CHECK(buildFinds({odd}, {}).finds[0].heading == "From a diary");
}

TEST_CASE(ui_finds_safety) {
  // A suicide's method never shows on a register or a stone about that person.
  FindInput r = rec(6, FindKind::Headstone, "HERE LIES\nAnn Bell died (hanged herself) at 34");
  r.subjectName = "Ann Bell";
  r.subjectSuicide = true;
  const FindsVM vm = buildFinds({r}, {});
  for (const std::string& s : findsStrings(vm)) CHECK_MSG(s.find("hanged") == std::string::npos, s);
  // Intimate wording anywhere: the page says only that something private happened.
  FindInput d = rec(7, FindKind::Diary, "Monday.\nWe made love by the river.");
  const FindsVM v2 = buildFinds({d}, {});
  CHECK(v2.finds[0].lines.size() == 1 && v2.finds[0].lines[0] == "Something private happened.");
  for (const std::string& s : findsStrings(v2)) CHECK_MSG(!containsIntimateWording(s), s);
  // Long pages are capped: 40 lines, and long lines cut on a character boundary.
  std::string many;
  for (int i = 0; i < 100; ++i) many += "line\n";
  const FindsVM longPage = buildFinds({rec(8, FindKind::Newspaper, many)}, {});
  CHECK(longPage.finds[0].lines.size() == 41 && longPage.finds[0].lines.back() == "..."); // 40 lines, then a mark
  CHECK(buildFinds({rec(10, FindKind::Newspaper, "a\nb\n")}, {}).finds[0].lines.size() == 2);
  std::string wide;
  for (int i = 0; i < 400; ++i) wide += "\xC3\xA9";
  const std::string cut = buildFinds({rec(9, FindKind::Newspaper, wide)}, {}).finds[0].lines[0];
  CHECK(cut.size() <= 603 && cut.compare(cut.size() - 3, 3, "...") == 0);
  CHECK((static_cast<unsigned char>(cut[cut.size() - 4]) & 0xC0) != 0xC0); // no lead byte left dangling
}

TEST_CASE(ui_finds_homes_are_feelings) {
  const FindsVM vm = buildFinds({}, {{11, "14 Wren Street", 2}, {12, "3 Mill Lane", 5}, {11, "14 Wren Street", 9}, {-1, "x", 1}});
  CHECK(!vm.isEmpty && vm.homes.size() == 2);
  CHECK(vm.homes[0].buildingId == 12 && vm.homes[1].buildingId == 11);
  CHECK(vm.homes[0].line == "You lived here once. Only you feel it.");
  CHECK(vm.homesHeader == "Houses that felt like home");
}
