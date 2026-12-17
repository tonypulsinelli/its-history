// Which recipe dresses which sim building (a game by Apoth/TP). Owner: Interiors (INT), INT-06.
#include "ItsHistoryInteriors/Workplaces.h"

#include "ItsHistoryInteriors/Runtime.h"

namespace ihi {

bool isWorkplaceKind(const std::string& kind) { return !kind.empty() && kind != "House"; }

const RecipeRow* recipeRow(const Data& data, const std::string& kind, const std::string& name) {
  const RecipeRow* any = nullptr;
  for (const RecipeRow& r : data.recipes) {
    if (r.kind != kind) continue;
    if (r.workplace == name) return &r;
    if (r.workplace == "*" && any == nullptr) any = &r;
  }
  return any;
}

std::string recipeFor(const Data& data, const std::string& kind, const std::string& name) {
  const RecipeRow* r = recipeRow(data, kind, name);
  if (r == nullptr || r->recipe == "-" || !hasRecipe(data, r->recipe)) return std::string();
  return r->recipe;
}

std::vector<std::string> workplaceTags(const RecipeRow* row, const std::string& kind, const std::string& name,
                                       const std::vector<Occupant>& staff) {
  std::vector<std::string> tags;
  if (!isWorkplaceKind(kind)) return tags;
  tags.push_back("workplace");
  if (kind != "Workplace") return tags; // pupils' jobs say nothing about the school
  std::string job;
  for (const Occupant& o : staff) {
    job = jobTag(o.job);
    if (!job.empty()) break;
  }
  if (job.empty() && row != nullptr && row->jobTag != "-") job = row->jobTag;
  if (job.empty()) job = jobTag(name);
  if (!job.empty()) tags.push_back(job);
  return tags;
}

bool openAt(const RecipeRow& row, double hour) {
  if (!row.hasHours || row.opens == row.closes) return true;
  if (!(hour >= 0 && hour < 24)) hour = 0; // NaN or out of range: midnight
  if (row.opens < row.closes) return hour >= row.opens && hour < row.closes;
  return hour >= row.opens || hour < row.closes;
}

bool workFloor(const RecipeRow& row, int floor) {
  const std::string& f = row.workFloors;
  if (f == "*") return true;
  if (f == "-" || floor < 0 || floor > 9) return false;
  const char want = char('0' + floor);
  for (size_t i = 0; i < f.size(); ++i) {
    if (f[i] == want && (i == 0 || f[i - 1] == '|') && (i + 1 == f.size() || f[i + 1] == '|')) return true;
  }
  return false;
}

} // namespace ihi
