#pragma once
// Turns what the sim wants a person to do into which animation row plays, in
// which slot, with which mood layers, height band and play rate. The UE layer
// (UIHAnimRouter component) maps the answer onto montages, Motion Matching
// tags and Contextual Animation Scenes. It's History, a game by Apoth/TP.
//
// The sim owns *what* happens; this owns *how it looks*. Pure functions over a
// loaded Catalog: no engine, no RNG, same answer on every compiler.
#include "ItsHistoryAnimation/Catalog.h"

#include <string>
#include <vector>

namespace ihanim {

struct Intent {
  std::string verb;            // a row id ("social_hug") or a verb stem ("loco_walk", "idle_stand", "needs_sleep")
  Stage stage = Stage::Adult;
  std::string mood = "neutral";
  double moodIntensity = 0.5;  // 0..1 from the sim
  bool hasCane = false;
  // Paired/group rows: the other person (ignored for solo rows)
  bool hasPartner = false;
  Stage partnerStage = Stage::Adult;
  double heightCm = 175, partnerHeightCm = 175;
};

struct Resolution {
  bool ok = false;
  std::string row;             // row id in animations.csv
  Stage clipStage = Stage::Adult;  // stage whose variant plays (== intent stage when exact)
  bool exactStage = false;     // false: nearest stage's variant, logged as a coverage gap
  Layer layer = Layer::FullBody;
  Sync sync = Sync::Solo;
  HeightBand band = HeightBand::Same;
  bool exactBand = true;       // false: the row has no clip for the band the pair needs
  std::string mmTag;           // Motion Matching mood tag
  std::string bodyAdditive;    // row id of the mood additive ("" = none)
  double additiveWeight = 0;   // 0..1; clamped to 0.7 on paired/group rows so contacts don't drift
  std::string face;            // face emotion row ("" = keep current)
  double timeoutS = 0;         // sim falls back after this if Anim.Complete never comes (duration x 1.5)
  std::string why;             // short trace for the dev overlay and coverage log
};

// Which clip variant a pair of people uses: by stage first (toddler/child with
// someone older), then by height ratio (>= 1.3 bend, >= 1.6 kneel), then elder.
HeightBand heightBandFor(Stage a, double heightA, Stage b, double heightB);

// ok=false when no row fits, or when the only fit is an adult-only or romance
// clip borrowed for a younger stage (content rule; `why` says so).
Resolution resolve(const Catalog& cat, const Intent& in);

// ---- Locomotion ------------------------------------------------------------
enum class GaitKind : uint8_t { Crawl, Toddle, Walk, Jog, Run };
const char* toString(GaitKind g);
constexpr double kIdleSpeed = 0.15;  // m/s; slower than this the person stands (no foot sliding)
struct GaitChoice {
  bool idle = false;           // true: stand still, `row` is the idle for this stage/mood
  GaitKind gait = GaitKind::Walk;
  std::string row;             // base row for the gait (mood suffix applied for walks)
  double playRate = 1.0;       // for Animation Sharing / non-MM tiers: speed / (authored x legScale)
  double cappedSpeed = 0;      // m/s actually allowed (elders never run, toddlers never jog)
};
// legScale: leg length vs the adult reference body (from the character body bands, 1.0 for adults).
GaitChoice chooseGait(const Catalog& cat, Stage stage, double desiredSpeed, double legScale,
                      const std::string& mood, bool hasCane);

// ---- Interrupts (ANIMATION.md section 11) ------------------------------------
// Urgency 3 (fire, death) cancels anything now. Urgency 2 waits for the next
// blend-safe notify. Urgency 1 queues. Studio addition: a new intent less urgent
// than the one playing always queues, so a chat never cuts into a death beat.
enum class InterruptAction : uint8_t { Now, AtBlendSafe, Queue };
InterruptAction interruptFor(int newUrgency, int currentUrgency);

// ---- Crowd tiers -------------------------------------------------------------
enum class Tier : uint8_t { Hero, Near, Mid, Far, OffLot };
const char* toString(Tier t);
// relationship 0..1 to the player keeps family smooth a little further out.
Tier tierFor(bool isPlayerOrPartner, bool visible, double distanceM, double relationship);
double updateHzFor(Tier t);

// ---- Deaths: always tasteful, always a cutaway -------------------------------
// Mirrors ItsHistory::DeathKind in Sim/Public (kept separate: Libs never include Sim).
enum class DeathKind : uint8_t { Illness, OldAge, Childbirth, Accident, Killed, Suicide };
enum class Cut : uint8_t { None, Fade, DoorCloseFade, SkyCut, DriftAway, DoorsHold, SoulLift };
const char* toString(Cut c);
struct DeathStep {
  std::string row;             // "" when the step is only a cut
  Cut cut = Cut::None;
  bool hideBody = false;       // body hidden during this step's fade
};
struct DeathPlan {
  std::vector<DeathStep> steps;
  bool showSupportCard = false;  // UI shows support resources (player-chosen end)
};
// inBed: the person is already in a bed (illness, old age). A first-step row
// that doesn't cover `stage` is dropped, leaving the cut alone (never an adult
// death clip on a child).
DeathPlan deathPlan(const Catalog& cat, DeathKind kind, Stage stage, bool inBed);

// ---- Coverage ------------------------------------------------------------------
struct Coverage {
  int rows = 0, p0 = 0;
  int byMethod[6] = {};          // indexed by Method
  int p0ByMethod[6] = {};
  int stageSlots = 0;            // sum over rows of stages covered
  int p0NeedsKeyframe = 0;       // P0 rows the studio must author itself
  std::vector<std::string> missingSource;     // rows with no sources.csv line
  std::vector<std::string> bandsWithoutPair;  // height_bands rows that are not paired/group
};
Coverage coverage(const Catalog& cat);

}  // namespace ihanim
