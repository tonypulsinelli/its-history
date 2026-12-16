// ANM-05 baby-to-elder movement. It's History, a game by Apoth/TP. Animation studio.
#include "ItsHistoryAnimation/AgeMotion.h"

namespace ihanim {
namespace {
double finiteOr(double v, double fallback) { return (v == v && v < 1e30 && v > -1e30) ? v : fallback; }
double clampTo(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
double unit(double v, double fallback) { return clampTo(finiteOr(v, fallback), 0.0, 1.0); }
}  // namespace

AgeGait desiredGait(const Gait& g, Stage stage, double legScale, const AgeMotionIn& m, double speedRequestMps,
                    bool hasCane) {
  AgeGait out;
  legScale = clampTo(finiteOr(legScale, 1.0), 0.3, 1.3);
  const double wss = clampTo(finiteOr(m.walkSpeedScale, 1.0), 0.0, 2.0);
  out.strideScale = clampTo(finiteOr(m.strideScale, 1.0), 0.3, 2.0);
  out.playRateScale = clampTo(1.0 / out.strideScale, 0.7, 1.4);
  const double stoop = unit(m.stoop, 0.0), posture = unit(m.posture, 0.0);
  out.stoop = stoop > posture ? stoop : posture;
  out.armSwing = unit(m.armSwing, 1.0);
  out.bounce = unit(m.bounce, 0.0);
  out.toddleWobble = unit(m.toddleWobble, 0.0);
  out.idleFidgetPerMin = clampTo(finiteOr(m.idleFidgetPerMin, 0.0), 0.0, 60.0);

  double walk = 0, jog = 0, run = 0;
  if (wss <= 0.0 || (stage == Stage::Baby && m.preferCrawl)) {
    // Crawling: the stage's walk_mps unscaled (gait.csv's baby row is authored crawling).
    out.crawl = true;
    out.gait = GaitKind::Crawl;
    walk = g.walk;
  } else if (stage == Stage::Baby) {
    // Upright cruising (0.75..1 y): baby row x walkSpeedScale, no legScale.
    out.gait = GaitKind::Toddle;
    walk = g.walk * wss;
  } else {
    out.gait = stage == Stage::Toddler ? GaitKind::Toddle : GaitKind::Walk;
    walk = g.walk * legScale * wss;
    const bool fast = m.canRun && !hasCane;  // a 0 in gait.csv still wins below
    if (fast && g.jog > 0) jog = g.jog * legScale * wss;
    if (fast && g.run > 0) run = g.run * legScale * wss;
  }
  out.walkSpeed = walk;
  out.canJog = jog > 0;
  out.canRun = run > 0;
  out.topSpeed = run > 0 ? run : (jog > 0 ? jog : walk);

  double request = finiteOr(speedRequestMps, 0.0);
  if (request < 0) request = walk;  // natural pace
  double cap = walk;
  if (run > 0 && request >= 0.5 * ((jog > 0 ? jog : walk) + run)) { out.gait = GaitKind::Run; cap = run; }
  else if (jog > 0 && request >= 0.5 * (walk + jog)) { out.gait = GaitKind::Jog; cap = jog; }
  const double speed = request < cap ? request : cap;
  if (speed < kIdleSpeed) {
    out.idle = true;
    out.desiredSpeed = 0;
  } else {
    out.desiredSpeed = speed;
  }
  return out;
}

AgeGait desiredGait(const Catalog& cat, Stage stage, double legScale, const AgeMotionIn& motion,
                    double speedRequestMps, bool hasCane) {
  return desiredGait(cat.gait(stage), stage, legScale, motion, speedRequestMps, hasCane);
}

}  // namespace ihanim
