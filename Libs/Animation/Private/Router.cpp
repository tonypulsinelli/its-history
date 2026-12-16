// Intent -> animation row. It's History, a game by Apoth/TP. Animation studio.
#include "ItsHistoryAnimation/Router.h"

#include <cstring>

namespace ihanim {

namespace {

// NaN-safe: a NaN input gives lo, never NaN.
double clamp(double v, double lo, double hi) { return !(v >= lo) ? lo : (v > hi ? hi : v); }

// Used when the catalog has no moods loaded at all (Catalog::loadMoods insists on
// 'neutral', but a catalog built without it must not crash resolve()).
const MoodEntry kBareNeutral{"neutral", "", "", "", "", ""};

int absi(int v) { return v < 0 ? -v : v; }

// Nearest stage the row covers; ties go to the older stage (an adult clip on a
// child body band reads better than a toddler clip on a teen).
Stage nearestCovered(const Row& r, Stage want) {
  int best = -1, bestD = 99;
  for (int i = 0; i < kStageCount; ++i) {
    if (!r.covers(Stage(i))) continue;
    int d = absi(i - int(want));
    if (d < bestD || (d == bestD && i > best)) { best = i; bestD = d; }
  }
  return best < 0 ? want : Stage(best);
}

void push(std::vector<std::string>& v, const std::string& s) {
  if (s.empty()) return;
  for (const std::string& e : v)
    if (e == s) return;
  v.push_back(s);
}

}  // namespace

HeightBand heightBandFor(Stage a, double heightA, Stage b, double heightB) {
  if (!(heightA == heightA)) heightA = 0;  // NaN: unknown height, stage decides
  if (!(heightB == heightB)) heightB = 0;
  // Equal heights: the younger stage is the shorter one, so the answer does not
  // depend on argument order.
  bool aTaller = heightA > heightB || (heightA == heightB && a >= b);
  Stage shortS = aTaller ? b : a, tallS = aTaller ? a : b;
  double tall = aTaller ? heightA : heightB, shortH = aTaller ? heightB : heightA;
  double ratio = shortH > 1 ? tall / shortH : 99.0;
  // Stage first: a toddler or child with anyone older needs the bend/kneel variant.
  if (shortS <= Stage::Toddler && tallS > Stage::Toddler) return HeightBand::AdultToddler;
  if (shortS == Stage::Child && tallS >= Stage::Teen) return HeightBand::AdultChild;
  // Then very different heights at any age.
  if (ratio >= 1.6) return HeightBand::AdultToddler;
  if (ratio >= 1.3) return HeightBand::AdultChild;
  if ((a == Stage::Elder) != (b == Stage::Elder)) return HeightBand::AdultElder;
  return HeightBand::Same;
}

static bool isRomance(const Row& r) {
  static const char* const kRomance[] = {"social_flirt", "social_kiss_romantic", "social_intimate", "social_propose",
                                         "social_slow_dance", "social_bond_lean", "life_wedding", "life_pregnancy",
                                         "emote_face_smitten", "idle_stand_flirty", "camera_moment_wedding"};
  for (const char* p : kRomance)
    if (r.id.compare(0, std::strlen(p), p) == 0) return true;
  return false;
}

// Content rule for one person's stage: a minor never borrows an adult-only clip,
// and romance rows never stretch to a stage they don't list.
static bool allowedFor(const Row& r, Stage s) {
  if (r.covers(s)) return true;
  Stage clip = nearestCovered(r, s);
  return !((s <= Stage::Teen && clip >= Stage::YoungAdult) || isRomance(r));
}

const char* toString(Role r) { return r == Role::Partner ? "b" : "a"; }

Intent partnerIntent(const Intent& initiator, const Resolution& initiatorRes, const std::string& partnerMood,
                     double partnerMoodIntensity) {
  Intent p;
  // A pair refused for the initiator is refused for both: empty verb resolves to nothing.
  p.verb = initiatorRes.ok ? initiatorRes.row : std::string();
  p.stage = initiator.partnerStage;
  p.mood = partnerMood;
  p.moodIntensity = partnerMoodIntensity;
  p.hasPartner = true;
  p.partnerStage = initiator.stage;
  p.heightCm = initiator.partnerHeightCm;
  p.partnerHeightCm = initiator.heightCm;
  p.role = Role::Partner;
  return p;
}

Resolution resolve(const Catalog& cat, const Intent& in) {
  Resolution r;
  const MoodEntry* mood = cat.mood(in.mood);
  if (!mood) { mood = cat.mood("neutral"); r.why += "unknown mood '" + in.mood + "' -> neutral; "; }
  if (!mood) { mood = &kBareNeutral; r.why += "catalog has no neutral mood; "; }

  // The partner plays exactly the initiator's row: no mood, alias or cane swap,
  // or the two halves of the pair would come from different rows.
  const Row* exact = in.role == Role::Partner ? cat.find(in.verb) : nullptr;
  const bool partnerSide = exact && exact->sync != Sync::Solo;

  // Candidate rows, best first.
  std::vector<std::string> cands;
  if (partnerSide) {
    push(cands, in.verb);
  } else {
    if (in.role == Role::Partner) r.why += "partner role on a solo or unknown row -> initiator; ";
    if (in.hasCane)
      for (const Alias& a : cat.aliases())
        if (a.verb == in.verb && a.stage == in.stage && a.needsCane) push(cands, a.row);
    std::string moodSuffix = in.verb == "loco_walk" ? mood->walkSuffix
                           : in.verb == "idle_stand" ? mood->idleSuffix
                           : (mood->mood == "neutral" ? std::string() : mood->mood);
    if (!moodSuffix.empty()) push(cands, in.verb + "_" + moodSuffix);
    for (const Alias& a : cat.aliases())
      if (a.verb == in.verb && a.stage == in.stage && !a.needsCane) push(cands, a.row);
    push(cands, in.verb);
    push(cands, in.verb + "_neutral");
  }

  const Row* pick = nullptr;
  for (const std::string& c : cands) {
    const Row* row = cat.find(c);
    if (row && row->covers(in.stage)) { pick = row; break; }
  }
  if (!pick) {
    for (const std::string& c : cands)
      if ((pick = cat.find(c)) != nullptr) break;
  }
  if (!pick) { r.why += "no row for verb '" + in.verb + "'"; return r; }

  r.exactStage = pick->covers(in.stage);
  r.clipStage = r.exactStage ? in.stage : nearestCovered(*pick, in.stage);
  // Content rule, for this person's stage and, with a partner, for the partner's:
  // nobody plays a romance or adult-only row toward someone it isn't for.
  if (!allowedFor(*pick, in.stage)) {
    r.why += std::string("refused: ") + pick->id + " is not for " + toString(in.stage);
    return r;
  }
  if (in.hasPartner && !allowedFor(*pick, in.partnerStage)) {
    r.why += std::string("refused: ") + pick->id + " is not for a " + toString(in.partnerStage) + " partner";
    return r;
  }
  r.ok = true;
  r.row = pick->id;
  if (!r.exactStage) r.why += std::string("stage gap: ") + toString(in.stage) + " uses " + toString(r.clipStage) + "; ";
  r.layer = pick->layer;
  r.sync = pick->sync;
  r.role = partnerSide ? Role::Partner : Role::Initiator;
  r.timeoutS = pick->durationS * 1.5;

  if (pick->sync != Sync::Solo && in.hasPartner) {
    HeightBand want = heightBandFor(in.stage, in.heightCm, in.partnerStage, in.partnerHeightCm);
    if (pick->bands & bandBit(want)) {
      r.band = want;
    } else {
      r.exactBand = false;
      r.band = HeightBand::Same;
      if (!(pick->bands & bandBit(HeightBand::Same)))
        for (int b = 0; b < int(HeightBand::Count); ++b)
          if (pick->bands & bandBit(HeightBand(b))) { r.band = HeightBand(b); break; }
      r.why += std::string("band gap: wants ") + toString(want) + " uses " + toString(r.band) + "; ";
    }
  }

  r.mmTag = mood->mmTag;
  if (pick->layer != Layer::Face) {
    const Row* add = mood->bodyAdditive.empty() ? nullptr : cat.find(mood->bodyAdditive);
    if (add && add->covers(in.stage)) {
      r.bodyAdditive = add->id;
      r.additiveWeight = clamp(in.moodIntensity, 0.0, 1.0);
      if (pick->sync != Sync::Solo && r.additiveWeight > 0.7) r.additiveWeight = 0.7;
    }
    if (!mood->face.empty()) {
      const Row* face = cat.find(mood->face);
      if (face && face->covers(in.stage)) r.face = face->id;
    }
  }
  return r;
}

const char* toString(GaitKind g) {
  switch (g) {
    case GaitKind::Crawl: return "crawl";
    case GaitKind::Toddle: return "toddle";
    case GaitKind::Walk: return "walk";
    case GaitKind::Jog: return "jog";
    case GaitKind::Run: return "run";
  }
  return "?";
}

GaitChoice chooseGait(const Catalog& cat, Stage stage, double desiredSpeed, double legScale,
                      const std::string& mood, bool hasCane) {
  GaitChoice out;
  if (!(legScale == legScale)) legScale = 1.0;        // NaN
  if (!(desiredSpeed == desiredSpeed)) desiredSpeed = 0;
  legScale = clamp(legScale, 0.3, 1.3);
  const Gait& g = cat.gait(stage);
  double walk = g.walk * legScale, jog = g.jog * legScale, run = g.run * legScale;
  if (hasCane) { jog = 0; run = 0; }
  double top = run > 0 ? run : (jog > 0 ? jog : walk);
  double speed = clamp(desiredSpeed, 0.0, top);
  if (speed < kIdleSpeed) {  // too slow to step without sliding: stand
    Intent idle;
    idle.verb = "idle_stand";
    idle.stage = stage;
    idle.mood = mood;
    idle.hasCane = hasCane;
    out.idle = true;
    out.row = resolve(cat, idle).row;
    out.cappedSpeed = 0;
    out.playRate = 1.0;
    return out;
  }
  double authored = walk;
  std::string verb = "loco_walk";
  out.gait = stage == Stage::Baby ? GaitKind::Crawl : stage == Stage::Toddler ? GaitKind::Toddle : GaitKind::Walk;
  if (run > 0 && speed >= 0.5 * (jog + run)) { out.gait = GaitKind::Run; authored = run; verb = "loco_run"; }
  else if (jog > 0 && speed >= 0.5 * (walk + jog)) { out.gait = GaitKind::Jog; authored = jog; verb = "loco_jog"; }
  Intent in;
  in.verb = verb;
  in.stage = stage;
  in.mood = out.gait == GaitKind::Walk || out.gait == GaitKind::Crawl || out.gait == GaitKind::Toddle ? mood : "neutral";
  in.hasCane = hasCane;
  Resolution res = resolve(cat, in);
  out.row = res.row;
  out.cappedSpeed = speed;
  out.playRate = authored > 0 ? clamp(speed / authored, 0.75, 1.25) : 1.0;
  return out;
}

InterruptAction interruptFor(int newUrgency, int currentUrgency) {
  if (newUrgency >= 3) return InterruptAction::Now;
  if (newUrgency < currentUrgency || newUrgency <= 1) return InterruptAction::Queue;
  return InterruptAction::AtBlendSafe;
}

const char* toString(Tier t) {
  switch (t) {
    case Tier::Hero: return "hero";
    case Tier::Near: return "near";
    case Tier::Mid: return "mid";
    case Tier::Far: return "far";
    case Tier::OffLot: return "off_lot";
  }
  return "?";
}

Tier tierFor(bool isPlayerOrPartner, bool visible, double distanceM, double relationship) {
  if (isPlayerOrPartner) return Tier::Hero;
  if (!visible) return Tier::OffLot;
  double stretch = 1.0 + 0.5 * clamp(relationship, 0.0, 1.0);
  if (distanceM <= 25.0 * stretch) return Tier::Near;
  if (distanceM <= 60.0 * stretch) return Tier::Mid;
  return Tier::Far;
}

double updateHzFor(Tier t) {
  switch (t) {
    case Tier::Hero: return 60;
    case Tier::Near: return 30;
    case Tier::Mid: return 15;
    case Tier::Far: return 10;
    case Tier::OffLot: return 0;
  }
  return 0;
}

const char* toString(Cut c) {
  switch (c) {
    case Cut::None: return "none";
    case Cut::Fade: return "fade";
    case Cut::DoorCloseFade: return "door_close_fade";
    case Cut::SkyCut: return "sky_cut";
    case Cut::DriftAway: return "drift_away";
    case Cut::DoorsHold: return "doors_hold";
    case Cut::SoulLift: return "soul_lift";
  }
  return "?";
}

DeathPlan deathPlan(const Catalog& cat, DeathKind kind, Stage stage, bool inBed) {
  DeathPlan p;
  DeathStep first;
  first.hideBody = true;
  switch (kind) {
    case DeathKind::OldAge:
      first.row = inBed ? "death_old_age_bed" : "death_old_age_chair";
      first.cut = Cut::Fade;
      break;
    case DeathKind::Illness:
      first.row = inBed ? "death_illness_bed_final" : "death_illness_collapse_soft";
      first.cut = Cut::Fade;
      break;
    case DeathKind::Childbirth:
      first.cut = Cut::DoorsHold;
      break;
    case DeathKind::Accident:
      first.row = "death_accident_cutaway";
      first.cut = Cut::SkyCut;
      break;
    case DeathKind::Killed:
      first.row = "death_by_person_cutaway";
      first.cut = Cut::SkyCut;
      break;
    case DeathKind::Suicide:
      first.row = "death_choice_cutaway";
      first.cut = Cut::DriftAway;
      p.showSupportCard = true;
      break;
  }
  // No clip for this age (a child's illness or accident): the cut alone carries it.
  const Row* r = first.row.empty() ? nullptr : cat.find(first.row);
  if (!r || !r->covers(stage)) first.row.clear();
  p.steps.push_back(first);
  // Shot order follows ANIMATION.md section 15: the camera's soul lift follows
  // the ghost up; the ghost dissolves into the whiteout at its top.
  p.steps.push_back({"death_ghost_rise", Cut::None, true});
  p.steps.push_back({"camera_moment_soul_lift", Cut::SoulLift, true});
  p.steps.push_back({"death_ghost_dissolve", Cut::None, true});
  return p;
}

Coverage coverage(const Catalog& cat) {
  Coverage c;
  for (const Row& r : cat.rows()) {
    ++c.rows;
    int m = int(r.method);
    ++c.byMethod[m];
    if (r.priority == 0) {
      ++c.p0;
      ++c.p0ByMethod[m];
      if (r.method == Method::Keyframe) ++c.p0NeedsKeyframe;
    }
    for (int s = 0; s < kStageCount; ++s)
      if (r.covers(Stage(s))) ++c.stageSlots;
    if (r.method == Method::Unknown) c.missingSource.push_back(r.id);
    if (r.bands != bandBit(HeightBand::Same) && r.sync == Sync::Solo) c.bandsWithoutPair.push_back(r.id);
  }
  return c;
}

}  // namespace ihanim
