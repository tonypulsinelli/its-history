// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
#include "ItsHistoryNPC/Tuning.h"

#include "ItsHistoryNPC/Json.h"

namespace ihnpc {

// --- names ------------------------------------------------------------------

namespace {
const char* kRoleNames[] = {"Home", "School", "Work", "Diner", "Store", "Church", "Cemetery",
                            "TownHall", "Clinic", "Park", "Bar", "Street", "any"};
const char* kStageNames[] = {"infant", "child", "teen", "adult", "elder"};
const char* kSeasonNames[] = {"spring", "summer", "autumn", "winter"};
const char* kActivityNames[] = {"Sleep", "AtHome", "Travel", "Work", "School", "Meal", "Errand",
                                "Socialise", "Visit", "Stroll", "Play", "Porch", "Yard", "Worship",
                                "Funeral", "Mourn", "Wedding", "Clinic", "Carried"};
const char* kMoodNames[] = {"Neutral", "Happy", "Sad", "Angry", "Tired", "Grieving", "Elated", "any"};
const char* kEventNames[] = {"Funeral", "Wedding", "Birth", "Festival"};
const char* kTalkNames[] = {"None", "SmallTalk", "Gossip", "Remember", "Greet", "Condole", "Congratulate", "Farewell"};
const char* kBandNames[] = {"partner", "family", "enemy", "close", "friend", "acquaintance", "stranger"};
static_assert(sizeof(kTalkNames) / sizeof(*kTalkNames) == size_t(Talk::Count), "talk names");
static_assert(sizeof(kBandNames) / sizeof(*kBandNames) == size_t(Band::Count), "band names");

static_assert(sizeof(kRoleNames) / sizeof(*kRoleNames) == size_t(Role::Count) + 1, "role names");
static_assert(sizeof(kActivityNames) / sizeof(*kActivityNames) == size_t(Activity::Count), "activity names");
static_assert(sizeof(kMoodNames) / sizeof(*kMoodNames) == size_t(Mood::Count) + 1, "mood names");

template <class E, size_t N>
bool parseName(const char* (&names)[N], size_t count, const std::string& s, E& out) {
  for (size_t k = 0; k < count && k < N; ++k) {
    if (s == names[k]) { out = E(k); return true; }
  }
  return false;
}
} // namespace

const char* toString(Role r) { return kRoleNames[size_t(r) <= size_t(Role::Count) ? size_t(r) : size_t(Role::Count)]; }
const char* toString(Stage s) { return size_t(s) < 5 ? kStageNames[size_t(s)] : "?"; }
const char* toString(Season s) { return size_t(s) < 4 ? kSeasonNames[size_t(s)] : "?"; }

Season seasonAt(const Calendar& cal, int minute) {
  if (cal.simDaysPerDay <= 0) return cal.season;
  const int64_t kYear = 364, kQuarter = 91; // ih::kDaysPerYear, one season
  if (minute < 0) minute = 0;
  if (minute >= kMinutesPerDay) minute = kMinutesPerDay - 1;
  int64_t day = int64_t(cal.firstYearDay) + int64_t(minute) * int64_t(cal.simDaysPerDay) / int64_t(kMinutesPerDay);
  day %= kYear;
  if (day < 0) day += kYear;
  return Season((day / kQuarter) & 3);
}
const char* toString(Activity a) { return size_t(a) < size_t(Activity::Count) ? kActivityNames[size_t(a)] : "?"; }
const char* toString(Mood m) { return kMoodNames[size_t(m) <= size_t(Mood::Count) ? size_t(m) : size_t(Mood::Count)]; }
const char* toString(EventKind k) { return size_t(k) < 4 ? kEventNames[size_t(k)] : "?"; }

const char* toString(Talk t) { return size_t(t) < size_t(Talk::Count) ? kTalkNames[size_t(t)] : "?"; }
const char* toString(Band b) { return size_t(b) < size_t(Band::Count) ? kBandNames[size_t(b)] : "?"; }
bool parseTalk(const std::string& s, Talk& out) { return parseName(kTalkNames, size_t(Talk::Count), s, out); }
bool parseRole(const std::string& s, Role& out) { return parseName(kRoleNames, size_t(Role::Count) + 1, s, out); }
bool parseStage(const std::string& s, Stage& out) { return parseName(kStageNames, 5, s, out); }
bool parseActivity(const std::string& s, Activity& out) { return parseName(kActivityNames, size_t(Activity::Count), s, out); }
bool parseMood(const std::string& s, Mood& out) { return parseName(kMoodNames, size_t(Mood::Count) + 1, s, out); }
static bool parseEvent(const std::string& s, EventKind& out) { return parseName(kEventNames, 4, s, out); }

std::string stageMaskToString(StageMask m) {
  if ((m & kAllStages) == kAllStages) return "all";
  std::string o;
  for (int k = 0; k < 5; ++k) {
    if (m & (1u << k)) { if (!o.empty()) o += '|'; o += kStageNames[k]; }
  }
  return o;
}

bool parseStageMask(const std::string& s, StageMask& out) {
  if (s == "all") { out = kAllStages; return true; }
  out = 0;
  size_t b = 0;
  while (b <= s.size()) {
    size_t e = s.find('|', b);
    if (e == std::string::npos) e = s.size();
    Stage st;
    if (!parseStage(s.substr(b, e - b), st)) return false;
    out = StageMask(out | stageBit(st));
    b = e + 1;
  }
  return out != 0;
}

// --- lookups ------------------------------------------------------------------

const RoleHours* Tuning::hoursFor(Role r) const {
  for (const RoleHours& h : roles) if (h.role == r) return &h;
  return nullptr;
}

const StageRhythm& Tuning::rhythmFor(Stage s) const {
  for (const StageRhythm& r : rhythms) if (r.stage == s) return r;
  static const StageRhythm fallback;
  return fallback;
}

const EventTuning* Tuning::eventFor(EventKind k) const {
  for (const EventTuning& e : events) if (e.kind == k) return &e;
  return nullptr;
}

const char* Tuning::faceFor(Mood m) const {
  for (const MoodFace& f : faces) if (f.mood == m) return f.anim.c_str();
  return "";
}

const ChatTuning* Tuning::chatFor(Activity a) const {
  for (const ChatTuning& c : chats) if (c.act == a) return &c;
  return nullptr;
}

Role Tuning::roleForName(const std::string& simName, Role fallback) const {
  for (const PlaceName& p : placeNames) if (p.name == simName) return p.role;
  return fallback;
}

int Tuning::planMinute(double clockHour) const {
  // Hours far outside a day (bad data) would overflow the int casts: treat as the day's start.
  const double kFar = 1.0e6;
  if (!(clockHour > -kFar && clockHour < kFar) || !(dayStartHour > -kFar && dayStartHour < kFar)) return 0;
  int m = (int(clockHour * 60.0 + 0.5) - int(dayStartHour * 60.0 + 0.5)) % kMinutesPerDay;
  if (m < 0) m += kMinutesPerDay;
  return m;
}

// --- defaults -------------------------------------------------------------------

namespace {
StageMask mask(std::initializer_list<Stage> s) {
  StageMask m = 0;
  for (Stage x : s) m = StageMask(m | stageBit(x));
  return m;
}
SeasonMul sm(double sp, double su, double au, double wi) {
  SeasonMul s;
  s.v[0] = sp; s.v[1] = su; s.v[2] = au; s.v[3] = wi;
  return s;
}
FreeActivity fa(Activity a, Role r, StageMask st, double w, double mn, double mx, double from, double to,
                SeasonMul s, double rain, double snow, double soc, double grief, double rest, bool comp, int maxDay) {
  FreeActivity f;
  f.act = a; f.role = r; f.stages = st; f.weight = w; f.minHours = mn; f.maxHours = mx;
  f.fromHour = from; f.toHour = to; f.season = s; f.rainMul = rain; f.snowMul = snow;
  f.sociability = soc; f.grief = grief; f.restDayMul = rest; f.companion = comp; f.maxPerDay = maxDay;
  return f;
}
IdleAnim ia(Activity a, Role r, StageMask st, Mood m, const char* anim, double w) {
  IdleAnim i; i.act = a; i.role = r; i.stages = st; i.mood = m; i.anim = anim; i.weight = w;
  return i;
}
WalkStyle ws(StageMask st, Mood m, double minAge, double minFrail, const char* anim, double speed) {
  WalkStyle w; w.stages = st; w.mood = m; w.minAge = minAge; w.minFrailty = minFrail; w.anim = anim; w.speedMul = speed;
  return w;
}
} // namespace

Tuning Tuning::defaults() {
  Tuning t;
  const Stage I = Stage::Infant, C = Stage::Child, T = Stage::Teen, A = Stage::Adult, E = Stage::Elder;
  (void)I;

  // Weekday 6 is the rest day. The diner, clinic and farm keep going.
  auto rh = [](Role r, double o, double c, const char* d, double shift, double jit, bool out) {
    RoleHours h; h.role = r; h.open = o; h.close = c; h.days = d; h.shiftHours = shift; h.shiftJitter = jit; h.outdoor = out;
    return h;
  };
  t.roles = {
      rh(Role::School, 8.0, 15.0, "1111100", 7.0, 0.1, false),
      rh(Role::Work, 9.0, 17.0, "1111110", 8.0, 0.25, false), // Data/Gameplay career hours
      rh(Role::Diner, 6.0, 21.0, "1111111", 7.5, 1.5, false),
      rh(Role::Store, 8.0, 19.0, "1111110", 7.5, 1.0, false),
      rh(Role::Church, 7.0, 19.0, "1111111", 6.0, 0.5, false),
      rh(Role::Cemetery, 7.0, 19.5, "1111111", 6.0, 0.5, true),
      rh(Role::TownHall, 8.5, 16.5, "1111100", 7.5, 0.25, false),
      rh(Role::Clinic, 7.0, 19.0, "1111111", 8.0, 1.0, false),
      rh(Role::Park, 6.0, 22.0, "1111111", 6.0, 0.5, true),
      rh(Role::Bar, 16.0, 25.5, "1111111", 7.0, 0.5, false),
  };

  // Sim workplace names (Sim/Public/ItsHistory/Config.h) and landmarks from Data/Narrative/town.json.
  auto pn = [](const char* n, Role r) { PlaceName p; p.name = n; p.role = r; return p; };
  t.placeNames = {
      pn("Hollow Creek Farms", Role::Work), pn("Lumber Mill", Role::Work), pn("Corner Store", Role::Store),
      pn("Diner", Role::Diner),             pn("Clinic", Role::Clinic),    pn("Newspaper", Role::Work),
      pn("Auto Shop", Role::Work),
      // Landmarks by Data/Town/town_plan.json id.
      pn("tavern", Role::Bar),               pn("st_agnes", Role::Church),  pn("the_falls", Role::Park),
  };

  auto sr = [](Stage s, double w, double wj, double b, double bj, double lie, double speed) {
    StageRhythm r; r.stage = s; r.wake = w; r.wakeJitter = wj; r.bed = b; r.bedJitter = bj; r.restDayLie = lie; r.walkSpeed = speed;
    return r;
  };
  t.rhythms = {
      sr(Stage::Infant, 6.5, 0.5, 19.0, 0.5, 0.0, 1.0),
      sr(Stage::Child, 6.9, 0.3, 20.25, 0.5, 0.75, 1.25),
      sr(Stage::Teen, 7.0, 0.3, 22.75, 0.75, 2.5, 1.35),
      sr(Stage::Adult, 6.5, 0.5, 22.75, 0.75, 1.0, 1.35),
      sr(Stage::Elder, 6.0, 0.6, 21.5, 0.6, 0.5, 1.0),
  };

  const SeasonMul flat = sm(1, 1, 1, 1);
  const SeasonMul outdoors = sm(1.1, 1.5, 0.9, 0.35);
  const StageMask kids = mask({C, T}), grown = mask({T, A, E}), adults = mask({A, E});
  t.free = {
      //   act                  where          who      weight min  max  from  to   season    rain snow soc  grief rest companion perDay
      fa(Activity::AtHome,    Role::Home,     kAllStages, 3.0, 0.5, 2.0, 5.0, 24.0, flat,    1.4, 1.3, -0.5, 0.6, 1.0, false, 99),
      fa(Activity::Meal,      Role::Diner,    grown,      0.45, 0.75, 1.25, 7.0, 20.0, flat,  1.1, 1.0, 0.6, -0.5, 1.6, true, 1),
      fa(Activity::Errand,    Role::Store,    grown,      0.7, 0.33, 0.75, 8.5, 18.5, flat,  0.8, 0.7, 0.0, 0.0, 1.0, false, 1),
      fa(Activity::Socialise, Role::Park,     grown,      0.4, 0.75, 1.75, 9.0, 20.0, outdoors, 0.15, 0.2, 1.0, -0.6, 1.8, true, 1),
      fa(Activity::Socialise, Role::Bar,      adults,     0.5, 1.0, 2.5, 17.0, 23.0, sm(1, 1, 1, 1.2), 1.2, 1.2, 1.0, 0.3, 1.3, true, 1),
      fa(Activity::Visit,     Role::Home,     grown,      0.6, 1.0, 2.0, 10.0, 20.5, sm(1, 1, 1, 1.15), 1.1, 1.0, 0.8, -0.3, 1.8, true, 1),
      fa(Activity::Stroll,    Role::Street,   grown,      0.6, 0.33, 1.0, 7.0, 21.0, outdoors, 0.1, 0.25, 0.2, 0.3, 1.6, false, 2),
      fa(Activity::Stroll,    Role::Park,     kAllStages, 0.35, 0.5, 1.25, 8.0, 20.0, outdoors, 0.1, 0.2, 0.2, 0.4, 1.8, true, 1),
      fa(Activity::Play,      Role::Street,   mask({C}),  1.6, 0.75, 2.0, 8.0, 19.5, outdoors, 0.15, 1.3, 0.5, -0.6, 1.4, true, 3),
      fa(Activity::Play,      Role::Park,     mask({C}),  1.0, 0.75, 2.0, 9.0, 19.0, outdoors, 0.1, 0.9, 0.5, -0.6, 1.6, true, 2),
      fa(Activity::Porch,     Role::Home,     adults,     0.5, 0.5, 1.5, 16.0, 21.0, sm(1, 1.8, 1, 0.1), 0.3, 0.05, 0.4, 0.2, 1.4, false, 1),
      fa(Activity::Yard,      Role::Home,     adults,     0.45, 0.5, 1.5, 8.0, 18.0, sm(1.6, 1.3, 1.2, 0.4), 0.05, 2.0, 0.0, 0.0, 2.2, false, 1),
      fa(Activity::Mourn,     Role::Cemetery, grown,      0.03, 0.33, 0.75, 8.0, 18.0, sm(1, 1, 1, 0.6), 0.5, 0.4, 0.0, 60.0, 1.8, false, 1),
  };
  // After dark, outdoor free time thins out; the bar and home don't mind.
  for (FreeActivity& f : t.free) {
    if (f.act == Activity::Stroll || f.act == Activity::Play || f.act == Activity::Mourn) f.darkMul = 0.2;
    else if (f.act == Activity::Yard) f.darkMul = 0.1;
    else if (f.act == Activity::Porch) f.darkMul = 0.6;
    else if (f.act == Activity::Socialise && f.role == Role::Park) f.darkMul = 0.25;
  }
  t.darkHour = sm(19.5, 20.5, 18.0, 16.75);

  t.events = [] {
    EventTuning f; f.kind = EventKind::Funeral; f.startHour = 10.0; f.hours = 1.25; f.minAffinity = 0.3; f.acquaintance = 0.3; f.minFamiliarity = 0.3;
    EventTuning w; w.kind = EventKind::Wedding; w.startHour = 14.0; w.hours = 2.5; w.minAffinity = 0.25; w.acquaintance = 0.3; w.minFamiliarity = 0.25;
    EventTuning b; b.kind = EventKind::Birth; b.startHour = 15.0; b.hours = 1.0; b.minAffinity = 0.5; b.acquaintance = 0.05; b.minFamiliarity = 0.4;
    EventTuning v; v.kind = EventKind::Festival; v.startHour = 17.0; v.hours = 3.0; v.minAffinity = 0.0; v.acquaintance = 0.0; v.minFamiliarity = 0.0; v.everyone = true; v.everyoneChance = 0.55;
    return std::vector<EventTuning>{f, w, b, v};
  }();

  const Role any = Role::Count;
  const Mood anyMood = Mood::Count;
  t.idles = {
      ia(Activity::Work, Role::Work, adults, anyMood, "work_desk_generic", 1),
      ia(Activity::Work, Role::Diner, grown, anyMood, "work_tavern_serve_tray", 2),
      ia(Activity::Work, Role::Diner, grown, anyMood, "work_tavern_wipe_bar", 1),
      ia(Activity::Work, Role::Bar, grown, anyMood, "work_tavern_pour", 2),
      ia(Activity::Work, Role::Bar, grown, anyMood, "work_tavern_wipe_bar", 1),
      ia(Activity::Work, Role::Store, grown, anyMood, "work_store_register", 2),
      ia(Activity::Work, Role::Store, grown, anyMood, "work_store_stock_shelves", 1),
      ia(Activity::Work, Role::Store, grown, anyMood, "work_store_sweep", 0.5),
      ia(Activity::Work, Role::Clinic, adults, anyMood, "work_clinic_checkup", 1),
      ia(Activity::Work, Role::Clinic, adults, anyMood, "work_clinic_write_chart", 1),
      ia(Activity::Work, Role::TownHall, adults, anyMood, "work_townhall_desk_stamp", 1),
      ia(Activity::Work, Role::Cemetery, adults, anyMood, "work_cemetery_tend_grounds", 1),
      ia(Activity::Work, Role::School, adults, anyMood, "work_teacher_chalkboard", 1),
      ia(Activity::School, Role::School, kids, anyMood, "school_desk_sit_listen", 3),
      ia(Activity::School, Role::School, kids, anyMood, "school_desk_write", 2),
      ia(Activity::School, Role::School, kids, anyMood, "school_raise_hand", 0.5),
      ia(Activity::School, Role::School, kids, Mood::Tired, "school_doze_off", 2),
      ia(Activity::School, Role::School, mask({T}), anyMood, "school_pass_note", 0.4),
      ia(Activity::AtHome, any, adults, anyMood, "needs_read_newspaper", 1),
      ia(Activity::AtHome, any, kAllStages, anyMood, "needs_watch_tv", 1.5),
      ia(Activity::AtHome, any, grown, anyMood, "needs_cook_stove", 0.6),
      ia(Activity::AtHome, any, mask({C}), anyMood, "needs_play_blocks", 1),
      ia(Activity::AtHome, any, mask({C, T}), anyMood, "needs_play_videogame", 1),
      ia(Activity::AtHome, any, mask({T}), anyMood, "needs_listen_music", 1),
      ia(Activity::AtHome, any, mask({C, T}), anyMood, "school_homework_table", 0.8),
      ia(Activity::AtHome, any, grown, Mood::Grieving, "object_photo_album_browse", 3),
      ia(Activity::AtHome, any, grown, Mood::Sad, "needs_write_diary", 1.5),
      ia(Activity::AtHome, any, mask({I}), anyMood, "idle_baby_sit", 1),
      ia(Activity::Meal, any, kAllStages, anyMood, "needs_eat_table", 3),
      ia(Activity::Meal, any, grown, anyMood, "needs_drink_cup", 1),
      ia(Activity::Meal, any, grown, anyMood, "social_chat_talk_loop", 1),
      ia(Activity::Errand, any, grown, anyMood, "idle_wait_queue", 1),
      ia(Activity::Errand, any, grown, anyMood, "object_pickup_counter", 1),
      ia(Activity::Socialise, any, kAllStages, anyMood, "social_chat_talk_loop", 2),
      ia(Activity::Socialise, any, kAllStages, anyMood, "social_chat_listen_loop", 2),
      ia(Activity::Socialise, any, kAllStages, anyMood, "social_chat_group_loop", 1),
      ia(Activity::Socialise, any, kAllStages, Mood::Happy, "social_laugh", 1.5),
      ia(Activity::Socialise, any, kAllStages, anyMood, "social_gossip_whisper", 0.4),
      ia(Activity::Socialise, any, kAllStages, Mood::Angry, "social_argue_loop", 2),
      ia(Activity::Socialise, any, grown, Mood::Grieving, "social_comfort", 2),
      ia(Activity::Socialise, Role::Bar, adults, anyMood, "needs_drink_cup", 1.5),
      ia(Activity::Visit, any, kAllStages, anyMood, "social_chat_talk_loop", 2),
      ia(Activity::Visit, any, grown, anyMood, "needs_drink_cup", 1),
      ia(Activity::Visit, any, adults, anyMood, "needs_play_cards", 0.6),
      ia(Activity::Stroll, any, kAllStages, anyMood, "idle_fidget_look_around", 1),
      ia(Activity::Stroll, any, grown, anyMood, "idle_lean_wall", 0.4),
      ia(Activity::Stroll, any, grown, anyMood, "object_mailbox_check", 0.2),
      ia(Activity::Play, any, mask({C}), anyMood, "school_recess_tag", 2),
      ia(Activity::Play, Role::Park, mask({C}), anyMood, "school_swing", 1.5),
      ia(Activity::Play, any, mask({C}), anyMood, "social_high_five", 0.3),
      ia(Activity::Porch, any, adults, anyMood, "idle_sit_chair", 3),
      ia(Activity::Porch, any, adults, anyMood, "needs_read_newspaper", 1),
      ia(Activity::Porch, any, adults, anyMood, "needs_drink_cup", 1),
      ia(Activity::Yard, any, adults, anyMood, "needs_garden_water", 2),
      ia(Activity::Yard, any, adults, anyMood, "object_repair_generic", 1),
      ia(Activity::Worship, any, kAllStages, anyMood, "idle_sit_chair", 3),
      ia(Activity::Worship, any, grown, Mood::Grieving, "emote_face_grief", 1),
      ia(Activity::Funeral, any, kAllStages, anyMood, "life_funeral_mourn_stand", 3),
      ia(Activity::Funeral, any, kAllStages, anyMood, "life_funeral_console_group", 1.5),
      ia(Activity::Funeral, any, kAllStages, Mood::Grieving, "emote_body_sob", 1.5),
      ia(Activity::Funeral, any, kAllStages, anyMood, "life_funeral_lay_flowers", 0.6),
      ia(Activity::Mourn, any, kAllStages, anyMood, "life_grave_visit_kneel", 2),
      ia(Activity::Mourn, any, kAllStages, anyMood, "life_read_headstone", 1),
      ia(Activity::Mourn, any, kAllStages, anyMood, "life_funeral_lay_flowers", 1),
      ia(Activity::Wedding, any, kAllStages, anyMood, "life_birthday_crowd_cheer", 1),
      ia(Activity::Wedding, any, grown, anyMood, "social_slow_dance", 1),
      ia(Activity::Wedding, any, kAllStages, anyMood, "social_chat_group_loop", 2),
      ia(Activity::Clinic, any, kAllStages, anyMood, "idle_sit_chair", 2),
      ia(Activity::Clinic, any, kAllStages, Mood::Tired, "emote_face_tired", 1),
      ia(Activity::Sleep, any, mask({I}), anyMood, "needs_sleep_crib", 1),
      ia(Activity::Sleep, any, mask({C, T, A, E}), anyMood, "needs_sleep_bed_loop", 1),
      ia(Activity::Carried, any, mask({I}), anyMood, "idle_baby_sit", 1),
  };

  t.walks = {
      ws(mask({I}), anyMood, 0.0, 0.0, "loco_crawl", 0.3),
      ws(kAllStages, Mood::Grieving, 0.0, 0.0, "loco_walk_sad", 0.8),
      ws(mask({E}), anyMood, 75.0, 0.6, "loco_elder_shuffle_cane", 0.6),
      ws(mask({E}), anyMood, 0.0, 0.0, "loco_elder_walk", 0.8),
      ws(kAllStages, Mood::Sad, 0.0, 0.0, "loco_walk_sad", 0.85),
      ws(kAllStages, Mood::Angry, 0.0, 0.0, "loco_walk_angry", 1.1),
      ws(kAllStages, Mood::Tired, 0.0, 0.0, "loco_walk_tired", 0.8),
      ws(kAllStages, Mood::Elated, 0.0, 0.0, "loco_walk_happy", 1.1),
      ws(kAllStages, Mood::Happy, 0.0, 0.0, "loco_walk_happy", 1.05),
      ws(mask({C}), anyMood, 0.0, 0.0, "loco_walk", 1.0),
      ws(kAllStages, anyMood, 0.0, 0.0, "loco_walk", 1.0),
  };

  auto rr = [](const char* kind, const char* anim, const char* face, double look) {
    ReactionRule r; r.kind = kind; r.anim = anim; r.face = face; r.lookSeconds = look; return r;
  };
  {
    std::vector<ReactionRule> R;
    ReactionRule r;
    // Infants only look.
    r = rr("Glance", "", "emote_face_surprised", 2.0); r.stages = mask({I}); R.push_back(r);
    // Someone who remembers a past self of the player: the uncanny double take.
    r = rr("Stare", "life_uncanny_recognition", "emote_face_uncanny", 3.5); r.stages = mask({T, A, E}); r.needRemembers = true; R.push_back(r);
    r = rr("Stare", "life_uncanny_recognition_child", "emote_face_uncanny", 3.0); r.stages = mask({C}); r.needRemembers = true; R.push_back(r);
    r = rr("Stare", "", "emote_face_uncanny", 2.5); r.minUncanny = 0.5; r.chance = 0.5; R.push_back(r);
    // Enemies.
    r = rr("Avoid", "social_feud_glare", "emote_face_angry", 2.0); r.needFeud = true; r.keepAway = 6.0; R.push_back(r);
    r = rr("Glare", "social_feud_glare", "emote_face_angry", 1.5); r.maxAffinity = -0.35; r.minFamiliarity = 0.15; R.push_back(r);
    // At a funeral (enemies above already kept their distance): the bereaved
    // comfort kin and dear friends; other mourners nod; nobody waves. At a
    // wedding: the guests' congratulations, from anyone not cool on the player.
    r = rr("Hug", "social_hug_long_comfort", "emote_face_grief", 3.0); r.activity = Activity::Funeral; r.stages = mask({C, T, A, E});
    r.needKin = true; r.minFamiliarity = 0.3; r.say = Talk::Condole; R.push_back(r);
    r = rr("Hug", "social_hug_long_comfort", "emote_face_grief", 3.0); r.activity = Activity::Funeral; r.stages = mask({T, A, E});
    r.minAffinity = 0.6; r.minFamiliarity = 0.5; r.say = Talk::Condole; R.push_back(r);
    r = rr("Nod", "social_greet_nod", "emote_face_grief", 2.0); r.activity = Activity::Funeral; r.stages = mask({T, A, E});
    r.minFamiliarity = 0.1; r.say = Talk::Condole; r.chance = 0.5; R.push_back(r);
    r = rr("Glance", "", "emote_face_sad", 1.5); r.activity = Activity::Funeral; R.push_back(r);
    r = rr("Hug", "social_greet_hug_quick", "emote_face_joy_big", 2.0); r.activity = Activity::Wedding; r.stages = mask({C, T, A, E});
    r.needKin = true; r.minAffinity = 0.0; r.minFamiliarity = 0.3; r.say = Talk::Congratulate; R.push_back(r);
    r = rr("Wave", "social_greet_wave", "emote_face_happy", 1.5); r.activity = Activity::Wedding; r.minFamiliarity = 0.1; r.minAffinity = -0.1;
    r.say = Talk::Congratulate; R.push_back(r);
    // Family and sweethearts.
    r = rr("Hug", "social_greet_hug_quick", "emote_face_happy", 2.0); r.needKin = true; r.minAffinity = 0.3; r.minFamiliarity = 0.4; r.notGrieving = true; r.chance = 0.6; r.approach = true; r.say = Talk::Greet; R.push_back(r);
    r = rr("Smitten", "social_greet_wave", "emote_face_smitten", 2.5); r.stages = mask({T, A, E}); r.minRomance = 0.45; r.minAffinity = 0.2; r.say = Talk::Greet; R.push_back(r);
    // Friends.
    r = rr("Approach", "social_greet_wave", "emote_face_happy", 2.0); r.minAffinity = 0.4; r.minFamiliarity = 0.4; r.minSociability = 0.6; r.notGrieving = true; r.chance = 0.35; r.approach = true; r.say = Talk::Greet; R.push_back(r);
    r = rr("Wave", "social_greet_wave", "emote_face_happy", 1.5); r.minAffinity = 0.25; r.minFamiliarity = 0.3; r.say = Talk::Greet; R.push_back(r);
    r = rr("Nod", "social_greet_nod", "", 1.0); r.stages = mask({T, A, E}); r.minAffinity = -0.35; r.minFamiliarity = 0.12; R.push_back(r);
    r = rr("Wave", "social_greet_wave", "", 1.0); r.stages = mask({C}); r.minFamiliarity = 0.12; R.push_back(r);
    // Strangers.
    r = rr("Glance", "", "", 0.8); r.minSociability = 0.55; r.chance = 0.6; R.push_back(r);
    r = rr("Ignore", "", "", 0.0); R.push_back(r);
    t.reactions = R;
  }
  {
    ChatTuning c;
    c.act = Activity::Socialise; t.chats.push_back(c);
    c = ChatTuning(); c.act = Activity::Meal; c.turnMinutes = 4.0; c.quietShare = 0.3; c.gossipShare = 0.3; t.chats.push_back(c);
    c = ChatTuning(); c.act = Activity::Visit; c.turnMinutes = 4.0; c.gossipShare = 0.4; t.chats.push_back(c);
    c = ChatTuning(); c.act = Activity::Stroll; c.turnMinutes = 3.0; c.quietShare = 0.4; c.gossipShare = 0.25; t.chats.push_back(c);
    c = ChatTuning(); c.act = Activity::Porch; c.turnMinutes = 5.0; c.quietShare = 0.3; c.gossipShare = 0.45; t.chats.push_back(c);
    c = ChatTuning(); c.act = Activity::Wedding; c.turnMinutes = 2.5; c.gossipShare = 0.15; c.topic = Talk::Congratulate; c.principalShare = 0.5;
    t.chats.push_back(c);
    // Mourners mostly stand quiet; when someone speaks it's a memory of the dead.
    c = ChatTuning(); c.act = Activity::Funeral; c.turnMinutes = 6.0; c.quietShare = 0.6; c.gossipShare = 0.0; c.topic = Talk::Remember;
    c.talkAnim = "social_chat_talk_loop"; c.listenAnim = "life_funeral_mourn_stand"; c.laughAnim = ""; c.gaspAnim = ""; c.reactChance = 0.0; c.replyShare = 0.6;
    c.principalShare = 0.5; // condolences to the family (they may answer); other turns are memories
    c.farewell = false;
    t.chats.push_back(c);
  }
  auto mf = [](Mood m, const char* a) { MoodFace f; f.mood = m; f.anim = a; return f; };
  t.faces = {mf(Mood::Happy, "emote_face_happy"), mf(Mood::Sad, "emote_face_sad"), mf(Mood::Angry, "emote_face_angry"),
             mf(Mood::Tired, "emote_face_tired"), mf(Mood::Grieving, "emote_face_grief"), mf(Mood::Elated, "emote_face_joy_big")};
  return t;
}

// --- JSON ------------------------------------------------------------------------

namespace {

struct Writer {
  std::string out;
  int indent = 0;
  bool inl = false; // one-line object (list items)
  std::vector<bool> first{true};

