// Notebook Signs and omen toasts gated by the Almanac (card UI-21).
#include "ItsHistoryUI/Signs.h"

namespace ih {
namespace ui {

const char* const kSignsUnread = "Your page is in the Almanac at Town Hall.";
const char* const kSignMetUnread = "One of your signs. What it was is written in the Almanac.";

std::vector<SignRowVM> buildSignRows(const std::vector<SignInput>& signs) {
  std::vector<SignRowVM> out;
  out.reserve(signs.size());
  for (size_t i = 0; i < signs.size(); ++i) {
    const SignInput& s = signs[i];
    SignRowVM r;
    r.index = int(i);
    r.met = s.met;
    const std::string text = s.read ? safeText(s.almanacText) : std::string();
    if (s.read && !text.empty()) {
      r.read = true;
      r.id = s.id;
      r.kind = s.kind;
      r.text = text;
      r.hint = kAlmanacReadHint;
    } else {
      r.text = kSignsUnread;
      r.hint = kAlmanacHint;
    }
    out.push_back(std::move(r));
  }
  return out;
}

OmenToastVM gateOmenToast(const OmenToastVM& toast, const std::vector<SignInput>& signs) {
  if (toast.news != OmenNews::Dealt && toast.news != OmenNews::CameToPass) return toast;
  for (const SignInput& s : signs) {
    if (s.read && !s.almanacText.empty() && safeText(s.almanacText) == toast.text) return toast;
  }
  OmenToastVM t = toast;
  t.text = toast.news == OmenNews::Dealt ? kSignsUnread : kSignMetUnread;
  t.hint = kAlmanacHint;
  return t;
}

} // namespace ui
} // namespace ih
