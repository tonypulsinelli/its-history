// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
// Every tunable number for townsfolk behaviour. The defaults here are the
// shipped values; Data/NPC/townsfolk.json is generated from them
// (ihnpc_tool --dump-config) and the game loads that file, so designers tune
// from data. Hours are clock hours (7.5 = 7:30 AM). Season multipliers are
// [spring, summer, autumn, winter].
#pragma once

#include "ItsHistoryNPC/Types.h"

#include <string>
#include <vector>

namespace ihnpc {

struct SeasonMul {
  double v[4] = {1.0, 1.0, 1.0, 1.0};
};

// When a kind of place is open and who works there when.
struct RoleHours {
  Role role = Role::Work;
  double open = 8.0, close = 17.0; // clock hours
  std::string days = "1111110";    // open on weekday 0..6 ('1' = open)
  double shiftHours = 8.0;         // a worker's shift, starting near `open`
  double shiftJitter = 0.5;        // +- hours on the shift start
  bool outdoor = false;            // people there are visible (park, cemetery)
};

// A sim workplace name and the role it plays in town life.
struct PlaceName {
  std::string name;
  Role role = Role::Work;
};

struct StageRhythm {
  Stage stage = Stage::Adult;
  double wake = 6.75, wakeJitter = 0.5;
  double bed = 22.5, bedJitter = 0.75;
  double restDayLie = 1.0; // extra sleep on the rest day
  double walkSpeed = 1.3;  // metres per second
};

// Something a person may choose to do with free time.
struct FreeActivity {
  Activity act = Activity::Stroll;
  Role role = Role::Street;      // where it happens (Home = their own home)
  StageMask stages = kAllStages;
  double weight = 1.0;
  double minHours = 0.5, maxHours = 1.5;
  double fromHour = 8.0, toHour = 21.0; // may start in this window
  SeasonMul season;
  double rainMul = 1.0;   // weight multiplier at full rain (blends from 1)
  double snowMul = 1.0;   // weight multiplier at full snow
  double sociability = 0.0; // weight *= 1 + sociability * (trait - 0.5) * 2
  double grief = 0.0;       // weight *= 1 + grief * person.grief
  double restDayMul = 1.0;  // weight multiplier on the rest day
  double darkMul = 1.0;     // weight multiplier when it would start after dark (Tuning::darkHour)
  bool companion = false;   // looks for a friend to share it with
  int maxPerDay = 3;        // times a day someone picks this (being invited doesn't count)
};

// An idle animation for someone doing `act` at a place of `role`.
// Role::Count and Mood::Count mean "any".
struct IdleAnim {
  Activity act = Activity::AtHome;
  Role role = Role::Count;
  StageMask stages = kAllStages;
  Mood mood = Mood::Count;
  std::string anim;     // id in Data/Characters/animations.csv
  double weight = 1.0;
};

// How someone walks. First match wins.
struct WalkStyle {
  StageMask stages = kAllStages;
  Mood mood = Mood::Count;  // Count = any
  double minAge = 0.0;
  double minFrailty = 0.0;
  std::string anim;
  double speedMul = 1.0;
};

// How someone reacts when the player's character passes. First rule whose
// conditions hold (and whose chance roll passes) wins.
struct ReactionRule {
  std::string kind;           // Ignore, Glance, Nod, Wave, Hug, Approach, Avoid, Glare, Stare, Smitten
  StageMask stages = kAllStages;
  double minAffinity = -1.0, maxAffinity = 1.0; // the NPC's affinity toward the player
  double minFamiliarity = 0.0;
  double minRomance = 0.0;
  double minUncanny = 0.0;
  double minSociability = 0.0;
  bool needKin = false;
  bool needFeud = false;
  bool needRemembers = false; // remembers a past self of the player
  bool notGrieving = false;
  double chance = 1.0;
  std::string anim;           // body anim (Data/Characters/animations.csv)
  std::string face;           // face anim, may be empty
  double lookSeconds = 1.5;   // head-turn time
  bool approach = false;      // walks over to talk (only when free)
  double keepAway = 0.0;      // metres: crosses the street to keep this far away
  Activity activity = Activity::Count; // only while the NPC is doing this (Count = any)
  Talk say = Talk::None;      // what they say (Greet: interactions.json talk lines by band)
};

// Turn-taking in a group: one member speaks for a turn, the rest listen, and
// the one addressed may laugh or gasp. Only for groups doing `act`.
struct ChatTuning {
  Activity act = Activity::Socialise;
  double turnMinutes = 3.0;
  double quietShare = 0.0;     // share of turns nobody speaks (a funeral)
  double gossipShare = 0.35;   // share of spoken turns that are gossip (the rest: `topic`)
  Talk topic = Talk::SmallTalk;
  std::string talkAnim = "social_chat_talk_loop";
  std::string gossipAnim = "social_gossip_whisper";
  std::string listenAnim = "social_chat_listen_loop";
  std::string laughAnim = "social_laugh";     // the one addressed, after small talk
  std::string gaspAnim = "social_gossip_gasp"; // the one addressed, after gossip
  double reactChance = 0.25;
  double replyShare = 0.7;     // the one addressed answers next turn (small talk, congratulations, condolences)
  // At a funeral or wedding: share of openers a guest addresses to the bereaved or
  // the couple (then the topic is Condole / Congratulate; to anyone else, a
  // funeral's `topic` or a wedding's small talk).
  double principalShare = 0.0;
  bool farewell = true;        // the group's last words are a goodbye (when they're small talk)
};

// Interaction bands (Data/Narrative/interactions.json), on the speaker's opinion
// of the listener. fromsim::syncTuning copies enemy and friend from the sim.
struct BandTuning {
  double enemyAffinity = -0.4;          // affinity at or below: Enemy (sim social.enemyThreshold)
  double closeAffinity = 0.7, closeFamiliarity = 0.6;
  double friendAffinity = 0.45;         // sim social.friendThreshold
  double acquaintanceFamiliarity = 0.1;
  double dislikedAffinity = -0.15;      // affinity at or below: "disliked" lines (npc_lines.json)
};

// The face a mood wears (Data/Characters/animations.csv emote ids).
struct MoodFace {
  Mood mood = Mood::Neutral;
  std::string anim;
};

struct EventTuning {
  EventKind kind = EventKind::Funeral;
  double startHour = 10.0;
  double hours = 1.0;
  double minAffinity = 0.35;     // ties at least this fond attend
  double acquaintance = 0.3;     // chance, times significance, for anyone familiar
  double minFamiliarity = 0.2;
  bool everyone = false;         // festivals: anyone may come
  double everyoneChance = 0.0;
};

// How the day's journeys are made (Journeys.h), for the Vehicles studio.
struct JourneyTuning {
  double driveOverMetres = 900.0; // an adult with the household car drives at least this far
  double minDriverAge = 17.0, maxDriverAge = 88.0;
  double bikeOverMetres = 600.0;  // children and teens may cycle at least this far
  double minBikeAge = 9.0;
  double bikeShare = 0.4;         // share of them who do (per person per day)
  // A driver seen outdoors walks back to the car for this long (plan minutes; at
  // Standard pace a plan minute is ~0.15-0.3 real seconds, and the walk is a few
  // metres), at most half the trip.
  double boardMinutes = 20.0;
};

struct Tuning {
  // --- the day ---------------------------------------------------------
  double dayStartHour = 5.0;   // the slice's visual day starts at 5 AM
  // A played day is a whole season (Gameplay's season-day clock), a typical
  // working day with weekends averaged in, so by default there is no week:
  // everyone works and goes to school every played day. weekdays = true
  // brings back a 7-day week (Calendar::weekday, rest day restWeekday).
  bool weekdays = false;
  int restWeekday = 6;         // the day off (church, no school), when weekdays is on
  std::string schoolSeasons = "1111"; // school is in session in [spring, summer, autumn, winter]
  double retireAge = 65.0;     // the sim's retireAge (fromsim::syncTuning copies it)
  double wakeConscientiousness = 0.6; // hours earlier, most to least conscientious
  double minAwakeHours = 2.0;
  double minBlockMinutes = 15.0;   // shorter scraps of a commitment are dropped
  double travelSlackMinutes = 10.0; // a stretch keeps this much when walking time is carved from it
  double eventWakeMargin = 1.0;    // hours up before an early event
  double bedMargin = 0.5;          // hours up after a late event or shift
  double workWakeMargin = 0.67;    // hours up before leaving for work
  double minFreeHours = 0.4;   // shorter gaps stay at home
  double travelMinMinutes = 2.0, travelMaxMinutes = 25.0;
  double idleSliceMinutes = 12.0; // idle anims change this often
  double detour = 1.3;         // street distance / straight-line distance
  double lunchOutChance = 0.2; // a worker on a long shift eats at the diner
  double lunchHour = 12.25, lunchHours = 0.75;

