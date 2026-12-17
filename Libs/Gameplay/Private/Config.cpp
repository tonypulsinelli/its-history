#include "ItsHistoryGameplay/Config.h"

#include "Json.h"

#include <cmath>
#include <cstring>

namespace ihg {

// --- enum names --------------------------------------------------------------

const char* toString(Need n) {
  switch (n) {
    case Need::Hunger: return "hunger";
    case Need::Energy: return "energy";
    case Need::Hygiene: return "hygiene";
    case Need::Social: return "social";
    case Need::Fun: return "fun";
    case Need::Purpose: return "purpose";
  }
  return "?";
}
const char* toString(Stage s) {
  switch (s) {
    case Stage::Infant: return "infant";
    case Stage::Child: return "child";
    case Stage::Adolescent: return "adolescent";
    case Stage::Adult: return "adult";
    case Stage::Elder: return "elder";
  }
  return "?";
}
const char* toString(Speed s) {
  switch (s) {
    case Speed::Paused: return "paused";
    case Speed::Normal: return "normal";
    case Speed::Fast: return "fast";
    case Speed::Ultra: return "ultra";
  }
  return "?";
}
const char* toString(MoodBand b) {
  switch (b) {
    case MoodBand::Miserable: return "miserable";
    case MoodBand::Low: return "low";
    case MoodBand::Okay: return "okay";
    case MoodBand::Good: return "good";
    case MoodBand::Glowing: return "glowing";
  }
  return "?";
}
const char* toString(Stance s) {
  switch (s) {
    case Stance::HeadDown: return "headDown";
    case Stance::Shine: return "shine";
    case Stance::MakeFriends: return "makeFriends";
    case Stance::Coast: return "coast";
    case Stance::Skip: return "skip";
  }
  return "?";
}
const char* toString(DareTier t) {
  switch (t) {
    case DareTier::Thrill: return "thrill";
    case DareTier::Reckless: return "reckless";
    case DareTier::Deadly: return "deadly";
  }
  return "?";
}
bool stanceFromString(const char* s, Stance& out) {
  for (int i = 0; i < kStanceCount; ++i)
    if (std::strcmp(s, toString(Stance(i))) == 0) { out = Stance(i); return true; }
  return false;
}
bool dareTierFromString(const char* s, DareTier& out) {
  for (int i = 0; i < 3; ++i)
    if (std::strcmp(s, toString(DareTier(i))) == 0) { out = DareTier(i); return true; }
  return false;
}
bool stageFromString(const std::string& s, Stage& out) {
  for (int i = 0; i < kStageCount; ++i)
    if (s == toString(Stage(i))) { out = Stage(i); return true; }
  return false;
}

double PerStage::at(Stage s) const {
  switch (s) {
    case Stage::Infant: return infant;
    case Stage::Child: return child;
    case Stage::Adolescent: return adolescent;
    case Stage::Adult: return adult;
    case Stage::Elder: return elder;
  }
  return adult;
}

double ActivityDef::delta(Need n) const {
  switch (n) {
    case Need::Hunger: return hunger;
    case Need::Energy: return energy;
    case Need::Hygiene: return hygiene;
    case Need::Social: return social;
    case Need::Fun: return fun;
    case Need::Purpose: return purpose;
  }
  return 0.0;
}

// --- lookups -------------------------------------------------------------------

const NeedDef* GameplayConfig::need(Need n) const {
  const size_t i = size_t(n);
  return i < needs.size() ? &needs[i] : nullptr;
}
template <class T> static const T* findById(const std::vector<T>& v, const std::string& id) {
  for (const T& x : v)
    if (x.id == id) return &x;
  return nullptr;
}
const MoodletDef* GameplayConfig::moodlet(const std::string& id) const { return findById(moodlets, id); }
const ActivityDef* GameplayConfig::activity(const std::string& id) const { return findById(activities, id); }
const StanceDef* GameplayConfig::stance(Stance s) const { return findById(stances, std::string(toString(s))); }
const DareDef* GameplayConfig::dareDef(const std::string& id) const { return findById(dares, id); }
const HabitDef* GameplayConfig::habit(const std::string& id) const { return findById(habits, id); }
const LadderDef* GameplayConfig::ladder(const std::string& workplace) const {
  for (const LadderDef& l : ladders)
    if (l.workplace == workplace) return &l;
  return nullptr;
}
const ChapterDef* GameplayConfig::chapter(Stage s) const {
  for (const ChapterDef& c : chapters)
    if (c.stage == toString(s)) return &c;
  return nullptr;
}

// --- defaults --------------------------------------------------------------------

static ActivityDef act(const char* id, const char* label, const char* place, const char* minStage, double hours,
                       bool autopilot, double hunger, double energy, double hygiene, double social, double fun,
                       double purpose, const char* moodlet = "", bool sleep = false) {
  ActivityDef a;
  a.id = id;
  a.label = label;
  a.place = place;
  a.minStage = minStage;
  a.hours = hours;
  a.autopilot = autopilot;
  a.sleep = sleep;
  a.hunger = hunger;
  a.energy = energy;
  a.hygiene = hygiene;
  a.social = social;
  a.fun = fun;
  a.purpose = purpose;
  a.moodlet = moodlet;
  return a;
}

static ActivityDef simAct(ActivityDef a) {
  a.simAction = true;
  a.autopilot = false;
  return a;
}

GameplayConfig defaultGameplayConfig() {
  GameplayConfig c;
  //            need       weight  decay per played hour: infant child adol adult elder
  c.needs = {
      {"hunger", 1.0, {0.06, 0.06, 0.06, 0.05, 0.04}},
      {"energy", 1.0, {0.05, 0.045, 0.045, 0.05, 0.055}},
      {"hygiene", 0.6, {0.02, 0.03, 0.04, 0.04, 0.035}},
      {"social", 0.9, {0.02, 0.03, 0.05, 0.035, 0.03}},
      {"fun", 0.9, {0.03, 0.06, 0.05, 0.035, 0.03}},
      {"purpose", 0.8, {0.0, 0.01, 0.02, 0.03, 0.03}},
  };
  c.moodlets = {
      {"proud", "Proud", 0.25, 6},           {"embarrassed", "Embarrassed", -0.2, 4},
      {"thrilled", "Thrilled", 0.3, 4},      {"hurt", "Hurt", -0.2, 8},
      {"grieving", "Grieving", -0.35, 48},   {"uncanny", "A strange calm", 0.1, 3},
      {"well_rested", "Well rested", 0.1, 4}, {"good_meal", "Good meal", 0.08, 3},
      {"studied", "Ready for it", 0.05, 6},  {"remembered", "Remembered", 0.1, 6},
      {"loved", "Loved", 0.25, 8},           {"omen_met", "An omen fulfilled", 0.2, 6},
      {"promoted", "Promoted", 0.3, 24},     {"demoted", "Demoted", -0.25, 24},
      {"let_go", "Let go", -0.35, 36},       {"graduated", "Graduated", 0.3, 24},
      {"truant", "Truant", -0.05, 4},        {"stillness", "Stillness", 0.0, 24},
      {"lonely", "Lonely", -0.1, 24},
  };
  //               id               label                 place       minStage      h    auto  hung  ener  hyg   soc   fun   purp
  c.activities = {
      act("sleep", "Sleep", "home", "infant", 8.0, true, 0, 0.16, 0, 0, 0, 0, "well_rested", true),
      act("nap", "Nap", "home", "infant", 1.0, true, 0, 0.12, 0, 0, 0, 0, "", true),
      act("eat_home", "Eat", "home", "infant", 0.5, true, 1.0, 0, 0, 0.02, 0, 0),
      act("family_dinner", "Family dinner", "home", "child", 1.0, true, 0.7, 0, 0, 0.15, 0.03, 0.02, "good_meal"),
      act("eat_out", "Eat at the diner", "diner", "adolescent", 1.0, true, 0.7, 0, 0, 0.1, 0.1, 0, "good_meal"),
      act("shower", "Shower", "home", "child", 0.5, true, 0, 0, 1.4, 0, 0, 0),
      act("bath", "Bath", "home", "infant", 1.0, true, 0, 0.03, 0.9, 0, 0.1, 0),
      act("chat", "Chat", "anywhere", "child", 1.0, true, 0, 0, 0, 0.25, 0.05, 0),
      act("play", "Play", "anywhere", "infant", 1.0, true, 0, -0.03, -0.02, 0.05, 0.3, 0),
      act("watch_tv", "Watch TV", "home", "child", 1.0, true, 0, 0.02, 0, 0, 0.2, 0),
      act("hobby", "Hobby", "home", "child", 1.5, true, 0, 0, 0, 0, 0.25, 0.05),
      act("night_out", "Night out", "diner", "adult", 2.0, true, 0.1, -0.03, 0, 0.2, 0.2, 0),
      act("study", "Study", "home", "child", 1.0, true, 0, -0.02, 0, 0, -0.05, 0.15, "studied"),
      act("exercise", "Exercise", "park", "child", 1.0, false, 0, -0.06, -0.1, 0, 0.08, 0.05),
      act("tend_child", "Look after the kids", "home", "adult", 1.0, true, 0, -0.04, 0, 0.05, 0.05, 0.25),
      // Sim verbs dressed as activities: never picked by Autopilot.
      simAct(act("write_diary", "Write in your diary", "home", "child", 0.5, false, 0, 0, 0, 0, 0, 0.3)),
      simAct(act("read_record", "Read", "anywhere", "child", 0.5, false, 0, 0, 0, 0, 0.02, 0.2)),
      simAct(act("visit_grave", "Visit a grave", "cemetery", "child", 1.0, false, 0, 0, 0, 0, 0, 0.25, "remembered")),
  };
  //  id             label           perf   var   social energy fun  attendance
  c.stances = {
      {"headDown", "Head down", 0.12, 0.02, -0.01, 1.3, 1.1, 1.0},
      {"shine", "Shine", 0.05, 0.15, 0.02, 1.1, 1.0, 1.0},
      {"makeFriends", "Make friends", -0.02, 0.03, 0.08, 1.0, 0.9, 1.0},
      {"coast", "Coast", -0.05, 0.02, 0.02, 0.8, 0.6, 1.0},
      {"skip", "Skip", -0.2, 0.0, 0.0, 1.0, 1.0, 0.35},
  };
  c.ladders = {
      {"School", {"Pupil", "Pupil", "Pupil", "Pupil", "Pupil"}},
      {"Hollow Creek Farms", {"Farmhand", "Field Lead", "Herd Manager", "Farm Manager", "Partner"}},
      {"Lumber Mill", {"Yard Hand", "Sawyer", "Head Sawyer", "Foreman", "Mill Manager"}},
      {"Corner Store", {"Stock Clerk", "Cashier", "Shift Lead", "Assistant Manager", "Store Manager"}},
      {"Diner", {"Dishwasher", "Server", "Line Cook", "Head Cook", "Manager"}},
      {"Clinic", {"Orderly", "Nurse", "Senior Nurse", "Doctor", "Head of Clinic"}},
      {"Newspaper", {"Paperboy", "Reporter", "Senior Reporter", "Editor", "Editor-in-Chief"}},
      {"Auto Shop", {"Apprentice", "Mechanic", "Senior Mechanic", "Shop Foreman", "Owner's Partner"}},
  };
  c.dares = {
      {"creek_jump", "Jump the creek at its widest", "creek", "thrill", 0.3, 0.02},
      {"church_lane_cart", "Ride a cart down Church Lane", "mill_hill", "thrill", 0.35, 0.02},
      {"water_tower", "Climb the water tower ladder", "water_tower", "thrill", 0.3, 0.03},
      {"quarry_swim", "Swim across the quarry", "quarry", "reckless", 0.45, 0.04, 0.4},
      {"truck_bend", "Race a logging truck to the blind bend", "rail_crossing", "reckless", 0.5, 0.05, 0.45},
      {"mill_roof_storm", "Climb the mill roof in a storm", "mill", "deadly", 0.6, 0.06, 0.6},
      {"bridge_girders", "Walk the Iron Bridge girders at night", "trestle", "deadly", 0.6, 0.06, 0.6},
      {"falls_jump", "Jump from the top of the Falls on a dare", "the_falls", "deadly", 0.65, 0.08, 0.6},
  };
  //  health per played day: one year since GPL-14 (x4 the old per-season values, same rate per year)
  //  id              label             health/season  minAge  performance  scoreFloor  socialDrain  avoidCompany  seasonMoodlet  simLever
  c.habits = {
      {"exercise", "Exercise", 8.0, 8, 0.0, -100.0, 1.0, false, "", ""},
      {"eat_well", "Eat well", 4.0, 13, 0.0, -100.0, 1.0, false, "", ""},
      {"smoking", "Smoke", -4.0, 16, 0.0, -15.0, 1.0, false, "", ""},
      {"heavy_drinking", "Drink heavily", -4.0, 18, -0.03, -15.0, 1.0, false, "", ""},
      {"overwork", "Overwork", -8.0, 16, 0.05, -100.0, 1.0, false, "", ""},
      // Keep to yourself (SIM-22): the town stops seeking you out and forgets you
      // (the Unmarked achievement). Costs Social and a Lonely season; household stays.
      {"keep_to_self", "Keep to yourself", 0.0, 13, 0.0, -100.0, 1.5, true, "lonely", "keepToYourself"},
  };
  c.milestones = {
      // QA-05: steps at 1 and the first word ("no", Narrative's scene) at 2 space
      // infancy's moments (birth, 1, 2, the Child chapter at 4) under 20 real minutes.
      {"first_steps", "First steps", "age", 1.0, "", true},
      {"first_word", "First word", "age", 2.0, "", true},
      {"first_school_day", "First day of school", "age", 5.0, "", true},
      {"coming_of_age", "Coming of age", "age", 18.0, "", true},
      {"retirement", "Retirement", "age", 65.0, "", true},
      {"first_friend", "A first real friend", "event", 0, "Fact.Friendship", true},
      {"first_love", "First love", "event", 0, "Fact.Bond", true},
      {"wedding", "Wedding", "event", 0, "Fact.Wedding", true},
      {"child_born", "A child is born", "event", 0, "Fact.Birth", true},
      {"loss", "A death in the family", "event", 0, "Fact.Death", true},
      {"graduated", "Graduation", "event", 0, "Gameplay.Graduated", true},
      {"first_job", "First job", "event", 0, "Gameplay.Hired", true},
      {"promoted", "Promotion", "event", 0, "Gameplay.Promoted", false},
      {"omen_met", "An omen fulfilled", "event", 0, "Fact.Omen", true},
      {"all_omens_met", "Every sign met", "event", 0, "Fact.Omen.All", true},
      {"deathbed", "The last day", "event", 0, "Phase.Dying", true},
  };
  c.chapters = {
      {"infant", "Chapter 1: First Light", "First Light"},
      {"child", "Chapter 2: Small Hands", "Small Hands"},
      {"adolescent", "Chapter 3: The Restless Years", "The Restless Years"},
      {"adult", "Chapter 4: Making a Life", "Making a Life"},
      {"elder", "Chapter 5: Long Shadows", "Long Shadows"},
  };
  return c;
}

// --- JSON reader -------------------------------------------------------------------

namespace {

using json::Value;

struct Reader {
  const Value* obj;
  std::string* err;
  std::string path;

