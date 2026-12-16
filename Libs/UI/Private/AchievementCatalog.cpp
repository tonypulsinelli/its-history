// Achievement catalog. Ids are exactly the strings the sim grants
// (Sim/Private/Fate.cpp, Legacy.cpp, Simulation.cpp and the causal rules).
// Pure data: calls nothing in the sim, so Unreal always compiles this file
// (see Game/Source/ItsHistoryUI/Private/Lib/).
#include "ItsHistoryUI/ViewModels.h"

#include <string>
#include <vector>

namespace ih {
namespace ui {

const char* toString(AchievementCategory c) {
  switch (c) {
    case AchievementCategory::Life: return "Life";
    case AchievementCategory::Legacy: return "Legacy";
    case AchievementCategory::Knowledge: return "Knowledge";
    case AchievementCategory::CausalLoop: return "Causal loop";
    case AchievementCategory::TownFate: return "Town fate";
  }
  return "Life";
}

const std::vector<AchievementDef>& achievementCatalog() {
  using C = AchievementCategory;
  static const std::vector<AchievementDef> kCatalog = {
      // Life
      {"Ordinary Life", "Ordinary Life", "Live to 75 with no enemies and no scandals. Somebody has to.", C::Life, false, true},
      // Legacy
      {"Here Lies Me", "Here Lies Me", "Stand at your own headstone. Bring flowers if you like.", C::Legacy, false, true},
      {"Wrong About Me", "Wrong About Me", "Hear a story about your past life that gets it wrong. You can't correct them.", C::Legacy, false, true},
      {"Home Again", "Home Again", "Live in a house you owned in a past life. The stairs still creak.", C::Legacy, false, true},
      {"Unmarked", "Unmarked", "Die with no headstone and nobody who remembers you.", C::Legacy, false, true},
      // Knowledge
      {"Old Soul", "Old Soul", "Know too much, too often. The town has noticed.", C::Knowledge, false, true},
      // Causal loops (hidden until earned: the game never shows a checklist)
      {"Your Own Father", "Your Own Father", "Be reborn as your own child. Your widow is your mother now.", C::CausalLoop, true, true},
      {"Your Own Mother", "Your Own Mother", "Die on the day your child is born, and be that child.", C::CausalLoop, true, true},
      {"Your Own Grandchild", "Your Own Grandchild", "Be reborn as your own grandchild. Family dinners get complicated.", C::CausalLoop, true, true},
      {"Came Up Laughing", "Came Up Laughing", "Go over the Falls on a dare and come back, twenty-six years later, to collect.", C::CausalLoop, true, true},
      {"Your Own Heir", "Your Own Heir", "Inherit your own estate.", C::CausalLoop, true, false},
      {"Dead Letter", "Dead Letter", "Receive a letter from your past self. Your handwriting was worse.", C::CausalLoop, true, true},
      {"Haunting", "Haunting", "Be born into your old enemy's house.", C::CausalLoop, true, false},
      {"The Same Name", "The Same Name", "Be named after one of your past lives by people who loved them.", C::CausalLoop, true, true},
      {"Return to Sender", "Return to Sender", "Mail a letter to the future, then show up on the day it's due.", C::CausalLoop, true, true},
      {"Family Resemblance", "Family Resemblance", "Be born into the family of the person who ended your last life.", C::CausalLoop, true, true},
      // Town fate
      {"Extinction", "Extinction", "Be the main cause of the town dying out, and never have children yourself.", C::TownFate, false, true},
      {"Dynasty", "Dynasty", "Your descendants are half the town.", C::TownFate, false, true},
      {"Legend", "Legend", "A story about you survives four generations of retelling.", C::TownFate, false, true},
      {"Ghost Town", "Ghost Town", "The town falls below 20 people because they left, not because they died.", C::TownFate, false, true},
  };
  return kCatalog;
}

const AchievementDef* findAchievement(const std::string& id) {
  for (const AchievementDef& d : achievementCatalog())
    if (id == d.id) return &d;
  return nullptr;
}

} // namespace ui
} // namespace ih
