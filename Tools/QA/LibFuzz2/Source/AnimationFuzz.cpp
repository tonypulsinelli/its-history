// Libs/Animation driver: intent routing, gaits, height bands, crowd tiers,
// interrupts, death plans and the catalogue CSVs, fed edge inputs
// (It's History, a game by Apoth/TP).
#include "Common.h"

#include "ItsHistoryAnimation/Catalog.h"
#include "ItsHistoryAnimation/Router.h"

#include <cstring>
#include <limits>

namespace qa {

using namespace ihanim;

namespace {

bool finite(double v) { return v - v == 0.0; }

const char* const kRomance[] = {"social_flirt", "social_kiss_romantic", "social_intimate", "social_propose",
                                "social_slow_dance", "social_bond_lean", "life_wedding", "life_pregnancy",
                                "emote_face_smitten", "idle_stand_flirty", "camera_moment_wedding"};
bool romance(const std::string& id) {
  for (const char* p : kRomance)
    if (id.compare(0, std::strlen(p), p) == 0) return true;
  return false;
}

std::string intentRepro(const Intent& in) {
  return "resolve(repo catalog, {verb \"" + in.verb + "\", stage " + toString(in.stage) + ", mood \"" + in.mood + "\", intensity " +
         fmt(in.moodIntensity) + ", cane " + std::to_string(in.hasCane) + ", partner " + std::to_string(in.hasPartner) + " " +
         toString(in.partnerStage) + ", heights " + fmt(in.heightCm) + "/" + fmt(in.partnerHeightCm) + "})";
}

void resolveChecks(Report& r, Mix& m, int scale, const Catalog& cat) {
  std::vector<std::string> verbs;
  for (const Row& row : cat.rows()) verbs.push_back(row.id);
  for (const Alias& a : cat.aliases()) verbs.push_back(a.verb);
  const char* const extra[] = {"loco_walk", "loco_jog", "loco_run", "idle_stand", "needs_sleep", "", "social_kiss",
                               "x", "social_hug_neutral", "death"};
  for (const char* e : extra) verbs.push_back(e);
  const char* const moods[] = {"neutral", "happy", "sad", "angry", "grieving", "tired", "elated", "", "HAPPY", "zzz"};
  const int n = 30000 * scale;
  for (int i = 0; i < n; ++i) {
    Intent in;
    in.verb = m.chance(0.97) ? verbs[size_t(m.next() % verbs.size())] : m.randomString(10);
    in.stage = Stage(m.range(0, kStageCount - 1));
    in.mood = moods[m.next() % 10];
    in.moodIntensity = m.edgeDouble(0.0, 1.0);
    in.hasCane = m.chance(0.2);
    in.hasPartner = m.chance(0.5);
    in.partnerStage = Stage(m.range(0, kStageCount - 1));
    in.heightCm = m.edgeDouble(40.0, 200.0);
    in.partnerHeightCm = m.edgeDouble(40.0, 200.0);
    const Resolution a = resolve(cat, in);
    const std::string rp = intentRepro(in);
    const Resolution b = resolve(cat, in);
    r.check(a.ok == b.ok && a.row == b.row && a.band == b.band &&
                (a.additiveWeight == b.additiveWeight || (a.additiveWeight != a.additiveWeight && b.additiveWeight != b.additiveWeight)),
            "resolve deterministic", rp);
    const char* nanKnown = in.moodIntensity == in.moodIntensity ? nullptr : "ANM-Q4 a NaN mood intensity comes back as a NaN additive weight";
    if (!a.ok) {
      r.check(a.row.empty(), "a refusal names no row", rp);
      continue;
    }
    const Row* row = cat.find(a.row);
    r.check(row != nullptr, "resolved row exists", rp);
    if (!row) continue;
    r.check(row->covers(a.clipStage), "the clip stage is one the row covers", rp);
    if (a.exactStage) r.check(a.clipStage == in.stage, "exact stage means the intent's stage", rp);
    // Content rule: a minor never gets an adult-only or romance clip.
    if (in.stage <= Stage::Teen) r.check(a.clipStage <= Stage::Teen || row->covers(in.stage), "no adult-only clip for a minor", rp);
    if (romance(row->id)) r.check(row->covers(in.stage), "romance rows never stretch to a stage they don't list", rp);
    r.check(a.additiveWeight >= 0.0 && a.additiveWeight <= 1.0, "additive weight 0..1 (" + fmt(a.additiveWeight) + ")", rp, nanKnown);
    if (a.sync != Sync::Solo) r.check(a.additiveWeight <= 0.7, "paired/group additive capped at 0.7", rp, nanKnown);
    if (!a.bodyAdditive.empty()) {
      const Row* add = cat.find(a.bodyAdditive);
      r.check(add && add->covers(in.stage), "the mood additive covers the stage", rp);
    }
    if (!a.face.empty()) {
      const Row* f = cat.find(a.face);
      r.check(f && f->covers(in.stage), "the face row covers the stage", rp);
    }
    r.check(int(a.band) < int(HeightBand::Count), "band in range", rp);
    r.check(a.timeoutS > 0.0 && finite(a.timeoutS), "timeout positive", rp);
  }
  // A pair's two sides must agree on the variant: heightBandFor(a,b) == heightBandFor(b,a).
  for (int i = 0; i < 20000 * scale; ++i) {
    const Stage sa = Stage(m.range(0, kStageCount - 1)), sb = Stage(m.range(0, kStageCount - 1));
    double ha = m.uniform(50.0, 200.0), hb = m.uniform(50.0, 200.0);
    if (m.chance(0.3)) hb = ha; // same height (or both left at the Intent default of 175)
    const HeightBand x = heightBandFor(sa, ha, sb, hb), y = heightBandFor(sb, hb, sa, ha);
    r.check(x == y, std::string("the two sides of a pair pick different height bands: ") + toString(x) + " vs " + toString(y),
            std::string("heightBandFor(") + toString(sa) + ", " + fmt(ha) + ", " + toString(sb) + ", " + fmt(hb) + ") vs swapped",
            ha == hb ? "ANM-Q1 heightBandFor is not symmetric at equal heights (a child and an adult of the same height)" : nullptr);
  }
}

void gaitChecks(Report& r, Mix& m, int scale, const Catalog& cat) {
  const char* const moods[] = {"neutral", "happy", "sad", "zzz", ""};
  for (int i = 0; i < 30000 * scale; ++i) {
    const Stage st = Stage(m.range(0, kStageCount - 1));
    const double speed = m.edgeDouble(-1.0, 12.0);
    const double leg = m.edgeDouble(0.2, 1.5);
    const bool cane = m.chance(0.2);
    const char* mood = moods[m.next() % 5];
    const GaitChoice g = chooseGait(cat, st, speed, leg, mood, cane);
    const std::string rp = std::string("chooseGait(") + toString(st) + ", " + fmt(speed) + ", " + fmt(leg) + ", \"" + mood + "\", cane " +
                           std::to_string(cane) + ")";
    r.check(g.cappedSpeed >= 0.0 && finite(g.cappedSpeed), "capped speed finite and >= 0 (" + fmt(g.cappedSpeed) + ")", rp);
    r.check(g.playRate >= 0.75 && g.playRate <= 1.25, "play rate 0.75..1.25 (" + fmt(g.playRate) + ")", rp);
    if (!g.idle) {
      r.check(g.cappedSpeed >= kIdleSpeed, "a moving gait is at least the idle speed", rp);
      if (cane) r.check(g.gait != GaitKind::Jog && g.gait != GaitKind::Run, "a cane never jogs or runs", rp);
      if (st == Stage::Elder) r.check(g.gait != GaitKind::Run, "elders never run", rp);
      if (st == Stage::Toddler || st == Stage::Baby) r.check(g.gait != GaitKind::Jog && g.gait != GaitKind::Run, "toddlers never jog", rp);
      r.check(!g.row.empty(), "a moving gait has a row", rp);
    }
    const GaitChoice g2 = chooseGait(cat, st, speed, leg, mood, cane);
    r.check(g.row == g2.row && g.playRate == g2.playRate, "chooseGait deterministic", rp);
  }
  // Speed decides the gait in order: faster never gives a slower gait.
  for (int s = 0; s < kStageCount; ++s) {
    int last = -1;
    for (double v = 0.0; v <= 10.0; v += 0.05) {
      const GaitChoice g = chooseGait(cat, Stage(s), v, 1.0, "neutral", false);
      const int k = g.idle ? -1 : int(g.gait == GaitKind::Crawl || g.gait == GaitKind::Toddle ? GaitKind::Walk : g.gait);
      r.check(k >= last, "gait never slows as speed rises", std::string("chooseGait(") + toString(Stage(s)) + ", " + fmt(v) + ")");
      last = k;
    }
  }
}

void miscChecks(Report& r, Mix& m, int scale, const Catalog& cat) {
  for (int nu = -2; nu <= 5; ++nu)
    for (int cu = -2; cu <= 5; ++cu) {
      const InterruptAction a = interruptFor(nu, cu);
      const std::string rp = "interruptFor(" + std::to_string(nu) + ", " + std::to_string(cu) + ")";
      if (nu >= 3) r.check(a == InterruptAction::Now, "urgency 3 cancels now", rp);
      else if (nu < cu) r.check(a == InterruptAction::Queue, "less urgent always queues (a chat never cuts a death beat)", rp);
    }
  for (int i = 0; i < 20000 * scale; ++i) {
    const bool vis = m.chance(0.8);
    const double d = m.edgeDouble(0.0, 200.0), rel = m.edgeDouble(0.0, 1.0);
    const Tier t = tierFor(false, vis, d, rel);
    const std::string rp = "tierFor(false, " + std::to_string(vis) + ", " + fmt(d) + ", " + fmt(rel) + ")";
    if (!vis) r.check(t == Tier::OffLot, "invisible is off-lot", rp);
    r.check(tierFor(true, vis, d, rel) == Tier::Hero, "the player is always Hero", rp);
    if (vis && d == d) {
      const Tier further = tierFor(false, true, d + 10.0, rel);
      r.check(int(further) >= int(t), "further never gets a nearer tier", rp);
    }
    r.check(updateHzFor(t) >= 0.0, "update rate >= 0", rp);
  }
  const DeathKind kinds[] = {DeathKind::Illness, DeathKind::OldAge, DeathKind::Childbirth, DeathKind::Accident,
                             DeathKind::Killed, DeathKind::Suicide};
  for (DeathKind k : kinds)
    for (int s = 0; s < kStageCount; ++s)
      for (int bed = 0; bed < 2; ++bed) {
        const DeathPlan p = deathPlan(cat, k, Stage(s), bed != 0);
        const std::string rp = "deathPlan(kind " + std::to_string(int(k)) + ", " + toString(Stage(s)) + ", inBed " + std::to_string(bed) + ")";
        r.check(!p.steps.empty() && p.steps[0].cut != Cut::None, "a death always opens with a cut", rp);
        r.check(p.showSupportCard == (k == DeathKind::Suicide), "support card exactly for a chosen end", rp);
        for (const DeathStep& st : p.steps) {
          if (st.row.empty()) continue;
          const Row* row = cat.find(st.row);
          r.check(row != nullptr, "death step row '" + st.row + "' is in the catalogue", rp);
          if (row) r.check(row->covers(Stage(s)), "death step row '" + st.row + "' covers the stage", rp);
        }
      }
  const Coverage c = coverage(cat);
  r.check(c.rows == int(cat.rows().size()) && c.missingSource.empty(), "every row has a source", "coverage(repo catalog)");
  r.check(cat.rowsWithoutSource().empty(), "rowsWithoutSource is empty", "Catalog::rowsWithoutSource");
  for (int i = -5; i <= 130; ++i) {
    const Stage s = stageForAge(double(i));
    r.check(int(s) < kStageCount, "stageForAge in range", "stageForAge(" + std::to_string(i) + ")");
    if (i > -5) r.check(int(stageForAge(double(i))) >= int(stageForAge(double(i - 1))), "stage never goes back with age", "stageForAge");
  }
  (void)stageForAge(std::numeric_limits<double>::quiet_NaN());
}

void csvChecks(Report& r, Mix& m, int scale) {
  const std::string root = QA_REPO_DIR;
  const char* const paths[] = {"/Data/Characters/animations.csv", "/Data/Animation/sources.csv", "/Data/Animation/verb_alias.csv",
                               "/Data/Animation/mood_map.csv", "/Data/Animation/height_bands.csv", "/Data/Animation/gait.csv"};
  std::string text[6];
  for (int k = 0; k < 6; ++k) r.check(loadFile(root + paths[k], text[k]), std::string("read ") + paths[k], paths[k]);
  std::string err;
  for (int i = 0; i < 120 * scale; ++i) {
    Catalog c;
    const int bad = m.range(0, 5);
    bool ok = true;
    ok = ok && c.loadAnimations(bad == 0 ? m.mutate(text[0]) : text[0], err);
    ok = ok && c.loadSources(bad == 1 ? m.mutate(text[1]) : text[1], err);
    ok = ok && c.loadAliases(bad == 2 ? m.mutate(text[2]) : text[2], err);
    ok = ok && c.loadMoods(bad == 3 ? m.mutate(text[3]) : text[3], err);
    ok = ok && c.loadHeightBands(bad == 4 ? m.mutate(text[4]) : text[4], err);
    ok = ok && c.loadGait(bad == 5 ? m.mutate(text[5]) : text[5], err);
    if (!ok) continue;
    // A catalogue that loaded must route anything without crashing.
    Intent in;
    in.verb = "loco_walk";
    in.mood = "zzz";
    (void)resolve(c, in);
    (void)chooseGait(c, Stage::Adult, 1.4, 1.0, "neutral", false);
  }
  // One file missing or broken: the router then has no 'neutral' mood.
  // resolve() must not crash on it.
  {
    const Catalog empty;
    const ProbeResult pr = probe([empty] {
      Intent in;
      in.verb = "idle_stand";
      (void)resolve(empty, in);
    }, 3000);
    r.check(pr == ProbeResult::Ok || pr == ProbeResult::Skipped, std::string("resolve() on a catalogue without moods ") + toString(pr),
            "Catalog empty; resolve(empty, Intent{verb \"idle_stand\"})", "ANM-Q2 resolve() dereferences a null neutral mood");
    Catalog partial;
    std::string e;
    partial.loadAnimations(text[0], e);
    // Fails (no 'neutral') but keeps 'happy', as the header says rows already parsed are kept.
    partial.loadMoods("mood,mm_tag,body_additive,face,walk_suffix,idle_suffix\nhappy,happy,,,happy,happy\n", e);
    const Catalog p2 = partial;
    const ProbeResult pr2 = probe([p2] {
      Intent in;
      in.verb = "idle_stand";
      in.mood = "sad";
      (void)resolve(p2, in);
    }, 3000);
    r.check(pr2 == ProbeResult::Ok || pr2 == ProbeResult::Skipped,
            std::string("resolve() after loadMoods() failed for want of 'neutral' ") + toString(pr2),
            "loadAnimations(repo); loadMoods(\"...\\nhappy,happy,,,happy,happy\\n\") == false; resolve({idle_stand, mood \"sad\"})",
            "ANM-Q2 resolve() dereferences a null neutral mood");
  }
  {
    // gait.csv numbers go through strtod, which reads "inf" and "nan".
    Catalog c;
    std::string e;
    c.loadAnimations(text[0], e);
    const bool ok = c.loadGait("stage,walk_mps,jog_mps,run_mps\nbaby,inf,0,0\ntoddler,1,0,0\nchild,1,2,3\nteen,1,2,3\n"
                               "young_adult,1,2,3\nadult,1,2,3\nelder,1,nan,0\n", e);
    r.check(!ok, "gait.csv refuses inf/nan speeds", "Catalog::loadGait(\"...baby,inf,0,0...elder,1,nan,0\")",
            "ANM-Q3 the CSV loaders read numbers with strtod (accepts inf/nan, locale-dependent)");
  }
}

} // namespace

int runAnimation(uint64_t seed, int scale) {
  Report r("animation");
  Mix m(seed ^ 0xA54FF53A5F1D36F1ull);
  Catalog cat;
  std::string err;
  if (const bool qaOk = (cat.loadRepo(QA_REPO_DIR, err)); true) r.check(qaOk, "repo catalogue loads: " + err, "Catalog::loadRepo(repo)");
  if (cat.rows().empty()) {
    r.summary();
    return r.fails() + 1;
  }
  resolveChecks(r, m, scale, cat);
  gaitChecks(r, m, scale, cat);
  miscChecks(r, m, scale, cat);
  csvChecks(r, m, scale);
  r.summary();
  return r.fails();
}

} // namespace qa