  bool ok() const { return err->empty(); }
  void bad(const char* key, const char* want) {
    if (err->empty()) *err = path + key + ": expected " + want;
  }
  const Value* field(const char* key) { return obj && ok() ? obj->get(key) : nullptr; }

  void num(const char* key, double& x) {
    if (const Value* v = field(key)) {
      if (v->type == Value::Type::Number) x = v->n;
      else bad(key, "number");
    }
  }
  void integer(const char* key, int& x) {
    if (const Value* v = field(key)) {
      if (v->type == Value::Type::Number && v->n >= -2147483648.0 && v->n <= 2147483647.0 &&
          v->n == double(int(v->n)))
        x = int(v->n);
      else bad(key, "integer");
    }
  }
  void boolean(const char* key, bool& x) {
    if (const Value* v = field(key)) {
      if (v->type == Value::Type::Bool) x = v->b;
      else bad(key, "true or false");
    }
  }
  void str(const char* key, std::string& x) {
    if (const Value* v = field(key)) {
      if (v->type == Value::Type::String) x = v->s;
      else bad(key, "string");
    }
  }
  void strings(const char* key, std::vector<std::string>& x) {
    if (const Value* v = field(key)) {
      if (v->type != Value::Type::Array) { bad(key, "array of strings"); return; }
      std::vector<std::string> out;
      for (const Value& it : v->items) {
        if (it.type != Value::Type::String) { bad(key, "array of strings"); return; }
        out.push_back(it.s);
      }
      x = out;
    }
  }
  template <class T> void object(const char* key, T& x) {
    if (const Value* v = field(key)) {
      if (v->type != Value::Type::Object) { bad(key, "object"); return; }
      Reader r{v, err, path + key + "."};
      x.visit(r);
    }
  }
  template <class T> void array(const char* key, std::vector<T>& x) {
    if (const Value* v = field(key)) {
      if (v->type != Value::Type::Array) { bad(key, "array"); return; }
      std::vector<T> out;
      for (size_t i = 0; i < v->items.size(); ++i) {
        const Value& it = v->items[i];
        if (it.type != Value::Type::Object) { bad(key, "array of objects"); return; }
        T item;
        Reader r{&it, err, path + key + "[" + std::to_string(i) + "]."};
        item.visit(r);
        out.push_back(item);
      }
      x = out;
    }
  }
};

// --- JSON writer -------------------------------------------------------------------
// Top-level sections one per line block; array items and small objects inline,
// so a designer's diff shows one changed line per tweak.

struct Writer {
  std::string out;
  bool first = true;
  bool inlineMode = false;
  int indent = 1;

