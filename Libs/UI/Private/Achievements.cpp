// buildAchievements: the catalog merged with what a soul has earned.
#include "UICommon.h"

namespace ih {
namespace ui {

AchievementsVM buildAchievements(const World& w, SoulId soul) {
  AchievementsVM vm;
  const Soul* s = detail::validSoulId(w, soul) ? &w.soul(soul) : nullptr;
  auto earned = [&](const std::string& id) { return s && detail::soulHasAchievement(*s, id); };
  std::vector<std::string> listed;
  auto add = [&](const std::string& id, const std::string& name, const std::string& desc, AchievementCategory cat,
                 bool hiddenUntilEarned) {
    AchievementVM a;
    a.id = id;
    a.earned = earned(id);
    a.hidden = hiddenUntilEarned && !a.earned;
    a.name = a.hidden ? "???" : safeText(name);
    a.description = a.hidden ? "A loop you haven't closed yet." : safeText(desc);
    a.category = cat;
    vm.items.push_back(a);
    listed.push_back(id);
    vm.earned += a.earned ? 1 : 0;
  };
  for (const AchievementDef& d : achievementCatalog())
    add(d.id, d.displayName, d.description, d.category, d.bHiddenUntilEarned);
  // Causal rules designers added in data.
  for (const CausalRuleDef& r : w.cfg.reincarnation.causalRules)
    if (!r.achievement.empty() && std::find(listed.begin(), listed.end(), r.achievement) == listed.end())
      add(r.achievement, r.achievement, "A loop the town will keep, if you can close it.", AchievementCategory::CausalLoop, true);
  // Anything else the soul earned.
  if (s)
    for (const std::string& id : s->achievements)
      if (std::find(listed.begin(), listed.end(), id) == listed.end())
        add(id, id, "", AchievementCategory::Life, false);
  vm.total = int(vm.items.size());
  return vm;
}

} // namespace ui
} // namespace ih
