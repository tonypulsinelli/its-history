// Tests for the animation router. It's History, a game by Apoth/TP.
// Run: cmake -S Libs/Animation -B build/anim && cmake --build build/anim && ctest --test-dir build/anim
#include "ItsHistoryAnimation/AgeMotion.h"
#include "ItsHistoryAnimation/Catalog.h"
#include "ItsHistoryAnimation/Router.h"

#include <cstdio>
#include <cstring>
#include <limits>
#include <string>

using namespace ihanim;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond)                                                                \
  do {                                                                             \
    if (cond) ++g_pass;                                                            \
    else { ++g_fail; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
  } while (0)
#define CHECK_EQ(a, b)                                                                          \
  do {                                                                                          \
    std::string _a = (a), _b = (b);                                                             \
    if (_a == _b) ++g_pass;                                                                     \
    else { ++g_fail; std::printf("FAIL %s:%d  %s == %s ('%s' vs '%s')\n", __FILE__, __LINE__, #a, #b, _a.c_str(), _b.c_str()); } \
  } while (0)

static Catalog g_cat;

static Resolution go(const char* verb, Stage s, const char* mood = "neutral", bool cane = false) {
  Intent in;
  in.verb = verb;
  in.stage = s;
  in.mood = mood;
  in.hasCane = cane;
  return resolve(g_cat, in);
}

static void dataLoadsAndEveryRowHasASource() {
  CHECK(g_cat.rows().size() == 259);
  CHECK(g_cat.rowsWithoutSource().empty());
  for (const std::string& id : g_cat.rowsWithoutSource()) std::printf("  no source: %s\n", id.c_str());
  Coverage c = coverage(g_cat);
  CHECK(c.p0 == 117);
  CHECK(c.missingSource.empty());
  CHECK(c.bandsWithoutPair.empty());
  for (const std::string& id : c.bandsWithoutPair) std::printf("  bands on solo row: %s\n", id.c_str());
}

static void stagesAndAges() {
  CHECK(stageForAge(0) == Stage::Baby);
  CHECK(stageForAge(0.99) == Stage::Baby);
  CHECK(stageForAge(1) == Stage::Toddler);
  CHECK(stageForAge(12.9) == Stage::Child);
  CHECK(stageForAge(13) == Stage::Teen);
  CHECK(stageForAge(59.9) == Stage::Adult);
  CHECK(stageForAge(90) == Stage::Elder);
  for (int i = 0; i < kStageCount; ++i) {
    Stage s;
    CHECK(parseStage(toString(Stage(i)), s) && s == Stage(i));
  }
}

static void walksByStageMoodAndCane() {
  CHECK_EQ(go("loco_walk", Stage::Adult).row, "loco_walk");
  CHECK_EQ(go("loco_walk", Stage::Adult, "sad").row, "loco_walk_sad");
  CHECK_EQ(go("loco_walk", Stage::Elder).row, "loco_elder_walk");
  CHECK_EQ(go("loco_walk", Stage::Elder, "sad").row, "loco_walk_sad");       // sad walk covers elders
  CHECK_EQ(go("loco_walk", Stage::Elder, "sad", true).row, "loco_elder_shuffle_cane");  // cane wins
  CHECK_EQ(go("loco_walk", Stage::Toddler, "sad").row, "loco_toddle");        // mood via additive instead
  CHECK_EQ(go("loco_walk", Stage::Baby).row, "loco_crawl");
  Resolution r = go("loco_walk", Stage::Toddler, "sad");
  CHECK(r.exactStage);
  CHECK_EQ(r.bodyAdditive, "emote_body_mood_sad_add");
  CHECK_EQ(r.face, "emote_face_sad");
  CHECK_EQ(r.mmTag, "sad");
  // Tired has no tired walk for children: falls back to the plain walk.
  CHECK_EQ(go("loco_walk", Stage::Child, "tired").row, "loco_walk");
}

static void idlesAndAliases() {
  CHECK_EQ(go("idle_stand", Stage::Adult).row, "idle_stand_neutral");
  CHECK_EQ(go("idle_stand", Stage::Teen, "flirty").row, "idle_stand_flirty");
  CHECK_EQ(go("idle_stand", Stage::Child, "flirty").row, "idle_stand_neutral");  // flirty idle is teen+
  CHECK_EQ(go("idle_stand", Stage::Baby, "happy").row, "idle_baby_sit");
  CHECK_EQ(go("idle_stand", Stage::Elder, "neutral", true).row, "idle_elder_stand_cane");
  CHECK_EQ(go("needs_sleep", Stage::Baby).row, "needs_sleep_crib");
  CHECK_EQ(go("needs_sleep", Stage::Elder).row, "needs_sleep_bed_loop");
  CHECK_EQ(go("needs_eat", Stage::Toddler).row, "needs_eat_highchair");
  CHECK_EQ(go("life_uncanny_recognition", Stage::Toddler).row, "life_uncanny_recognition_child");
  CHECK_EQ(go("life_uncanny_recognition", Stage::Adult).row, "life_uncanny_recognition");
  CHECK(!go("no_such_verb", Stage::Adult).ok);
  CHECK(go("unknown mood test", Stage::Adult).ok == false);
  Resolution r = go("idle_stand", Stage::Adult, "giddy");
  CHECK(r.ok && r.row == "idle_stand_neutral" && r.why.find("unknown mood") != std::string::npos);
}

static void stageGapsUseNearestOlderStage() {
  // social_shove is child..adult: an elder uses the adult variant, flagged.
  Resolution r = go("social_shove", Stage::Elder);
  CHECK(r.ok && !r.exactStage && r.clipStage == Stage::Adult);
  // social_handshake is teen+: a child gets the teen clip on the child body band.
  r = go("social_greet_handshake", Stage::Child);
  CHECK(r.ok && !r.exactStage && r.clipStage == Stage::Teen);
  r = go("social_hug", Stage::Toddler);
  CHECK(r.exactStage);
}

static void minorsNeverBorrowAdultClips() {
  const char* adultOnly[] = {"social_intimate_fade_offscreen", "social_kiss_romantic", "social_propose",
                             "life_wedding_vows", "life_pregnancy_announce", "work_tavern_pour"};
  const Stage minors[] = {Stage::Baby, Stage::Toddler, Stage::Child, Stage::Teen};
  for (const char* id : adultOnly)
    for (Stage s : minors) {
      Resolution r = go(id, s);
      CHECK(!r.ok && r.row.empty() && r.why.find("refused") != std::string::npos);
    }
  // Romance rows never stretch to an unlisted stage, even downwards by one.
  CHECK(!go("social_flirt", Stage::Toddler).ok);
  CHECK(!go("social_flirt", Stage::Child).ok);
  CHECK(go("social_flirt", Stage::Teen).ok);
  CHECK(!go("social_slow_dance", Stage::Child).ok);
  // Everyday adult-ish rows still fall back for kids (handshake teen clip on a child).
  CHECK(go("social_greet_handshake", Stage::Child).ok);
  // A flirty mood on a child picks nothing romantic.
  Resolution r = go("idle_stand", Stage::Child, "flirty");
  CHECK(r.ok && r.face.empty() && r.row == "idle_stand_neutral");
}

static void heightBands() {
  CHECK(heightBandFor(Stage::Adult, 178, Stage::Adult, 170) == HeightBand::Same);
  CHECK(heightBandFor(Stage::Adult, 178, Stage::Child, 130) == HeightBand::AdultChild);
  CHECK(heightBandFor(Stage::Child, 130, Stage::Adult, 178) == HeightBand::AdultChild);  // order-free
  CHECK(heightBandFor(Stage::Adult, 178, Stage::Toddler, 90) == HeightBand::AdultToddler);
  CHECK(heightBandFor(Stage::Adult, 175, Stage::Elder, 165) == HeightBand::AdultElder);
  CHECK(heightBandFor(Stage::Elder, 165, Stage::Elder, 160) == HeightBand::Same);
  CHECK(heightBandFor(Stage::Teen, 200, Stage::Teen, 150) == HeightBand::AdultChild);   // very different heights
  CHECK(heightBandFor(Stage::Adult, 185, Stage::Adult, 160) == HeightBand::Same);        // tall and short adults
  CHECK(heightBandFor(Stage::Child, 135, Stage::Child, 120) == HeightBand::Same);
  CHECK(heightBandFor(Stage::Toddler, 85, Stage::Toddler, 80) == HeightBand::Same);
  CHECK(heightBandFor(Stage::Teen, 165, Stage::Child, 150) == HeightBand::AdultChild);
  // Equal heights: the younger stage counts as shorter, whichever side it is on.
  CHECK(heightBandFor(Stage::Teen, 150, Stage::Child, 150) == HeightBand::AdultChild);
  CHECK(heightBandFor(Stage::Child, 150, Stage::Teen, 150) == HeightBand::AdultChild);
  CHECK(heightBandFor(Stage::Adult, 100, Stage::Toddler, 100) == HeightBand::AdultToddler);
  CHECK(heightBandFor(Stage::Toddler, 100, Stage::Adult, 100) == HeightBand::AdultToddler);
  CHECK(heightBandFor(Stage::Elder, 165, Stage::Adult, 165) == heightBandFor(Stage::Adult, 165, Stage::Elder, 165));

  Intent in;
  in.verb = "social_hug"; in.stage = Stage::Adult; in.hasPartner = true;
  in.partnerStage = Stage::Toddler; in.heightCm = 175; in.partnerHeightCm = 88;
  Resolution r = resolve(g_cat, in);
  CHECK(r.band == HeightBand::AdultToddler && r.exactBand);
  in.verb = "social_greet_handshake";
  r = resolve(g_cat, in);  // handshake has no toddler band: same height, flagged
  CHECK(!r.exactBand && r.band == HeightBand::Same);
  in.verb = "life_first_steps"; in.stage = Stage::Toddler; in.heightCm = 85;
  in.partnerStage = Stage::Adult; in.partnerHeightCm = 172;
  r = resolve(g_cat, in);
  CHECK(r.band == HeightBand::AdultToddler && r.exactBand);
}

static void pairedMoodIsClamped() {
  Intent in;
  in.verb = "social_hug"; in.stage = Stage::Adult; in.mood = "happy"; in.moodIntensity = 1.0;
  in.hasPartner = true; in.partnerStage = Stage::Adult;
  Resolution r = resolve(g_cat, in);
  CHECK(r.additiveWeight <= 0.7 + 1e-9);
  in.verb = "idle_stand";
  r = resolve(g_cat, in);
  CHECK(r.additiveWeight > 0.99);
  // Face rows don't stack a second face or body additive.
  in.verb = "emote_face_grief";
  r = resolve(g_cat, in);
  CHECK(r.layer == Layer::Face && r.face.empty() && r.bodyAdditive.empty());
}

static Intent pairIntent(const char* verb, Stage a, double ha, Stage b, double hb, const char* mood = "neutral") {
  Intent in;
  in.verb = verb; in.stage = a; in.heightCm = ha; in.mood = mood;
  in.hasPartner = true; in.partnerStage = b; in.partnerHeightCm = hb;
  return in;
}

static void partnerRole() {
  CHECK_EQ(toString(Role::Initiator), "a");
  CHECK_EQ(toString(Role::Partner), "b");
  // Default is the initiator, on paired and solo rows alike.
  Intent in = pairIntent("social_hug", Stage::Adult, 175, Stage::Toddler, 88);
  CHECK(in.role == Role::Initiator);
  Resolution a = resolve(g_cat, in);
  CHECK(a.ok && a.role == Role::Initiator && a.sync == Sync::Paired);
  // The partner resolves the same row as role b, with the same height band.
  Intent pi = partnerIntent(in, a, "neutral", 0.5);
  CHECK(pi.role == Role::Partner && pi.stage == Stage::Toddler && pi.partnerStage == Stage::Adult);
  CHECK(pi.heightCm == 88 && pi.partnerHeightCm == 175);
  Resolution b = resolve(g_cat, pi);
  CHECK(b.ok && b.role == Role::Partner && b.row == a.row && b.sync == a.sync);
  CHECK(b.band == a.band && b.band == HeightBand::AdultToddler);
  CHECK(b.exactStage && b.clipStage == Stage::Toddler);
  // Group rows too.
  in = pairIntent("needs_play_cards", Stage::Adult, 175, Stage::Elder, 165);
  a = resolve(g_cat, in);
  b = resolve(g_cat, partnerIntent(in, a, "neutral", 0.5));
  CHECK(a.sync == Sync::Group && b.ok && b.role == Role::Partner && b.row == a.row);
  // A partner never swaps rows for its own mood: both halves come from one row.
  in = pairIntent("social_greet_handshake", Stage::Adult, 175, Stage::Adult, 170);
  a = resolve(g_cat, in);
  b = resolve(g_cat, partnerIntent(in, a, "sad", 1.0));
  CHECK(b.ok && b.row == a.row && b.role == Role::Partner && b.mmTag == "sad");
  CHECK(b.additiveWeight <= 0.7 + 1e-9);  // still clamped on a paired row
  // Partner on a solo row: no role b clip exists, so it resolves as the initiator would.
  Intent solo;
  solo.verb = "idle_stand"; solo.stage = Stage::Adult; solo.role = Role::Partner;
  Resolution s = resolve(g_cat, solo);
  CHECK(s.ok && s.role == Role::Initiator && s.row == "idle_stand_neutral");
  CHECK(s.why.find("partner role") != std::string::npos);
  // Partner on an unknown verb: nothing.
  solo.verb = "no_such_verb";
  CHECK(!resolve(g_cat, solo).ok);
}

static void partnerContentRules() {
  // An adult initiates a romance row with a minor partner: the partner side is refused.
  const char* romance[] = {"social_kiss_romantic", "social_propose_accept", "social_slow_dance", "social_intimate_fade_offscreen"};
  const Stage minors[] = {Stage::Baby, Stage::Toddler, Stage::Child, Stage::Teen};
  for (const char* id : romance)
    for (Stage m : minors) {
      Intent in = pairIntent(id, Stage::Adult, 175, m, 120);
      Resolution a = resolve(g_cat, in);
      Resolution b = resolve(g_cat, partnerIntent(in, a, "neutral", 0.5));
      if (std::strcmp(id, "social_slow_dance") == 0 && m == Stage::Teen) {
        CHECK(a.ok && a.role == Role::Initiator);  // slow dance lists teens
        CHECK(b.ok && b.role == Role::Partner);
        continue;
      }
      // The adult initiator is refused too: never a romance row toward a minor.
      CHECK(!a.ok && a.row.empty() && a.why.find("partner") != std::string::npos);
      CHECK(!b.ok && b.row.empty());
    }
  // Adult-only (non-romance) paired rows: a minor partner never borrows the adult clip.
  Intent in = pairIntent("work_clinic_checkup", Stage::Adult, 175, Stage::Child, 130);
  CHECK(!resolve(g_cat, in).ok);  // the adult side is refused as well
  Resolution b = resolve(g_cat, partnerIntent(in, resolve(g_cat, in), "neutral", 0.5));
  CHECK(!b.ok);
  // Positive: two adults play the romance row on both sides.
  for (const char* id : romance) {
    in = pairIntent(id, Stage::Adult, 175, Stage::YoungAdult, 168);
    Resolution ra = resolve(g_cat, in);
    Resolution rb = resolve(g_cat, partnerIntent(in, ra, "neutral", 0.5));
    CHECK(ra.ok && ra.role == Role::Initiator);
    CHECK(rb.ok && rb.role == Role::Partner && rb.row == ra.row);
  }
  // Both sides check the content rule directly too (an adult partner of a minor initiator).
  in = pairIntent("social_kiss_romantic", Stage::Adult, 175, Stage::Teen, 160);
  in.role = Role::Partner;
  CHECK(!resolve(g_cat, in).ok);
  // Everyday paired rows still stretch for a child partner (handshake teen clip), as role b.
  in = pairIntent("social_greet_handshake", Stage::Adult, 175, Stage::Child, 130);
  b = resolve(g_cat, partnerIntent(in, resolve(g_cat, in), "neutral", 0.5));
  CHECK(b.ok && b.role == Role::Partner && !b.exactStage && b.clipStage == Stage::Teen);
  // Refused initiator (a child asked for a romance row): the adult partner gets nothing either.
  in = pairIntent("social_kiss_romantic", Stage::Child, 130, Stage::Adult, 175);
  Resolution a = resolve(g_cat, in);
  CHECK(!a.ok);
  b = resolve(g_cat, partnerIntent(in, a, "neutral", 0.5));
  CHECK(!b.ok && b.row.empty());
  // Deterministic: same pair, same answer.
  in = pairIntent("social_hug", Stage::Elder, 160, Stage::Child, 125, "grief");
  Resolution x = resolve(g_cat, partnerIntent(in, resolve(g_cat, in), "grief", 0.9));
  Resolution y = resolve(g_cat, partnerIntent(in, resolve(g_cat, in), "grief", 0.9));
  CHECK(x.row == y.row && x.role == y.role && x.band == y.band && x.why == y.why && x.additiveWeight == y.additiveWeight);
}

static void gaits() {
  GaitChoice g = chooseGait(g_cat, Stage::Adult, 1.3, 1.0, "neutral", false);
  CHECK(g.gait == GaitKind::Walk && g.row == "loco_walk");
  g = chooseGait(g_cat, Stage::Adult, 2.5, 1.0, "neutral", false);
  CHECK(g.gait == GaitKind::Jog && g.row == "loco_jog");
  g = chooseGait(g_cat, Stage::Adult, 9.0, 1.0, "happy", false);
  CHECK(g.gait == GaitKind::Run && g.row == "loco_run" && g.cappedSpeed <= 3.8 + 1e-9);
  // Elders never jog or run; a cane caps them at the shuffle.
  g = chooseGait(g_cat, Stage::Elder, 3.0, 0.97, "neutral", false);
  CHECK(g.gait == GaitKind::Walk && g.row == "loco_elder_walk");
  g = chooseGait(g_cat, Stage::Elder, 3.0, 0.97, "neutral", true);
  CHECK(g.row == "loco_elder_shuffle_cane");
  // Toddlers toddle, babies crawl, whatever the sim asks.
  g = chooseGait(g_cat, Stage::Toddler, 3.0, 0.7, "happy", false);
  CHECK(g.gait == GaitKind::Toddle && g.row == "loco_toddle");
  g = chooseGait(g_cat, Stage::Baby, 1.0, 0.65, "neutral", false);
  CHECK(g.gait == GaitKind::Crawl && g.row == "loco_crawl");
  // Short legs: the same speed is a jog for a child and a walk for an adult.
  GaitChoice kid = chooseGait(g_cat, Stage::Child, 1.6, 0.75, "neutral", false);
  GaitChoice grown = chooseGait(g_cat, Stage::Adult, 1.6, 1.0, "neutral", false);
  CHECK(kid.gait == GaitKind::Jog && grown.gait == GaitKind::Walk);
  CHECK(kid.playRate >= 0.75 && kid.playRate <= 1.25);
}

static void gaitEdgeCases() {
  double nan = std::numeric_limits<double>::quiet_NaN();
  GaitChoice g = chooseGait(g_cat, Stage::Adult, nan, nan, "neutral", false);
  CHECK(g.cappedSpeed == g.cappedSpeed && g.playRate == g.playRate);
  CHECK(g.idle && g.row == "idle_stand_neutral");
  g = chooseGait(g_cat, Stage::Adult, 0.1, 1.0, "sad", false);
  CHECK(g.idle && g.row == "idle_stand_sad" && g.playRate == 1.0);
  g = chooseGait(g_cat, Stage::Elder, -3, 0.0, "neutral", true);
  CHECK(g.idle && g.row == "idle_elder_stand_cane");
  g = chooseGait(g_cat, Stage::Adult, 0.5, 1.0, "neutral", false);
  CHECK(!g.idle && g.gait == GaitKind::Walk);
}

static bool near(double a, double b) { return a - b < 1e-9 && b - a < 1e-9; }

// ANM-05: ihc::Motion (Characters studio) -> speed and gait. gait.csv: baby 0.35/0/0,
// toddler 0.7/0/0, adult 1.35/2.6/3.8, elder 1.05/0/0.
static void ageMotion() {
  // Baby under 0.75 y: walkSpeedScale 0 -> crawls at the baby row's walk_mps unscaled.
  AgeMotionIn baby;
  baby.walkSpeedScale = 0;
  baby.canRun = false;
  AgeGait a = desiredGait(g_cat, Stage::Baby, 0.4, baby, 1.8, false);
  CHECK(a.crawl && a.gait == GaitKind::Crawl && !a.idle);
  CHECK(near(a.desiredSpeed, 0.35) && near(a.topSpeed, 0.35) && !a.canJog && !a.canRun);
  a = desiredGait(g_cat, Stage::Baby, 0.4, baby, 0.0, false);
  CHECK(a.idle && a.crawl && a.desiredSpeed == 0);

  // 0.75..1 y: walkSpeedScale > 0 -> upright cruising at 0.35 x walkSpeedScale (no legScale).
  AgeMotionIn cruiser;
  cruiser.walkSpeedScale = 0.6;
  cruiser.strideScale = 0.5;
  cruiser.toddleWobble = 0.9;
  cruiser.canRun = false;
  a = desiredGait(g_cat, Stage::Baby, 0.42, cruiser, 1.8, false);
  CHECK(!a.crawl && a.gait == GaitKind::Toddle && near(a.desiredSpeed, 0.35 * 0.6));
  CHECK(near(a.toddleWobble, 0.9) && near(a.playRateScale, 1.4));  // 1/0.5 = 2, kept to 1.4
  cruiser.preferCrawl = true;  // crawl is still available to a cruiser
  a = desiredGait(g_cat, Stage::Baby, 0.42, cruiser, 1.8, false);
  CHECK(a.crawl && a.gait == GaitKind::Crawl && near(a.desiredSpeed, 0.35));

  // Toddler: walk_mps x legScale x walkSpeedScale, never jogs (gait.csv 0) even if canRun.
  AgeMotionIn toddler;
  toddler.walkSpeedScale = 0.8;
  toddler.strideScale = 0.8;
  toddler.bounce = 0.6;
  a = desiredGait(g_cat, Stage::Toddler, 0.5, toddler, 9.0, false);
  CHECK(a.gait == GaitKind::Toddle && !a.crawl && !a.canJog && !a.canRun);
  CHECK(near(a.desiredSpeed, 0.7 * 0.5 * 0.8) && near(a.playRateScale, 1.25) && near(a.bounce, 0.6));

  // Adult: natural walk, director's faster walk capped at their walk, jog and run allowed.
  AgeMotionIn adult;
  a = desiredGait(g_cat, Stage::Adult, 1.0, adult, -1, false);
  CHECK(a.gait == GaitKind::Walk && near(a.desiredSpeed, 1.35) && near(a.playRateScale, 1.0));
  a = desiredGait(g_cat, Stage::Adult, 1.0, adult, 1.8, false);
  CHECK(a.gait == GaitKind::Walk && near(a.desiredSpeed, 1.35));
  a = desiredGait(g_cat, Stage::Adult, 1.0, adult, 2.5, false);
  CHECK(a.gait == GaitKind::Jog && near(a.desiredSpeed, 2.5));
  a = desiredGait(g_cat, Stage::Adult, 1.0, adult, 9.0, false);
  CHECK(a.gait == GaitKind::Run && near(a.desiredSpeed, 3.8) && near(a.topSpeed, 3.8));
  a = desiredGait(g_cat, Stage::Adult, 1.0, adult, 0.5, false);
  CHECK(a.gait == GaitKind::Walk && near(a.desiredSpeed, 0.5));
  // canRun 0 on an adult (a frail 50-year-old): walk only.
  AgeMotionIn frail;
  frail.canRun = false;
  a = desiredGait(g_cat, Stage::Adult, 1.0, frail, 9.0, false);
  CHECK(a.gait == GaitKind::Walk && near(a.desiredSpeed, 1.35) && !a.canJog && !a.canRun);
  // A cane forbids jog/run too.
  a = desiredGait(g_cat, Stage::Adult, 1.0, adult, 9.0, true);
  CHECK(a.gait == GaitKind::Walk && !a.canRun);

  // Elder with canRun 0: slow walk, stoop = max(motion stoop, look posture).
  AgeMotionIn elder;
  elder.walkSpeedScale = 0.8;
  elder.stoop = 0.3;
  elder.posture = 0.55;
  elder.armSwing = 0.4;
  elder.canRun = false;
  a = desiredGait(g_cat, Stage::Elder, 0.97, elder, 9.0, false);
  CHECK(a.gait == GaitKind::Walk && near(a.desiredSpeed, 1.05 * 0.97 * 0.8) && !a.canRun);
  CHECK(near(a.stoop, 0.55) && near(a.armSwing, 0.4));
  elder.posture = 0.1;
  CHECK(near(desiredGait(g_cat, Stage::Elder, 0.97, elder, 9.0, false).stoop, 0.3));

  // gait.csv zero wins over canRun: an elder who could run still only walks.
  AgeMotionIn spry;
  spry.canRun = true;
  a = desiredGait(g_cat, Stage::Elder, 1.0, spry, 9.0, false);
  CHECK(a.gait == GaitKind::Walk && near(a.desiredSpeed, 1.05) && !a.canJog && !a.canRun);
  Gait noRun{1.35, 2.6, 0};  // a table with jog but no run
  a = desiredGait(noRun, Stage::Adult, 1.0, spry, 9.0, false);
  CHECK(a.gait == GaitKind::Jog && near(a.desiredSpeed, 2.6) && a.canJog && !a.canRun);

  // Garbage in: finite, sane out; same answer twice.
  double nan = std::numeric_limits<double>::quiet_NaN();
  AgeMotionIn bad;
  bad.walkSpeedScale = nan;
  bad.strideScale = nan;
  bad.stoop = 7;
  bad.posture = nan;
  a = desiredGait(g_cat, Stage::Adult, nan, bad, nan, false);
  CHECK(a.idle && a.desiredSpeed == 0 && !a.crawl && near(a.stoop, 1.0) && near(a.playRateScale, 1.0));
  AgeGait b = desiredGait(g_cat, Stage::Elder, 0.97, elder, 1.2, false);
  AgeGait c = desiredGait(g_cat, Stage::Elder, 0.97, elder, 1.2, false);
  CHECK(b.desiredSpeed == c.desiredSpeed && b.gait == c.gait && b.stoop == c.stoop);
}

static void interrupts() {
  CHECK(interruptFor(3, 3) == InterruptAction::Now);
  CHECK(interruptFor(3, 1) == InterruptAction::Now);
  CHECK(interruptFor(2, 1) == InterruptAction::AtBlendSafe);
  CHECK(interruptFor(2, 3) == InterruptAction::Queue);
  CHECK(interruptFor(1, 1) == InterruptAction::Queue);
}

static void tiers() {
  CHECK(tierFor(true, false, 500, 0) == Tier::Hero);
  CHECK(tierFor(false, false, 5, 1) == Tier::OffLot);
  CHECK(tierFor(false, true, 20, 0) == Tier::Near);
  CHECK(tierFor(false, true, 30, 0) == Tier::Mid);
  CHECK(tierFor(false, true, 30, 1) == Tier::Near);   // family stays smooth further out
  CHECK(tierFor(false, true, 100, 0) == Tier::Far);
  CHECK(updateHzFor(Tier::Mid) < updateHzFor(Tier::Near));
}

static void deathsAreTasteful() {
  const DeathKind kinds[] = {DeathKind::Illness, DeathKind::OldAge, DeathKind::Childbirth,
                             DeathKind::Accident, DeathKind::Killed, DeathKind::Suicide};
  for (DeathKind k : kinds) {
    for (int bed = 0; bed < 2; ++bed) {
      DeathPlan p = deathPlan(g_cat, k, Stage::Adult, bed != 0);
      CHECK(p.steps.size() >= 4);
      // The first step always ends in a cut and hides the body.
      CHECK(p.steps[0].cut != Cut::None && p.steps[0].hideBody);
      // Every row exists in the catalogue and is either a cutaway, a peaceful
      // passing, a soft collapse or the ghost: never anything else.
      bool ghostSeen = false, soul = false;
      for (const DeathStep& s : p.steps) {
        if (s.cut == Cut::SoulLift) soul = true;
        if (s.row.empty()) continue;
        const Row* r = g_cat.find(s.row);
        CHECK(r != nullptr);
        if (r) CHECK(r->category == "death" || r->id == "camera_moment_soul_lift");
        if (s.row == "death_ghost_rise") { ghostSeen = true; CHECK(s.hideBody); }
      }
      CHECK(ghostSeen && soul);
      CHECK(p.showSupportCard == (k == DeathKind::Suicide));
    }
  }
  // Children: no adult death clip is ever borrowed; the cut alone carries it.
  const DeathKind kidKinds[] = {DeathKind::Illness, DeathKind::Accident, DeathKind::Killed, DeathKind::Suicide};
  const Stage young[] = {Stage::Baby, Stage::Toddler, Stage::Child};
  for (DeathKind k : kidKinds)
    for (Stage s : young)
      for (int bed = 0; bed < 2; ++bed) {
        DeathPlan p = deathPlan(g_cat, k, s, bed != 0);
        CHECK(p.steps[0].cut != Cut::None && p.steps[0].hideBody);
        const Row* r = p.steps[0].row.empty() ? nullptr : g_cat.find(p.steps[0].row);
        CHECK(!r || r->covers(s));
      }
  // Violent and chosen deaths are cutaways only (keyframed, studio-authored, nothing retargeted).
  const DeathKind hard[] = {DeathKind::Accident, DeathKind::Killed, DeathKind::Suicide};
  for (DeathKind k : hard) {
    DeathPlan p = deathPlan(g_cat, k, Stage::Teen, false);
    const Row* r = g_cat.find(p.steps[0].row);
    CHECK(r && r->id.find("cutaway") != std::string::npos && r->method == Method::Keyframe && r->primary == "studio");
  }
  CHECK(deathPlan(g_cat, DeathKind::Suicide, Stage::Adult, false).steps[0].cut == Cut::DriftAway);
  CHECK(deathPlan(g_cat, DeathKind::Accident, Stage::Adult, false).steps[0].cut == Cut::SkyCut);
  CHECK(deathPlan(g_cat, DeathKind::Childbirth, Stage::Adult, false).steps[0].cut == Cut::DoorsHold);
}

static void intimacyIsOffScreen() {
  const Row* r = g_cat.find("social_intimate_fade_offscreen");
  CHECK(r && r->method == Method::Camera && r->primary == "studio");
  int intimate = 0;
  for (const Row& row : g_cat.rows())
    if (row.id.find("intimate") != std::string::npos) ++intimate;
  CHECK(intimate == 1);
  // Private needs are cutaways or authored in-house, never outside mocap.
  const char* priv[] = {"needs_toilet_door_close", "needs_potty_training", "needs_shower_curtain", "carry_baby_change_cutaway"};
  for (const char* id : priv) {
    const Row* p = g_cat.find(id);
    CHECK(p && p->primary == "studio" && p->fallback.empty());
  }
}

static void babiesAreNeverCaptured() {
  // Rows only babies/toddlers play are keyframed or camera/face; never mocap of children.
  for (const Row& r : g_cat.rows()) {
    StageMask young = StageMask(bit(Stage::Baby) | bit(Stage::Toddler));
    if ((r.stages & ~young) == 0 && r.method == Method::Retarget) {
      CHECK(r.primary != "cmu");  // CMU has child subjects; we don't use them
    }
  }
}

static void parserRejectsBadData() {
  Catalog c;
  std::string err;
  CHECK(!c.loadAnimations("nope\n", err) && !err.empty());
  CHECK(c.loadAnimations("id,category,name,stages,loop,priority,layer,sync,duration_s,notes\n"
                         "a_b,x,A,adult|elder,yes,P0,full_body,solo,1.0,notes, with, commas\n", err));
  CHECK(c.find("a_b") && c.find("a_b")->covers(Stage::Elder) && !c.find("a_b")->covers(Stage::Teen));
  CHECK(!c.loadAnimations("id,category,name,stages,loop,priority,layer,sync,duration_s,notes\n"
                          "a,x,A,grownup,yes,P0,full_body,solo,1.0,n\n", err));
  CHECK(err.find(":2:") != std::string::npos);
  CHECK(c.loadAnimations("\xEF\xBB\xBFid,category,name,stages,loop,priority,layer,sync,duration_s,notes\r\n\r\n"
                         "a_b,x,A,adult,yes,P0,full_body,solo,1.0,n\r\n", err));
  CHECK(c.loadSources("id,priority,method,primary,fallback,child_route,status,hint\n\na_b,P0,retarget,a,b,c,d,e\n", err));
  CHECK(!c.loadSources("id,priority,method,primary,fallback,child_route,status,hint\na_b,P0,retarget,a,b,c,d,e\n", err));  // second line for a_b
  CHECK(!c.loadGait("stage,walk_mps,jog_mps,run_mps\nadult,1.3,2.6,3.8\n", err) && err.find("no line for stage") != std::string::npos);
  CHECK(!c.loadSources("id,priority,method,primary,fallback,child_route,status,hint\nmissing,P0,retarget,a,b,c,d,e\n", err));
}

// QA fuzz findings (2026-12-16, main 50ba3c9).
static void qaFuzzFindings() {
  // S3: a catalog without moods must not crash resolve().
  Catalog bare;
  std::string err;
  CHECK(bare.loadAnimations("id,category,name,stages,loop,priority,layer,sync,duration_s,notes\n"
                            "loco_walk,x,Walk,adult,yes,P0,full_body,solo,1.0,n\n", err));
  Intent in;
  in.verb = "loco_walk";
  in.stage = Stage::Adult;
  in.mood = "happy";
  Resolution r = resolve(bare, in);
  CHECK(r.ok && r.row == "loco_walk" && r.bodyAdditive.empty());
  in.verb = "idle_stand";
  CHECK(!resolve(bare, in).ok);
  Catalog empty;
  CHECK(!resolve(empty, in).ok);
  // S4: inf / nan numbers are rejected by the parser.
  Catalog c;
  CHECK(!c.loadAnimations("id,category,name,stages,loop,priority,layer,sync,duration_s,notes\n"
                          "a,x,A,adult,yes,P0,full_body,solo,nan,n\n", err));
  CHECK(!c.loadAnimations("id,category,name,stages,loop,priority,layer,sync,duration_s,notes\n"
                          "b,x,B,adult,yes,P0,full_body,solo,inf,n\n", err));
  const char* gaitHead = "stage,walk_mps,jog_mps,run_mps\n";
  CHECK(!c.loadGait(std::string(gaitHead) + "adult,inf,2.6,3.8\n", err) && err.find("finite") != std::string::npos);
  CHECK(!c.loadGait(std::string(gaitHead) + "adult,1.3,nan,3.8\n", err));
  CHECK(!c.loadGait(std::string(gaitHead) + "adult,1.3,2.6,-1\n", err));
  // S4: a NaN mood intensity never gives a NaN additive weight.
  Intent m;
  m.verb = "social_hug";
  m.stage = Stage::Elder;
  m.mood = "grief";
  m.moodIntensity = std::numeric_limits<double>::quiet_NaN();
  Resolution g = resolve(g_cat, m);
  CHECK(g.additiveWeight == g.additiveWeight);
  CHECK(g.additiveWeight >= 0 && g.additiveWeight <= 1);
  // S4: height-band ties do not depend on argument order.
  for (int a = 0; a < int(Stage::Count); ++a)
    for (int b = 0; b < int(Stage::Count); ++b)
      for (double h : {50.0, 120.0, 170.0, std::numeric_limits<double>::quiet_NaN()})
        CHECK(heightBandFor(Stage(a), h, Stage(b), h) == heightBandFor(Stage(b), h, Stage(a), h));
}

static void deterministic() {
  // Same intent, same answer: a pure function of the data.
  Resolution a = go("social_hug", Stage::Elder, "grief");
  Resolution b = go("social_hug", Stage::Elder, "grief");
  CHECK(a.row == b.row && a.face == b.face && a.additiveWeight == b.additiveWeight && a.why == b.why);
}

int main() {
  std::string err;
  if (!g_cat.loadRepo(IHA_REPO_ROOT, err)) {
    std::printf("FAIL loading data: %s\n", err.c_str());
    return 1;
  }
  dataLoadsAndEveryRowHasASource();
  stagesAndAges();
  walksByStageMoodAndCane();
  idlesAndAliases();
  stageGapsUseNearestOlderStage();
  minorsNeverBorrowAdultClips();
  heightBands();
  pairedMoodIsClamped();
  partnerRole();
  partnerContentRules();
  gaits();
  gaitEdgeCases();
  ageMotion();
  interrupts();
  tiers();
  deathsAreTasteful();
  intimacyIsOffScreen();
  babiesAreNeverCaptured();
  parserRejectsBadData();
  qaFuzzFindings();
  deterministic();
  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail == 0 ? 0 : 1;
}
