// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
// Moment-to-moment behaviour on top of a day plan: where someone is right now
// and whether they're visible, which idle and walk animations to play, how
// they react to the player's character, and where they stand in a group.
#pragma once

#include "ItsHistoryNPC/Tuning.h"
#include "ItsHistoryNPC/Types.h"

namespace ihnpc {

struct Whereabouts {
  bool planned = false;
  Activity act = Activity::AtHome;
  Id place = kNone;       // where they are (Travel: where they're heading)
  Id from = kNone;        // Travel: where they set out from
  double travelAlpha = 0; // Travel: 0 at `from` .. 1 at `place`
  bool outdoors = false;  // on the street, in the park, in the cemetery, on the porch
  Mood mood = Mood::Neutral;
  int32_t gathering = -1; // TownDay::gatherings index
  Id with = kNone;
  int blockStart = 0, blockEnd = 0; // plan minutes
  int minutesLeft = 0;
  const char* anim = "";  // idle anim, or walk anim while travelling
  double walkSpeedMul = 1.0;
  const char* prop = "";  // held prop: "umbrella" outdoors in the rain, else empty
  // Conversation in a group (Tuning::chats): who is talking this turn.
  Talk talk = Talk::None;   // the topic of the turn (None: a quiet turn, or no conversation)
  bool speaking = false;    // this person is the one talking
  Id speaker = kNone;       // who is talking this turn
  Id talkingTo = kNone;     // whom the speaker addresses
  bool reply = false;       // the speaker is answering talkingTo
  int chatTurn = -1;        // turn number within the gathering (new words each turn)
};

// Plans every gathering's conversation (planDay calls this). Members who are
// there at the start of a turn, and aren't infants or the player, take turns:
// someone opens (small talk, gossip, a memory at a funeral), and the one they
// addressed may answer next turn (Tuning chats replyShare). Nobody speaks two
// turns running. Deterministic, a pure function of the day.
// The funeral or wedding a gathering is for (same kind, place, overlapping
// time), or nullptr.
const TownEvent* eventOf(const Town& town, const Gathering& g);

void planChats(TownDay& day, const Town& town, const Tuning& tuning);

// The turn of gathering `g`'s conversation at `minute` (turn -1 when it has none).
ChatTurn chatAt(const TownDay& day, int g, int minute);

// The interaction band (Data/Narrative/interactions.json) between two people.
Band bandOf(const Tuning& tuning, double affinity, double familiarity, bool partner, bool kin);

// Where `person` is at `minute` (plan minutes, see Tuning::planMinute).
Whereabouts whereabouts(const TownDay& day, const Town& town, const Tuning& tuning, Id person, int minute);

// Who is at `place` (a building or landmark id) at `minute`, indoors or out,
// spawned or not: everyone planned there and not on the way (travelling, or a
// baby carried by someone travelling), infants included, players left out (the
// game knows where they are). Sorted by id.
std::vector<Id> peopleAt(const TownDay& day, const Town& town, const Tuning& tuning, Id place, int minute);

// Each home's state at `minute`, for lit windows (Lighting's EvaluateHouseWindows):
// who is in (by peopleAt's rules: players left out, infants counted), and whether
// all of them are asleep. Every Role::Home place is listed, empty ones too, by id.
struct HouseState {
  Id house = kNone;
  int occupants = 0;   // people in now
  int asleep = 0;      // of them, asleep
  bool occupied() const { return occupants > 0; }
  bool allAsleep() const { return occupants > 0 && asleep == occupants; }
};
std::vector<HouseState> houseStates(const TownDay& day, const Town& town, const Tuning& tuning, int minute);

// Where `person` is at `minute`: a building or landmark id, or kNone while
// travelling, for a player, or for anyone not in the plan.
Id placeOf(const TownDay& day, const Town& town, const Tuning& tuning, Id person, int minute);

// The idle anim for a person doing `act` at a place of `role`, changing every
// Tuning::idleSliceMinutes. Empty when nothing matches.
const char* idleAnim(const Tuning& tuning, Activity act, Role role, Stage stage, Mood mood, uint64_t personSeed, int minute);

// Does `p` carry an umbrella today (rain >= umbrellaRain, teens and up, a
// per-person-per-day share)? Shown whenever they're outdoors.
bool carriesUmbrella(const Town& town, const Tuning& t, const Person& p);

// The walk anim and speed multiplier for a person.

const WalkStyle* walkStyle(const Tuning& tuning, Stage stage, Mood mood, double age, double frailty);

// What a townsperson thinks of the player's character (the slice's
// FIHPersonView carries these from the sim).
struct PlayerTie {
  double affinity = 0.0;    // the NPC's affinity toward the player
  double familiarity = 0.0;
  double romance = 0.0;
  bool kin = false;
  bool feud = false;
  bool remembersPastSelf = false;
  double uncanny = 0.0;     // the player's Person::uncanny
  bool partner = false;     // the player is their partner (or courting)
};

struct Reaction {
  const ReactionRule* rule = nullptr; // nullptr: no rule matched (treat as Ignore)
  const char* kind = "Ignore";
  const char* anim = "";
  const char* face = "";
  double lookSeconds = 0.0;
  bool approach = false; // only when the NPC is free (not travelling to a commitment)
  double keepAway = 0.0;
  Talk say = Talk::None;   // what they say (the game picks the words)
  Band band = Band::Stranger; // the NPC's band toward the player, for the words
};

// `encounter` salts the roll so the same NPC can react differently on
// different meetings (pass e.g. the plan minute / 30).
// `doing` is what the NPC is doing now (rules may ask for an activity).
Reaction reactToPlayer(const Tuning& tuning, const Person& npc, Mood mood, const PlayerTie& tie,
                       bool free, uint64_t encounter, Activity doing = Activity::Count);

// Where member `index` of a group of `count` stands, in metres from the
// group's centre, facing the centre. Deterministic (table-based, no trig).
struct Slot {
  double x = 0, y = 0;
  double faceX = 0, faceY = 0; // unit vector toward the centre
};
Slot formationSlot(const Tuning& tuning, int count, int index);

// Today's mood for a person (also stored on DayPlan::mood by the planner).
Mood moodFor(const Town& town, const Tuning& tuning, const Person& p, bool sick);

} // namespace ihnpc