  void sep() {
    if (!first) out += ",";
    first = false;
    if (inlineMode) out += " ";
    else { out += "\n"; out.append(size_t(indent) * 2, ' '); }
  }
  void key(const char* k) {
    sep();
    out += json::quote(k);
    out += ": ";
  }
  void num(const char* k, double x) { key(k); out += json::formatNumber(x); }
  void integer(const char* k, int x) { key(k); out += std::to_string(x); }
  void boolean(const char* k, bool x) { key(k); out += x ? "true" : "false"; }
  void str(const char* k, const std::string& x) { key(k); out += json::quote(x); }
  void strings(const char* k, const std::vector<std::string>& x) {
    key(k);
    out += "[";
    for (size_t i = 0; i < x.size(); ++i) out += (i ? ", " : "") + json::quote(x[i]);
    out += "]";
  }
  template <class T> void inlineObject(T& x) {
    Writer w;
    w.inlineMode = true;
    w.out = "{";
    x.visit(w);
    out += w.out + " }";
  }
  template <class T> void object(const char* k, T& x) {
    key(k);
    if (inlineMode || indent > 1) { inlineObject(x); return; }
    Writer w;
    w.indent = indent + 1;
    w.out = "{";
    x.visit(w);
    out += w.out + "\n" + std::string(size_t(indent) * 2, ' ') + "}";
  }
  template <class T> void array(const char* k, std::vector<T>& x) {
    key(k);
    out += "[";
    for (size_t i = 0; i < x.size(); ++i) {
      out += i ? ",\n" : "\n";
      out.append(size_t(indent + 1) * 2, ' ');
      inlineObject(x[i]);
    }
    out += x.empty() ? "]" : "\n" + std::string(size_t(indent) * 2, ' ') + "]";
  }
};

} // namespace

bool applyGameplayJson(const std::string& text, GameplayConfig& cfg, std::string& error) {
  error.clear();
  json::Value root;
  if (!json::parse(text, root, error)) return false;
  if (root.type != json::Value::Type::Object) { error = "top level must be an object"; return false; }
  GameplayConfig tmp = cfg;
  Reader r{&root, &error, ""};
  tmp.visit(r);
  if (!error.empty()) return false;
  cfg = tmp;
  return true;
}

std::string gameplayConfigToJson(const GameplayConfig& cfg) {
  GameplayConfig copy = cfg; // visit() takes non-const refs
  Writer w;
  w.out = "{";
  copy.visit(w);
  w.out += "\n}\n";
  return w.out;
}

// Clock-face hours: [0, 24), or [0, 24] for an end hour. NaN and inf fail.
static bool clockHour(double h) { return h >= 0.0 && h < 24.0; }
static bool endHour(double h) { return h >= 0.0 && h <= 24.0; }
static bool finiteAtLeast0(double v) { return std::isfinite(v) && v >= 0.0; }
static std::string perStageHours(const char* what, const PerStage& p) {
  const double v[] = {p.infant, p.child, p.adolescent, p.adult, p.elder};
  for (int i = 0; i < 5; ++i)
    if (!clockHour(v[i])) return std::string(what) + "." + toString(Stage(i)) + " must be a clock hour in [0, 24)";
  return "";
}

std::string validate(const GameplayConfig& c) {
  if (c.credit.find("Apoth/TP") == std::string::npos) return "credit must read Apoth/TP";
  if (c.clock.simDaysPerPlayedDay < 1) return "clock.simDaysPerPlayedDay must be >= 1";
  // Every hour and time field is range-checked (QA-LF-GPL-1): a dawnHour of
  // 1e300 used to pass here and then hang the clock.
  if (!clockHour(c.clock.dawnHour)) return "clock.dawnHour must be a clock hour in [0, 24)";
  {
    std::string e = perStageHours("clock.bedtimeHour", c.clock.bedtimeHour);
    if (e.empty()) e = perStageHours("clock.wakeHour", c.clock.wakeHour);
    if (!e.empty()) return e;
  }
  if (!clockHour(c.career.schoolStartHour) || !endHour(c.career.schoolEndHour))
    return "career: school hours must be clock hours (0..24)";
  if (!clockHour(c.career.workStartHour) || !endHour(c.career.workEndHour))
    return "career: work hours must be clock hours (0..24)";
  for (const MoodletDef& ml : c.moodlets)
    if (!(std::isfinite(ml.hours) && ml.hours > 0.0)) return "moodlet " + ml.id + ": hours must be > 0";
  if (!finiteAtLeast0(c.pacing.calmHoursForSkip)) return "pacing.calmHoursForSkip must be >= 0";
  if (!finiteAtLeast0(c.pacing.dawnCardSeconds) || !finiteAtLeast0(c.pacing.beatSeconds) ||
      !finiteAtLeast0(c.pacing.milestoneSeconds))
    return "pacing: card and moment seconds must be >= 0";
  if (!finiteAtLeast0(c.signs.markDaysBefore)) return "signs.markDaysBefore must be >= 0";
  if (c.needs.size() != size_t(kNeedCount)) return "needs: exactly six, in Need order";
  for (int i = 0; i < kNeedCount; ++i)
    if (c.needs[size_t(i)].need != toString(Need(i)))
      return "needs[" + std::to_string(i) + "] must be " + toString(Need(i));
  for (int i = 0; i < kStanceCount; ++i)
    if (!c.stance(Stance(i))) return std::string("stances: missing ") + toString(Stance(i));
  Stage st;
  for (const ActivityDef& a : c.activities) {
    if (!stageFromString(a.minStage, st)) return "activity " + a.id + ": unknown minStage " + a.minStage;
    if (!(a.hours > 0.0 && a.hours <= 24.0)) return "activity " + a.id + ": hours must be in (0, 24]";
    if (a.simAction && a.autopilot) return "activity " + a.id + ": a sim action can't be on Autopilot";
    if (!a.moodlet.empty() && !c.moodlet(a.moodlet)) return "activity " + a.id + ": unknown moodlet " + a.moodlet;
  }
  for (const HabitDef& h : c.habits) {
    if (!h.seasonMoodlet.empty() && !c.moodlet(h.seasonMoodlet)) return "habit " + h.id + ": unknown moodlet " + h.seasonMoodlet;
    if (!(h.socialDrain >= 0.0)) return "habit " + h.id + ": socialDrain must be >= 0";
  }
  DareTier tier;
  for (const DareDef& d : c.dares)
  {
    if (!dareTierFromString(d.tier.c_str(), tier)) return "dare " + d.id + ": unknown tier " + d.tier;
    if (tier != DareTier::Thrill && !(d.danger > 0.0 && d.danger < 1.0))
      return "dare " + d.id + ": a risky dare needs a danger between 0 and 1";
  }
  for (const LadderDef& l : c.ladders)
    if (int(l.titles.size()) != c.career.levels)
      return "ladder " + l.workplace + ": needs " + std::to_string(c.career.levels) + " titles";
  for (const ChapterDef& ch : c.chapters)
    if (!stageFromString(ch.stage, st)) return "chapter: unknown stage " + ch.stage;
  for (const MilestoneDef& m : c.milestones) {
    if (m.kind != "age" && m.kind != "event") return "milestone " + m.id + ": kind must be age or event";
    if (!finiteAtLeast0(m.age)) return "milestone " + m.id + ": age must be >= 0";
  }
  const MoodConfig& m = c.mood;
  if (!(m.miserableBelow < m.lowBelow && m.lowBelow < m.okayBelow && m.okayBelow < m.goodBelow))
    return "mood: band edges must increase";
  if (!(c.career.poorBelow < c.career.goodAtOrAbove)) return "career: poorBelow must be < goodAtOrAbove";
  if (c.career.levels < 1) return "career.levels must be >= 1";
  {
    const JobHuntConfig& j = c.jobHunt;
    const double chances[] = {j.autopilotChance, j.leanChance, j.diligentChance, j.slackerChance, j.daredevilChance};
    for (double x : chances)
      if (!(x >= 0.0 && x <= 1.0)) return "jobHunt: every chance must be in [0, 1]";
  }
  if (!(c.pacing.fastMultiplier >= 1 && c.pacing.ultraMultiplier >= c.pacing.fastMultiplier &&
        std::isfinite(c.pacing.ultraMultiplier)))
    return "pacing: need 1 <= fast <= ultra";
  if (!(std::isfinite(c.pacing.normalScale) && c.pacing.normalScale > 0)) return "pacing.normalScale must be > 0";
  const NormalDayConfig& nd = c.pacing.normalDay;
  if (!(std::isfinite(nd.minMinutes) && std::isfinite(nd.maxMinutes) && nd.maxMinutes >= nd.minMinutes &&
        std::isfinite(nd.fromHours) && std::isfinite(nd.toHours) && nd.toHours > nd.fromHours))
    return "pacing.normalDay: need finite minutes with max >= min and toHours > fromHours";
  const BriefCardsConfig& b = c.pacing.brief;
  if (b.normalScale <= 0) return "pacing.brief.normalScale must be > 0";
  if (b.cardScale < 0) return "pacing.brief.cardScale must be >= 0";
  if (b.belowHoursPerLife < 0) return "pacing.brief.belowHoursPerLife must be >= 0";
  if (b.referenceLifeYears <= 0) return "pacing.brief.referenceLifeYears must be > 0";
  const QuietConfig& q = c.pacing.quiet;
  if (q.afterPlayedDays < 0) return "pacing.quiet.afterPlayedDays must be >= 0 (0 = off)";
  if (!finiteAtLeast0(q.minAge)) return "pacing.quiet.minAge must be >= 0";
  if (!clockHour(q.atHour)) return "pacing.quiet.atHour must be a clock hour in [0, 24)";
  if (q.oddJobLevel < 1 || q.oddJobLevel > c.career.levels) return "pacing.quiet.oddJobLevel must be a career level";
  for (const std::string& d : q.oddJobDecks)
    if (!c.ladder(d)) return "pacing.quiet.oddJobDecks: " + d + " is not a ladders[].workplace";
  if (!(std::isfinite(q.targetMinutes) && q.targetMinutes > 0)) return "pacing.quiet.targetMinutes must be > 0";
  if (!(c.signs.signsFrom > 0 && c.signs.signsFrom <= 1)) return "signs.signsFrom must be in (0, 1]";
  if (!(c.signs.strongFrom > 0 && c.signs.strongFrom < 1)) return "signs.strongFrom must be in (0, 1)";
  if (!(c.signs.hintsFromAge >= 0)) return "signs.hintsFromAge must be 0 or more";
  return "";
}

} // namespace ihg
