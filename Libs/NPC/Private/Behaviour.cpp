// IT'S HISTORY (a game by Apoth/TP) - townsfolk life library.
#include "ItsHistoryNPC/Behaviour.h"

#include "Hash.h"

#include <utility>

namespace ihnpc {

using namespace detail;

namespace {

const Person* findPerson(const Town& town, Id id) {
  for (const Person& p : town.people) if (p.id == id) return &p;
  return nullptr;
}

Role roleOf(const Town& town, Id place) {
  for (const Place& p : town.places) if (p.id == place) return p.role;
  return Role::Street;
}

bool outdoorRole(const Tuning& t, Role r) {
  if (r == Role::Street) return true;
  const RoleHours* h = t.hoursFor(r);
  return h && h->outdoor;
}

bool outdoorAct(Activity a) {
  return a == Activity::Travel || a == Activity::Stroll || a == Activity::Play || a == Activity::Porch ||
         a == Activity::Yard || a == Activity::Mourn;
}

// Evenly spaced unit directions for circles of 2..8 (precomputed: no trig at run time).
const double kRing2[2][2] = {{1.0, 0.0}, {-1.0, 0.0}};
const double kRing3[3][2] = {{0.0, 1.0}, {-0.8660254038, -0.5}, {0.8660254038, -0.5}};
const double kRing4[4][2] = {{1.0, 0.0}, {0.0, 1.0}, {-1.0, 0.0}, {0.0, -1.0}};
const double kRing5[5][2] = {{0.0, 1.0}, {-0.9510565163, 0.3090169944}, {-0.5877852523, -0.8090169944}, {0.5877852523, -0.8090169944}, {0.9510565163, 0.3090169944}};
const double kRing6[6][2] = {{1.0, 0.0}, {0.5, 0.8660254038}, {-0.5, 0.8660254038}, {-1.0, 0.0}, {-0.5, -0.8660254038}, {0.5, -0.8660254038}};
const double kRing7[7][2] = {{0.0, 1.0}, {-0.7818314825, 0.6234898019}, {-0.9749279122, -0.2225209340}, {-0.4338837391, -0.9009688679}, {0.4338837391, -0.9009688679}, {0.9749279122, -0.2225209340}, {0.7818314825, 0.6234898019}};
const double kRing8[8][2] = {{1.0, 0.0}, {0.7071067812, 0.7071067812}, {0.0, 1.0}, {-0.7071067812, 0.7071067812}, {-1.0, 0.0}, {-0.7071067812, -0.7071067812}, {0.0, -1.0}, {0.7071067812, -0.7071067812}};

const double* ringDir(int n, int i) {
  switch (n) {
    case 2: return kRing2[i];
    case 3: return kRing3[i];
    case 4: return kRing4[i];
    case 5: return kRing5[i];
    case 6: return kRing6[i];
    case 7: return kRing7[i];
    default: return kRing8[i];
  }
}

} // namespace

Mood moodFor(const Town& town, const Tuning& t, const Person& p, bool sick) {
  for (const TownEvent& e : town.events) {
    if (e.kind != EventKind::Wedding && e.kind != EventKind::Birth) continue;
    for (Id x : e.principals) if (x == p.id) return Mood::Elated;
  }
  if (p.grief >= t.griefGrieving) return Mood::Grieving;
  if (sick && t.sickTired > 0.0) return Mood::Tired;
  if (p.grief >= t.griefSad) return Mood::Sad;
  const Weather& w = town.cal.weather;
  const bool dayOff = t.weekdays ? town.cal.weekday == t.restWeekday : true; // no week: any fine day
  if (dayOff && w.rain < t.happyMaxRain && w.snow < t.happyMaxSnow) {
    double r = unitOf(hash3(p.seed, uint64_t(town.cal.dayIndex), kSaltMood));
    if (r < t.happyChance * p.sociability * 2.0) return Mood::Happy;
  }
  return Mood::Neutral;
}

const char* idleAnim(const Tuning& t, Activity act, Role role, Stage stage, Mood mood, uint64_t seed, int minute) {
  double total = 0.0;
  bool moodHit = false;
  // Mood-specific idles take over when any match.
  for (const IdleAnim& a : t.idles) {
    if (a.act != act || (a.role != Role::Count && a.role != role) || !(a.stages & stageBit(stage))) continue;
    if (a.mood == mood && mood != Mood::Count) moodHit = true;
  }
  for (const IdleAnim& a : t.idles) {
    if (a.act != act || (a.role != Role::Count && a.role != role) || !(a.stages & stageBit(stage))) continue;
    if (a.mood != Mood::Count && a.mood != mood) continue;
    total += a.weight * (moodHit && a.mood == mood ? t.idleMoodBoost : 1.0);
  }
  if (total <= 0.0) return "";
  int slice = int(t.idleSliceMinutes + 0.5);
  if (slice < 1) slice = 1;
  double pick = unitOf(hash3(seed, uint64_t(minute / slice), (uint64_t(kSaltIdle) << 8) | uint64_t(act))) * total;
  const char* last = "";
  for (const IdleAnim& a : t.idles) {
    if (a.act != act || (a.role != Role::Count && a.role != role) || !(a.stages & stageBit(stage))) continue;
    if (a.mood != Mood::Count && a.mood != mood) continue;
    double w = a.weight * (moodHit && a.mood == mood ? t.idleMoodBoost : 1.0);
    last = a.anim.c_str();
    if (pick < w) return a.anim.c_str();
    pick -= w;
  }
  return last;
}

const WalkStyle* walkStyle(const Tuning& t, Stage stage, Mood mood, double age, double frailty) {
  for (const WalkStyle& w : t.walks) {
    if (!(w.stages & stageBit(stage))) continue;
    if (w.mood != Mood::Count && w.mood != mood) continue;
    if (age < w.minAge || frailty < w.minFrailty) continue;
    return &w;
  }
  return nullptr;
}

Whereabouts whereabouts(const TownDay& day, const Town& town, const Tuning& t, Id person, int minute) {
  Whereabouts w;
  const DayPlan* plan = day.planOf(person);
  const Person* p = findPerson(town, person);
  if (!plan || !p || plan->blocks.empty()) return w;
  if (minute < 0) minute = 0;
  if (minute >= kMinutesPerDay) minute = kMinutesPerDay - 1;
  size_t k = 0;
  while (k + 1 < plan->blocks.size() && plan->blocks[k].end <= minute) ++k;
  const Block& b = plan->blocks[k];
  w.planned = true;
  w.act = b.act;
  w.place = b.place;
  w.from = b.from;
  w.with = b.with;
  w.gathering = b.gathering;
  w.mood = plan->mood;
  w.blockStart = b.start;
  w.blockEnd = b.end;
  w.minutesLeft = b.end - minute;
  const Role role = roleOf(town, b.place);
  if (b.act == Activity::Travel) {
    w.travelAlpha = double(minute - b.start) / double(b.end - b.start);
    w.outdoors = true;
    const WalkStyle* ws = walkStyle(t, p->stage, plan->mood, p->age, p->frailty);
    // Home from the shop with the bags.
    bool bags = k > 0 && plan->blocks[k - 1].act == Activity::Errand && p->stage != Stage::Child && p->stage != Stage::Infant;
    w.anim = bags ? "carry_groceries" : (ws ? ws->anim.c_str() : "loco_walk");
    w.walkSpeedMul = ws ? ws->speedMul : 1.0;
  } else if (b.act == Activity::Carried) {
    // Wherever the carer is, in their arms or the stroller, walking or not.
    Whereabouts c = b.with != kNone && b.with != person ? whereabouts(day, town, t, b.with, minute) : Whereabouts();
    if (c.planned) { w.place = c.place; w.from = c.from; w.travelAlpha = c.travelAlpha; w.walkSpeedMul = c.walkSpeedMul; }
    w.outdoors = c.planned ? c.outdoors : outdoorRole(t, role);
    w.anim = idleAnim(t, Activity::Carried, role, p->stage, plan->mood, p->seed, minute);
  } else {
    w.outdoors = outdoorAct(b.act) || (b.act != Activity::Sleep && b.act != Activity::AtHome && b.act != Activity::Visit && outdoorRole(t, role));
    w.anim = idleAnim(t, b.act, role, p->stage, plan->mood, p->seed, minute);
    if (b.gathering >= 0 && p->stage != Stage::Infant && !p->player) {
      const Gathering& g = day.gatherings[size_t(b.gathering)];
      const ChatTurn turn = g.act == b.act ? chatAt(day, town, t, b.gathering, minute) : ChatTurn();
      const ChatTuning* c = t.chatFor(b.act);
      if (c && turn.topic != Talk::None) {
        w.talk = turn.topic;
        w.speaker = turn.speaker;
        w.talkingTo = turn.listener;
        w.chatTurn = turn.turn;
        w.speaking = turn.speaker == person;
        const std::string* a = nullptr;
        if (w.speaking) a = turn.topic == Talk::Gossip ? &c->gossipAnim : &c->talkAnim;
        else if (person == turn.listener && turn.reacts) a = turn.topic == Talk::Gossip ? &c->gaspAnim : &c->laughAnim;
        else a = &c->listenAnim;
        // A late laugh: the listener reacts in the turn's second half.
        if (a == &c->laughAnim || a == &c->gaspAnim) {
          if (minute < (turn.start + turn.end) / 2) a = &c->listenAnim;
        }
        if (a && !a->empty()) w.anim = a->c_str();
      }
    }
  }
  return w;
}

Band bandOf(const Tuning& t, double affinity, double familiarity, bool partner, bool kin) {
  if (partner) return Band::Partner;
  if (kin) return Band::Family;
  if (affinity <= t.bands.enemyAffinity) return Band::Enemy;
  if (affinity >= t.bands.closeAffinity && familiarity >= t.bands.closeFamiliarity) return Band::Close;
  if (affinity >= t.bands.friendAffinity) return Band::Friend;
  if (familiarity >= t.bands.acquaintanceFamiliarity) return Band::Acquaintance;
  return Band::Stranger;
}

ChatTurn chatAt(const TownDay& day, const Town& town, const Tuning& t, int g, int minute) {
  ChatTurn out;
  if (g < 0 || size_t(g) >= day.gatherings.size()) return out;
  const Gathering& gath = day.gatherings[size_t(g)];
  const ChatTuning* c = t.chatFor(gath.act);
  if (!c || c->turnMinutes <= 0.0 || minute < gath.start || minute >= gath.end) return out;
  // Who can talk: not infants, not the player (the player speaks for themselves).
  Id talkers[16];
  int n = 0;
  for (Id m : gath.members) {
    const Person* p = findPerson(town, m);
    if (!p || p->player || p->stage == Stage::Infant) continue;
    if (n < 16) talkers[n++] = m;
  }
  if (n < 2) return out;
  const int turnLen = int(c->turnMinutes + 0.5) < 1 ? 1 : int(c->turnMinutes + 0.5);
  const int turn = (minute - gath.start) / turnLen;
  out.turn = turn;
  out.start = gath.start + turn * turnLen;
  out.end = out.start + turnLen < gath.end ? out.start + turnLen : gath.end;
  const uint64_t key = (uint64_t(uint32_t(day.dayIndex)) << 20) ^ uint64_t(uint32_t(g));
  Roll topic(key, uint64_t(turn), kSaltChatTopic);
  if (topic.next() < c->quietShare) return out;
  // Speakers go round in a shuffled order, a new shuffle each round, never the
  // same voice twice running across rounds.
  auto speakerOf = [&](int tn) {
    const int round = tn / n, pos = tn % n;
    int order[16];
    for (int k = 0; k < n; ++k) order[k] = k;
    Roll sh(key, uint64_t(round), kSaltChat);
    for (int k = n - 1; k > 0; --k) {
      const int j = int(sh.next() * double(k + 1));
      const int tmp = order[k]; order[k] = order[j]; order[j] = tmp;
    }
    if (round > 0) {
      // The last voice of the round before must not open this one.
      Roll prev(key, uint64_t(round - 1), kSaltChat);
      int po[16];
      for (int k = 0; k < n; ++k) po[k] = k;
      for (int k = n - 1; k > 0; --k) {
        const int j = int(prev.next() * double(k + 1));
        const int tmp = po[k]; po[k] = po[j]; po[j] = tmp;
      }
      if (order[0] == po[n - 1]) { const int tmp = order[0]; order[0] = order[1]; order[1] = tmp; }
    }
    return std::pair<int, int>(order[pos], order[(pos + 1) % n]);
  };
  const std::pair<int, int> who = speakerOf(turn);
  out.speaker = talkers[who.first];
  out.listener = talkers[who.second];
  out.topic = topic.next() < c->gossipShare ? Talk::Gossip : c->topic;
  out.reacts = topic.next() < c->reactChance;
  return out;
}

Reaction reactToPlayer(const Tuning& t, const Person& npc, Mood mood, const PlayerTie& tie, bool free, uint64_t encounter,
                       Activity doing) {
  Reaction out;
  out.band = bandOf(t, tie.affinity, tie.familiarity, tie.partner, tie.kin);
  for (size_t k = 0; k < t.reactions.size(); ++k) {
    const ReactionRule& r = t.reactions[k];
    if (!(r.stages & stageBit(npc.stage))) continue;
    if (r.activity != Activity::Count && r.activity != doing) continue;
    if (tie.affinity < r.minAffinity || tie.affinity > r.maxAffinity) continue;
    if (tie.familiarity < r.minFamiliarity || tie.romance < r.minRomance || tie.uncanny < r.minUncanny) continue;
    if (npc.sociability < r.minSociability) continue;
    if (r.needKin && !tie.kin) continue;
    if (r.needFeud && !tie.feud) continue;
    if (r.needRemembers && !tie.remembersPastSelf) continue;
    if (r.notGrieving && (mood == Mood::Grieving || mood == Mood::Sad)) continue;
    if (r.chance < 1.0) {
      double roll = unitOf(hash3(npc.seed, encounter, (uint64_t(kSaltReact) << 16) | uint64_t(k)));
      if (roll >= r.chance) continue;
    }
    out.rule = &r;
    out.kind = r.kind.c_str();
    out.anim = r.anim.c_str();
    out.face = r.face.c_str();
    out.lookSeconds = r.lookSeconds;
    out.approach = r.approach && free;
    out.keepAway = r.keepAway;
    out.say = r.say;
    // Grief mutes a greeting to a nod (rules written for grief keep theirs).
    if ((mood == Mood::Grieving) && out.anim[0] && r.activity == Activity::Count && r.kind != "Avoid" && r.kind != "Glare" &&
        r.kind != "Stare") {
      out.anim = "social_greet_nod";
      out.face = "emote_face_grief";
      out.approach = false;
    }
    return out;
  }
  return out;
}

Slot formationSlot(const Tuning& t, int count, int index) {
  Slot s;
  if (count <= 1 || index < 0 || index >= count) return s;
  // Rings of up to 8; later members stand in outer rings, turned half a step.
  const int ring = index / 8;
  int inRing = count - ring * 8;
  if (inRing > 8) inRing = 8;
  const int pos = index % 8;
  const double* d = ringDir(inRing < 2 ? 2 : inRing, inRing < 2 ? 0 : pos);
  const int n = count < 8 ? count : 8;
  double radius = t.circleBase + t.circlePerMember * double(n - 2) + double(ring) * t.circleRingStep;
  double x = d[0], y = d[1];
  if (ring % 2) { // half a step round (45 degrees is close enough for the outer ring)
    double rx = (x - y) * 0.7071067812, ry = (x + y) * 0.7071067812;
    x = rx; y = ry;
  }
  if (inRing == 1) { x = -x; y = -y; } // a lone outer member stands opposite
  s.x = x * radius;
  s.y = y * radius;
  s.faceX = -x;
  s.faceY = -y;
  return s;
}

} // namespace ihnpc