  std::vector<RoleHours> roles;
  std::vector<PlaceName> placeNames;
  std::vector<StageRhythm> rhythms;
  std::vector<FreeActivity> free;

  // --- health ----------------------------------------------------------
  double sickChance = 0.02;      // per day, times (0.5 + frailty), times (1 + elder bonus)
  double sickElderBonus = 1.0;
  double sickClinicChance = 0.5; // the sick go to the clinic rather than stay in bed
  double sickClinicHour = 9.0, sickClinicHours = 1.0;
  double pregnantClinicChance = 0.15;
  double pregnantClinicHour = 14.0, pregnantClinicHours = 0.75;

  // --- worship ---------------------------------------------------------
  double churchHour = 10.0, churchHours = 1.25;
  double churchBase = 0.3;       // chance on the rest day, by a stable per-person devotion
  double serviceHour = 7.0, serviceHours = 0.75; // without weekdays: a short morning service every day
  double serviceScale = 0.35;    // ...that this share of the rest-day congregation attends
  double churchElderBonus = 0.3;
  double churchGriefBonus = 0.3;
  double familyDevotion = 0.6;   // how much of devotion is the household's (the rest is the person's)

  // --- grief and moods -------------------------------------------------
  double griefGrieving = 0.45;   // grief at or above this: the Grieving mood
  double griefSad = 0.15;        // above this: Sad
  double griefSimDays = 728.0;   // the game's grief fill: fades to nothing over this many sim days
  int gossipSimDays = 364;       // gossip and chat news: facts from this many sim days back (a sim year)
  double griefKin = 1.0;         // grief scale for close kin; others by how fond they were
  double griefFriend = 0.7;
  double sickTired = 1.0;        // the sick are Tired
  double happyChance = 0.25;     // on a fine rest day, times sociability * 2
  double happyMaxRain = 0.3, happyMaxSnow = 0.5; // a fine day
  // Night and rain (NPC-15).
  SeasonMul darkHour;               // clock hour it gets dark, by season (free time outdoors thins after it)
  double umbrellaRain = 0.35;       // from this much rain, teens and up outdoors may carry an umbrella
  double umbrellaShare = 0.8;       // ... this share of them (per person per day)
  double hurryRain = 0.5;           // from this much rain, those without one hurry when walking
  std::string hurryAnim = "loco_jog";
  double hurrySpeedMul = 1.25;
  double hurryMaxAge = 70.0;        // older people don't run
  double idleMoodBoost = 2.0;    // mood-specific idles weigh this much more when they match
  double angryFeudChance = 0.5;  // when a feud enemy shares a gathering
  double elatedDays = 1.0;       // principals of a wedding or birth are Elated that day