  void key(const char* k) {
    if (!first.back()) out += inl ? ", " : ",\n";
    else if (!inl) out += "\n";
    first.back() = false;
    if (!inl) out += std::string(size_t(indent) * 2, ' ');
    out += quoteJson(k) + ": ";
  }
  void raw(const char* k, const std::string& v) { key(k); out += v; }
  void f(const char* k, double& v) { raw(k, formatNumber(v)); }
  void i(const char* k, int& v) { raw(k, formatNumber(double(v))); }
  void b(const char* k, bool& v) { raw(k, v ? "true" : "false"); }
  void s(const char* k, std::string& v) { raw(k, quoteJson(v)); }
  void role(const char* k, Role& v) { raw(k, quoteJson(toString(v))); }
  void place(const char* k, Role& v) { role(k, v); }
  void stage(const char* k, Stage& v) { raw(k, quoteJson(toString(v))); }
  void act(const char* k, Activity& v) { raw(k, quoteJson(toString(v))); }
  void actAny(const char* k, Activity& v) { raw(k, quoteJson(v == Activity::Count ? "any" : toString(v))); }
  void talk(const char* k, Talk& v) { raw(k, quoteJson(toString(v))); }
  void mood(const char* k, Mood& v) { raw(k, quoteJson(toString(v))); }
  void event(const char* k, EventKind& v) { raw(k, quoteJson(toString(v))); }
  void stages(const char* k, StageMask& v) { raw(k, quoteJson(stageMaskToString(v))); }
  void season(const char* k, SeasonMul& v) {
    raw(k, "[" + formatNumber(v.v[0]) + ", " + formatNumber(v.v[1]) + ", " + formatNumber(v.v[2]) + ", " + formatNumber(v.v[3]) + "]");
  }
  template <class T, class Fn>
  void list(const char* k, std::vector<T>& vec, Fn fn) {
    key(k);
    out += "[";
    ++indent;
    for (size_t n = 0; n < vec.size(); ++n) {
      out += n ? ",\n" : "\n";
      out += std::string(size_t(indent) * 2, ' ') + "{ ";
      inl = true;
      first.push_back(true);
      fn(*this, vec[n]);
      first.pop_back();
      inl = false;
      out += " }";
    }
    --indent;
    out += "\n" + std::string(size_t(indent) * 2, ' ') + "]";
  }
};

struct Reader {
  const JsonValue* obj = nullptr;
  std::string* err = nullptr;
  std::string path;
  std::vector<std::string> seen;

