// Tests for the Notebook's Signs page and omen toasts (Libs/UI Signs.cpp, card UI-21).
#include <string>
#include "ItsHistoryUI/ContentSafety.h"
#include "ItsHistoryUI/Signs.h"
#include "TestFramework.h"

using namespace ih::ui;

namespace {
SignInput sign(const char* id, const char* kind, bool read, bool met, const char* text) {
  SignInput s;
  s.id = id;
  s.kind = kind;
  s.read = read;
  s.met = met;
  s.almanacText = text;
  return s;
}
} // namespace

TEST_CASE(ui_signs_unread_show_only_where_to_read) {
  const std::vector<SignRowVM> rows = buildSignRows(
      {sign("beloved", "friends", false, false, ""), sign("vows", "married", true, true, "You will be married."),
       sign("hidden", "kids", false, true, "Leaked if shown.")});
  CHECK(rows.size() == 3);
  CHECK(rows[0].index == 0 && !rows[0].read && rows[0].text == signsUnreadText() && rows[0].hint == almanacHint());
  CHECK(rows[0].id.empty() && rows[0].kind.empty());
  CHECK(rows[1].read && rows[1].id == "vows" && rows[1].kind == "married" && rows[1].met);
  CHECK(rows[1].text == "You will be married." && rows[1].hint == almanacReadHint());
  // Unread: text never shown even if it was passed in; met still is.
  CHECK(!rows[2].read && rows[2].text == signsUnreadText() && rows[2].id.empty() && rows[2].met);
  // Read but empty text counts as unread; intimate wording never shows.
  const std::vector<SignRowVM> odd = buildSignRows({sign("a", "k", true, false, ""), sign("b", "k", true, false, "They made love.")});
  CHECK(!odd[0].read && odd[0].text == signsUnreadText());
  CHECK(odd[1].text == safeText("They made love.") && odd[1].text != "They made love.");
}

TEST_CASE(ui_signs_gate_the_omen_toasts) {
  const std::vector<SignInput> signs = {sign("vows", "married", true, false, "You will be married."),
                                        sign("beloved", "friends", false, false, "")};
  OmenToastVM met;
  met.news = OmenNews::CameToPass;
  met.title = "A sign came to pass";
  met.text = "You will be married.";
  CHECK(gateOmenToast(met, signs).text == "You will be married.");
  met.text = "You will have five friends.";
  const OmenToastVM hidden = gateOmenToast(met, signs);
  CHECK(hidden.text == signMetUnreadText() && hidden.title == "A sign came to pass" && hidden.hint == almanacHint());
  OmenToastVM dealt;
  dealt.news = OmenNews::Dealt;
  dealt.text = "You will have five friends.";
  CHECK(gateOmenToast(dealt, signs).text == signsUnreadText());
  OmenToastVM all;
  all.news = OmenNews::AllMet;
  all.text = "Every sign";
  CHECK(gateOmenToast(all, signs).text == "Every sign");
  // No Signs at all (no gameplay): nothing is read, so nothing shows.
  CHECK(gateOmenToast(dealt, {}).text == signsUnreadText());
}
