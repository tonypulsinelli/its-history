// Achievement catalog. Ids are exactly the strings the sim grants
// (Sim/Private/Fate.cpp, Legacy.cpp, Simulation.cpp and the causal rules).
// Pure data: calls nothing in the sim, so Unreal always compiles this file
// (see Game/Source/ItsHistoryUI/Private/Lib/).
#include "ItsHistoryUI/ViewModels.h"

#include "ItsHistoryUI/UIText.h"

#include <string>
#include <vector>

namespace ih {
namespace ui {

const char* toString(AchievementCategory c) {
  switch (c) {
    case AchievementCategory::Life: return "Life";
    case AchievementCategory::Legacy: return "Legacy";
    case AchievementCategory::Knowledge: return "Knowledge";
    case AchievementCategory::CausalLoop: return "CausalLoop";
    case AchievementCategory::TownFate: return "TownFate";
  }
  return "Life";
}

const std::vector<AchievementDef>& achievementCatalog() {
  using C = AchievementCategory;
  static const std::vector<AchievementDef> kCatalog = {
      // Life
      {"Ordinary Life", "ordinary_life", C::Life, false, true},
      // Legacy
      {"Here Lies Me", "here_lies_me", C::Legacy, false, true},
      {"Wrong About Me", "wrong_about_me", C::Legacy, false, true},
      {"Home Again", "home_again", C::Legacy, false, true},
      {"Unmarked", "unmarked", C::Legacy, false, true},
      // Knowledge
      {"Old Soul", "old_soul", C::Knowledge, false, true},
      // Causal loops (hidden until earned: the game never shows a checklist)
      {"Your Own Father", "your_own_father", C::CausalLoop, true, true},
      {"Your Own Mother", "your_own_mother", C::CausalLoop, true, true},
      {"Your Own Grandchild", "your_own_grandchild", C::CausalLoop, true, true},
      {"Came Up Laughing", "came_up_laughing", C::CausalLoop, true, true},
      {"Your Own Heir", "your_own_heir", C::CausalLoop, true, false},
      {"Dead Letter", "dead_letter", C::CausalLoop, true, true},
      {"Haunting", "haunting", C::CausalLoop, true, false},
      {"The Same Name", "the_same_name", C::CausalLoop, true, true},
      {"Return to Sender", "return_to_sender", C::CausalLoop, true, true},
      {"Family Resemblance", "family_resemblance", C::CausalLoop, true, true},
      // Town fate
      {"Extinction", "extinction", C::TownFate, false, true},
      {"Dynasty", "dynasty", C::TownFate, false, true},
      {"Legend", "legend", C::TownFate, false, true},
      {"Ghost Town", "ghost_town", C::TownFate, false, true},
  };
  return kCatalog;
}

namespace {
std::string achievementRow(const AchievementDef& d, const char* field) {
  const std::string key = std::string("achievements.") + d.textKey + "." + field;
  return uiPattern(key) ? tr(key) : std::string();
}
}  // namespace

std::string achievementName(const AchievementDef& d) {
  const std::string n = achievementRow(d, "name");
  return n.empty() ? std::string(d.id) : n;
}

std::string achievementDescription(const AchievementDef& d) { return achievementRow(d, "description"); }

std::string achievementHiddenDescription(const AchievementDef& d) {
  const std::string teaser = achievementRow(d, "hiddenDescription");
  return teaser.empty() ? tr("ui.achievements.hidden_description") : teaser;
}

std::string achievementHiddenName() { return tr("ui.achievements.hidden_name"); }

const AchievementDef* findAchievement(const std::string& id) {
  for (const AchievementDef& d : achievementCatalog())
    if (id == d.id) return &d;
  return nullptr;
}

} // namespace ui
} // namespace ih