  const JsonValue* at(const char* k, JsonValue::Type t) {
    seen.push_back(k);
    const JsonValue* v = obj ? obj->get(k) : nullptr;
    if (!v) return nullptr;
    if (v->type != t) { bad(k, "has the wrong type"); return nullptr; }
    return v;
  }
  void bad(const char* k, const char* why) {
    if (err->empty()) *err = path + "." + k + " " + why;
  }
  // Clock hours ("...Hour", open/close/wake) must fall within two days either side;
  // durations ("...Hours", "hours") within a day; anything else within +-1e6.
  static bool endsWith(const std::string& s, const char* tail) {
    const std::string t(tail);
    return s.size() >= t.size() && s.compare(s.size() - t.size(), t.size(), t) == 0;
  }
  void f(const char* k, double& v) {
    auto* j = at(k, JsonValue::Type::Number);
    if (!j) return;
    const double x = j->number;
    const std::string key(k);
    const bool clock = endsWith(key, "Hour") || key == "open" || key == "close" || key == "wake" || key == "bed";
    const bool span = endsWith(key, "Hours") || key == "hours";
    if (!(x > -1.0e6 && x < 1.0e6)) { bad(k, "is out of range"); return; }
    if (clock && !(x >= -48.0 && x <= 48.0)) { bad(k, "must be a clock hour (-48..48)"); return; }
    if (span && !(x >= 0.0 && x <= 24.0)) { bad(k, "must be 0..24 hours"); return; }
    v = x;
  }
  void i(const char* k, int& v) {
    if (auto* j = at(k, JsonValue::Type::Number)) {
      if (!(j->number > -1.0e9 && j->number < 1.0e9)) { bad(k, "is out of range"); return; }
      v = int(j->number);
      if (double(v) != j->number) bad(k, "must be a whole number");
    }
  }
  void b(const char* k, bool& v) { if (auto* j = at(k, JsonValue::Type::Bool)) v = j->boolean; }
  void s(const char* k, std::string& v) { if (auto* j = at(k, JsonValue::Type::String)) v = j->string; }
  template <class E, class P>
  void en(const char* k, E& v, P parse) {
    if (auto* j = at(k, JsonValue::Type::String)) { if (!parse(j->string, v)) bad(k, ("has an unknown name '" + j->string + "'").c_str()); }
  }
  void role(const char* k, Role& v) { en(k, v, parseRole); }
  // A real place role ("any" only makes sense for idles).
  void place(const char* k, Role& v) { role(k, v); if (v == Role::Count) bad(k, "can't be 'any' here"); }
  void stage(const char* k, Stage& v) { en(k, v, parseStage); }
  void act(const char* k, Activity& v) { en(k, v, parseActivity); }
  void actAny(const char* k, Activity& v) {
    if (auto* j = at(k, JsonValue::Type::String)) {
      if (j->string == "any") v = Activity::Count;
      else if (!parseActivity(j->string, v)) bad(k, ("has an unknown name '" + j->string + "'").c_str());
    }
  }
  void talk(const char* k, Talk& v) { en(k, v, parseTalk); }
  void mood(const char* k, Mood& v) { en(k, v, parseMood); }
  void event(const char* k, EventKind& v) { en(k, v, parseEvent); }
  void stages(const char* k, StageMask& v) { en(k, v, parseStageMask); }
  void season(const char* k, SeasonMul& v) {
    if (auto* j = at(k, JsonValue::Type::Array)) {
      if (j->array.size() != 4) { bad(k, "needs 4 numbers"); return; }
      for (size_t n = 0; n < 4; ++n) {
        if (j->array[n].type != JsonValue::Type::Number) { bad(k, "needs 4 numbers"); return; }
        v.v[n] = j->array[n].number;
      }
    }
  }
  void checkUnknown() {
    if (!obj) return;
    for (const auto& kv : obj->object) {
      bool ok = false;
      for (const std::string& s2 : seen) ok = ok || s2 == kv.first;
      if (!ok && err->empty()) *err = path + "." + kv.first + " is not a known setting";
    }
  }
  template <class T, class Fn>
  void list(const char* k, std::vector<T>& vec, Fn fn) {
    const JsonValue* j = at(k, JsonValue::Type::Array);
    if (!j) return;
    vec.clear();
    for (size_t n = 0; n < j->array.size(); ++n) {
      Reader sub;
      sub.obj = &j->array[n];
      sub.err = err;
      sub.path = path + "." + k + "[" + std::to_string(n) + "]";
      if (sub.obj->type != JsonValue::Type::Object) { bad(k, "items must be objects"); return; }
      vec.emplace_back();
      fn(sub, vec.back());
      sub.checkUnknown();
    }
  }
};

template <class V>
void visit(V& v, Tuning& t) {
  v.f("dayStartHour", t.dayStartHour);
  v.b("weekdays", t.weekdays);
  v.i("restWeekday", t.restWeekday);
  v.s("schoolSeasons", t.schoolSeasons);
  v.f("retireAge", t.retireAge);
  v.f("wakeConscientiousness", t.wakeConscientiousness);
  v.f("minAwakeHours", t.minAwakeHours);
  v.f("minBlockMinutes", t.minBlockMinutes);
  v.f("travelSlackMinutes", t.travelSlackMinutes);
  v.f("eventWakeMargin", t.eventWakeMargin);
  v.f("bedMargin", t.bedMargin);
  v.f("workWakeMargin", t.workWakeMargin);
  v.f("minFreeHours", t.minFreeHours);
  v.f("travelMinMinutes", t.travelMinMinutes);
  v.f("travelMaxMinutes", t.travelMaxMinutes);
  v.f("idleSliceMinutes", t.idleSliceMinutes);
  v.f("detour", t.detour);
  v.f("lunchOutChance", t.lunchOutChance);
  v.f("lunchHour", t.lunchHour);
  v.f("lunchHours", t.lunchHours);
  v.f("sickChance", t.sickChance);
  v.f("sickElderBonus", t.sickElderBonus);
  v.f("sickClinicChance", t.sickClinicChance);
  v.f("sickClinicHour", t.sickClinicHour);
  v.f("sickClinicHours", t.sickClinicHours);
  v.f("pregnantClinicChance", t.pregnantClinicChance);
  v.f("pregnantClinicHour", t.pregnantClinicHour);
  v.f("pregnantClinicHours", t.pregnantClinicHours);
  v.f("churchHour", t.churchHour);
  v.f("churchHours", t.churchHours);
  v.f("churchBase", t.churchBase);
  v.f("serviceHour", t.serviceHour);
  v.f("serviceHours", t.serviceHours);
  v.f("serviceScale", t.serviceScale);
  v.f("churchElderBonus", t.churchElderBonus);
  v.f("churchGriefBonus", t.churchGriefBonus);
  v.f("familyDevotion", t.familyDevotion);
  v.f("griefGrieving", t.griefGrieving);
  v.f("griefSad", t.griefSad);
  v.f("griefSimDays", t.griefSimDays);
  v.i("gossipSimDays", t.gossipSimDays);
  v.f("griefKin", t.griefKin);
  v.f("griefFriend", t.griefFriend);
  v.f("sickTired", t.sickTired);
  v.f("happyChance", t.happyChance);
  v.f("happyMaxRain", t.happyMaxRain);
  v.season("darkHour", t.darkHour);
  v.f("umbrellaRain", t.umbrellaRain);
  v.f("umbrellaShare", t.umbrellaShare);
  v.f("hurryRain", t.hurryRain);
  v.s("hurryAnim", t.hurryAnim);
  v.f("hurrySpeedMul", t.hurrySpeedMul);
  v.f("hurryMaxAge", t.hurryMaxAge);
  v.f("happyMaxSnow", t.happyMaxSnow);
  v.f("idleMoodBoost", t.idleMoodBoost);
  v.f("angryFeudChance", t.angryFeudChance);
  v.f("elatedDays", t.elatedDays);
  v.i("maxGroup", t.maxGroup);
  v.f("friendMinScore", t.friendMinScore);
  v.f("joinChance", t.joinChance);
  v.f("partnerShare", t.partnerShare);
  v.f("friendKinBonus", t.friendKinBonus);
  v.f("friendJitter", t.friendJitter);
  v.f("joinWindowMinutes", t.joinWindowMinutes);
  v.f("eventGapMinutes", t.eventGapMinutes);
  v.f("eventLatestEndHour", t.eventLatestEndHour);
  v.f("circleBase", t.circleBase);
  v.f("circlePerMember", t.circlePerMember);
  v.f("circleRingStep", t.circleRingStep);
  v.i("priorityEvent", t.priorityEvent);
  v.i("priorityGrieving", t.priorityGrieving);
  v.i("priorityGathering", t.priorityGathering);
  v.i("priorityNear", t.priorityNear);
  v.f("priorityNearMetres", t.priorityNearMetres);
  v.list("roles", t.roles, [](V& w, RoleHours& h) {
    w.place("role", h.role); w.f("open", h.open); w.f("close", h.close); w.s("days", h.days);
    w.f("shiftHours", h.shiftHours); w.f("shiftJitter", h.shiftJitter); w.b("outdoor", h.outdoor);
  });
  v.list("placeNames", t.placeNames, [](V& w, PlaceName& p) { w.s("name", p.name); w.place("role", p.role); });
  v.list("rhythms", t.rhythms, [](V& w, StageRhythm& r) {
    w.stage("stage", r.stage); w.f("wake", r.wake); w.f("wakeJitter", r.wakeJitter); w.f("bed", r.bed);
    w.f("bedJitter", r.bedJitter); w.f("restDayLie", r.restDayLie); w.f("walkSpeed", r.walkSpeed);
  });
  v.list("free", t.free, [](V& w, FreeActivity& a) {
    w.act("act", a.act); w.place("role", a.role); w.stages("stages", a.stages); w.f("weight", a.weight);
    w.f("minHours", a.minHours); w.f("maxHours", a.maxHours); w.f("fromHour", a.fromHour); w.f("toHour", a.toHour);
    w.season("season", a.season); w.f("rainMul", a.rainMul); w.f("snowMul", a.snowMul);
    w.f("sociability", a.sociability); w.f("grief", a.grief); w.f("restDayMul", a.restDayMul); w.b("companion", a.companion);
    w.i("maxPerDay", a.maxPerDay); w.f("darkMul", a.darkMul);
  });
  v.list("events", t.events, [](V& w, EventTuning& e) {
    w.event("kind", e.kind); w.f("startHour", e.startHour); w.f("hours", e.hours); w.f("minAffinity", e.minAffinity);
    w.f("acquaintance", e.acquaintance); w.f("minFamiliarity", e.minFamiliarity); w.b("everyone", e.everyone);
    w.f("everyoneChance", e.everyoneChance);
  });
  v.list("idles", t.idles, [](V& w, IdleAnim& a) {
    w.act("act", a.act); w.role("role", a.role); w.stages("stages", a.stages); w.mood("mood", a.mood);
    w.s("anim", a.anim); w.f("weight", a.weight);
  });
  v.list("walks", t.walks, [](V& w, WalkStyle& a) {
    w.stages("stages", a.stages); w.mood("mood", a.mood); w.f("minAge", a.minAge); w.f("minFrailty", a.minFrailty);
    w.s("anim", a.anim); w.f("speedMul", a.speedMul);
  });
  v.list("reactions", t.reactions, [](V& w, ReactionRule& r) {
    w.s("kind", r.kind); w.stages("stages", r.stages); w.f("minAffinity", r.minAffinity); w.f("maxAffinity", r.maxAffinity);
    w.f("minFamiliarity", r.minFamiliarity); w.f("minRomance", r.minRomance); w.f("minUncanny", r.minUncanny);
    w.f("minSociability", r.minSociability); w.b("needKin", r.needKin); w.b("needFeud", r.needFeud);
    w.b("needRemembers", r.needRemembers); w.b("notGrieving", r.notGrieving); w.f("chance", r.chance);
    w.s("anim", r.anim); w.s("face", r.face); w.f("lookSeconds", r.lookSeconds); w.b("approach", r.approach);
    w.f("keepAway", r.keepAway); w.actAny("activity", r.activity); w.talk("say", r.say);
  });
  v.list("faces", t.faces, [](V& w, MoodFace& f) { w.mood("mood", f.mood); w.s("anim", f.anim); });
  v.list("chats", t.chats, [](V& w, ChatTuning& c) {
    w.act("act", c.act); w.f("turnMinutes", c.turnMinutes); w.f("quietShare", c.quietShare); w.f("gossipShare", c.gossipShare);
    w.talk("topic", c.topic); w.s("talkAnim", c.talkAnim); w.s("gossipAnim", c.gossipAnim); w.s("listenAnim", c.listenAnim);
    w.s("laughAnim", c.laughAnim); w.s("gaspAnim", c.gaspAnim); w.f("reactChance", c.reactChance); w.f("replyShare", c.replyShare);
    w.f("principalShare", c.principalShare); w.b("farewell", c.farewell);
  });
  v.f("streetLaneInset", t.streetLaneInset);
  v.f("streetVergeMetres", t.streetVergeMetres);
  v.f("streetSnapMetres", t.streetSnapMetres);
  v.f("streetDirectMetres", t.streetDirectMetres);
  v.f("streetMiterLimit", t.streetMiterLimit);
  v.f("streetSpeedCap", t.streetSpeedCap);
  v.f("greetingAsideShare", t.greetingAsideShare);
  v.f("bandEnemyAffinity", t.bands.enemyAffinity);
  v.f("bandCloseAffinity", t.bands.closeAffinity);
  v.f("bandCloseFamiliarity", t.bands.closeFamiliarity);
  v.f("bandFriendAffinity", t.bands.friendAffinity);
  v.f("bandAcquaintanceFamiliarity", t.bands.acquaintanceFamiliarity);
  v.f("bandDislikedAffinity", t.bands.dislikedAffinity);
  v.f("journeyDriveOverMetres", t.journeys.driveOverMetres);
  v.f("journeyMinDriverAge", t.journeys.minDriverAge);
  v.f("journeyMaxDriverAge", t.journeys.maxDriverAge);
  v.f("journeyBikeOverMetres", t.journeys.bikeOverMetres);
  v.f("journeyMinBikeAge", t.journeys.minBikeAge);
  v.f("journeyBikeShare", t.journeys.bikeShare);
  v.f("journeyBoardMinutes", t.journeys.boardMinutes);
}

} // namespace

std::string toJson(const Tuning& in) {
  Tuning t = in;
  Writer w;
  w.out = "{";
  std::string schema = "its-history/npc/tuning@1", credit = "Apoth/TP",
              note = "Generated by ihnpc_tool --dump-config from Libs/NPC Tuning::defaults(). Edit the defaults, then regenerate.";
  w.s("schema", schema);
  w.s("credit", credit);
  w.s("note", note);
  visit(w, t);
  w.out += "\n}\n";
  return w.out;
}

bool fromJson(const std::string& text, Tuning& out, std::string& error) {
  error.clear();
  JsonValue root;
  if (!parseJson(text, root, error)) return false;
  if (root.type != JsonValue::Type::Object) { error = "the tuning file must be an object"; return false; }
  Tuning t = Tuning::defaults();
  Reader r;
  r.obj = &root;
  r.err = &error;
  r.path = "tuning";
  std::string ignore;
  r.s("schema", ignore);
  r.s("credit", ignore);
  r.s("note", ignore);
  visit(r, t);
  r.checkUnknown();
  if (error.empty()) {
    if (t.restWeekday < 0 || t.restWeekday > 6) error = "tuning.restWeekday must be 0..6";
    else if (t.maxGroup < 2) error = "tuning.maxGroup must be at least 2";
    else if (t.schoolSeasons.size() != 4) error = "tuning.schoolSeasons needs 4 characters";
    for (const RoleHours& h : t.roles)
      if (error.empty() && h.days.size() != 7) error = std::string("tuning.roles: ") + toString(h.role) + " days needs 7 characters";
    for (const FreeActivity& f : t.free)
      if (error.empty() && f.maxPerDay < 0) error = "tuning.free: maxPerDay can't be negative";
  }
  if (!error.empty()) return false;
  out = t;
  return true;
}

} // namespace ihnpc