  // --- gatherings ------------------------------------------------------
  int maxGroup = 5;
  double friendMinScore = 0.12;  // affinity * familiarity to invite a friend
  double joinChance = 0.55;      // to join a friend already out
  double partnerShare = 0.6;     // free time spent with a partner, when both are free
  double friendKinBonus = 0.15;  // added to a relative's friend score
  double friendJitter = 0.1;     // random spread on friend scores
  double joinWindowMinutes = 30.0; // join friends already out if they started this recently

  // --- events ----------------------------------------------------------
  std::vector<EventTuning> events;
  double eventGapMinutes = 15.0;  // two events of a kind on one day: the second starts after the first, plus this
  double eventLatestEndHour = 24.0; // later ones are dropped

  // --- animation -------------------------------------------------------
  std::vector<IdleAnim> idles;
  std::vector<WalkStyle> walks;
  std::vector<ReactionRule> reactions;
  std::vector<MoodFace> faces;
  std::vector<ChatTuning> chats;
  BandTuning bands;
  JourneyTuning journeys;

  // --- who the game keeps on screen when the street is full (added to Slice's priority)
  int priorityEvent = 30;        // at a funeral or wedding
  int priorityGrieving = 10;
  int priorityGathering = 5;     // in any group
  int priorityNear = 40;         // right by the camera, fading to 0 at priorityNearMetres:
  double priorityNearMetres = 120.0; // the crowd follows the player round town

  // --- walking on the streets (Data/Town/roads.json) ------------------
  double streetLaneInset = 0.5;   // where on the pavement people walk: 0 kerb .. 1 house side
  double streetVergeMetres = 0.8; // beside the road where there's no pavement
  double streetSnapMetres = 60.0; // farther than this from any street: walk straight
  double streetDirectMetres = 12.0; // closer than this: just walk over (next door)
  double streetMiterLimit = 3.0;  // corner joins reach at most this many lane offsets past the end
  double streetSpeedCap = 1.6;    // walk at most this much faster when the real street is longer than the plan's walk
  double greetingAsideShare = 0.2; // greetings that remark on the time of day or season instead

  // --- formation (conversation circles) --------------------------------
  double circleBase = 0.55;      // metres for a pair
  double circlePerMember = 0.15;
  double circleRingStep = 0.9;   // metres between rings of a big group

  static Tuning defaults();

  const RoleHours* hoursFor(Role r) const;
  const StageRhythm& rhythmFor(Stage s) const;
  const EventTuning* eventFor(EventKind k) const;
  const char* faceFor(Mood m) const; // "" when the mood has no face
  const ChatTuning* chatFor(Activity a) const; // nullptr: that activity has no conversation
  Role roleForName(const std::string& simName, Role fallback) const;
  int planMinute(double clockHour) const; // clock hour -> minutes from the plan day's start
};

// JSON round trip. fromJson starts from defaults() and overrides what the file has;
// unknown keys and bad enum names are reported in `error` (and fail the load).
std::string toJson(const Tuning& t);
bool fromJson(const std::string& text, Tuning& out, std::string& error);

} // namespace ihnpc
