#include "UICommon.h"

#include "ItsHistoryUI/UIText.h"

namespace ih {
namespace ui {

const char* toString(RelationLabel l) {
  switch (l) {
    case RelationLabel::Parent: return "Parent";
    case RelationLabel::Child: return "Child";
    case RelationLabel::Partner: return "Partner";
    case RelationLabel::Sibling: return "Sibling";
    case RelationLabel::Friend: return "Friend";
    case RelationLabel::Crush: return "Crush";
    case RelationLabel::Rival: return "Rival";
    case RelationLabel::Enemy: return "Enemy";
    case RelationLabel::Acquaintance: return "Acquaintance";
  }
  return "Acquaintance";
}

const char* toString(NeedKind k) {
  switch (k) {
    case NeedKind::Hunger: return "Hunger";
    case NeedKind::Energy: return "Energy";
    case NeedKind::Hygiene: return "Hygiene";
    case NeedKind::Social: return "Social";
    case NeedKind::Fun: return "Fun";
    case NeedKind::Purpose: return "Purpose";
  }
  return "?";
}

const char* toString(Verb v) {
  switch (v) {
    case Verb::Talk: return "Talk";
    case Verb::Joke: return "Joke";
    case Verb::Flirt: return "Flirt";
    case Verb::Comfort: return "Comfort";
    case Verb::Argue: return "Argue";
    case Verb::Gossip: return "Gossip";
    case Verb::Insult: return "Insult";
    case Verb::Introduce: return "Introduce";
    case Verb::Sabotage: return "Sabotage";
  }
  return "?";
}

std::string relationLabelText(RelationLabel l) {
  switch (l) {
    case RelationLabel::Parent: return tr("ui.common.relation_parent");
    case RelationLabel::Child: return tr("ui.common.relation_child");
    case RelationLabel::Partner: return tr("ui.common.relation_partner");
    case RelationLabel::Sibling: return tr("ui.common.relation_sibling");
    case RelationLabel::Friend: return tr("ui.common.relation_friend");
    case RelationLabel::Crush: return tr("ui.common.relation_crush");
    case RelationLabel::Rival: return tr("ui.common.relation_rival");
    case RelationLabel::Enemy: return tr("ui.common.relation_enemy");
    case RelationLabel::Acquaintance: break;
  }
  return tr("ui.common.relation_acquaintance");
}

std::string needLabelText(NeedKind k) {
  switch (k) {
    case NeedKind::Hunger: return tr("ui.common.need_hunger");
    case NeedKind::Energy: return tr("ui.common.need_energy");
    case NeedKind::Hygiene: return tr("ui.common.need_hygiene");
    case NeedKind::Social: return tr("ui.common.need_social");
    case NeedKind::Fun: return tr("ui.common.need_fun");
    case NeedKind::Purpose: return tr("ui.common.need_purpose");
  }
  return std::string();
}

std::string verbLabelText(Verb v) {
  switch (v) {
    case Verb::Talk: return tr("ui.common.verb_talk");
    case Verb::Joke: return tr("ui.common.verb_joke");
    case Verb::Flirt: return tr("ui.common.verb_flirt");
    case Verb::Comfort: return tr("ui.common.verb_comfort");
    case Verb::Argue: return tr("ui.common.verb_argue");
    case Verb::Gossip: return tr("ui.common.verb_gossip");
    case Verb::Insult: return tr("ui.common.verb_insult");
    case Verb::Introduce: return tr("ui.common.verb_introduce");
    case Verb::Sabotage: return tr("ui.common.verb_sabotage");
  }
  return std::string();
}

std::string buildingStageText(BuildingStage s) {
  switch (s) {
    case BuildingStage::Pristine: return tr("ui.death.house_stage_pristine");
    case BuildingStage::Worn: return tr("ui.death.house_stage_worn");
    case BuildingStage::Shabby: return tr("ui.death.house_stage_shabby");
    case BuildingStage::Derelict: return tr("ui.death.house_stage_derelict");
    case BuildingStage::Ruin: return tr("ui.death.house_stage_ruin");
    case BuildingStage::EmptyLot: return tr("ui.death.house_stage_empty_lot");
  }
  return tr("ui.death.house_stage_worn");
}

std::string stageLabel(LifeStage s) {
  switch (s) {
    case LifeStage::Infant: return tr("ui.common.stage_infant");
    case LifeStage::Child: return tr("ui.common.stage_child");
    case LifeStage::Adolescent: return tr("ui.common.stage_adolescent");
    case LifeStage::Adult: return tr("ui.common.stage_adult");
    case LifeStage::Elder: return tr("ui.common.stage_elder");
  }
  return std::string();
}

std::string sourceStamp(KnowledgeSource s) {
  switch (s) {
    case KnowledgeSource::Lived: return tr("ui.common.stamp_lived");
    case KnowledgeSource::Told: return tr("ui.common.stamp_told");
    case KnowledgeSource::Read: return tr("ui.common.stamp_read");
    case KnowledgeSource::PublicRecord: return tr("ui.common.stamp_public_record");
  }
  return std::string();
}

std::string formatMonthYear(const World& w, Day d) {
  static const char* const kMonths[12] = {"ui.common.month_jan", "ui.common.month_feb", "ui.common.month_mar",
                                          "ui.common.month_apr", "ui.common.month_may", "ui.common.month_jun",
                                          "ui.common.month_jul", "ui.common.month_aug", "ui.common.month_sep",
                                          "ui.common.month_oct", "ui.common.month_nov", "ui.common.month_dec"};
  if (d < 0) d = 0;
  const int dayOfYear = d % kDaysPerYear;
  int month = dayOfYear * 12 / kDaysPerYear;
  if (month > 11) month = 11;
  return tr("ui.common.month_year", {{"month", tr(kMonths[month])}, {"year", w.yearLabel(d)}});
}

RelationLabel relationLabel(const World& w, PersonId self, PersonId other) {
  if (!detail::validPersonId(w, self) || !detail::validPersonId(w, other) || self == other)
    return RelationLabel::Acquaintance;
  const Person& a = w.person(self);
  const Person& b = w.person(other);
  if (a.mother == other || a.father == other) return RelationLabel::Parent;
  if (b.mother == self || b.father == self) return RelationLabel::Child;
  if (a.partner == other) return RelationLabel::Partner;
  if (detail::sharesParent(a, b)) return RelationLabel::Sibling;
  const Opinion* o = w.opinion(self, other);
  if (!o) return RelationLabel::Acquaintance;
  const auto& sc = w.cfg.social;
  if (o->affinity <= sc.enemyThreshold) return RelationLabel::Enemy;
  if (o->romance >= w.cfg.romance.courtingThreshold && !detail::isMinor(w, a) && !detail::isMinor(w, b) &&
      !w.closeKin(self, other))
    return RelationLabel::Crush;
  if (o->affinity >= sc.friendThreshold) return RelationLabel::Friend;
  if (o->affinity <= sc.enemyThreshold * 0.5) return RelationLabel::Rival;
  return RelationLabel::Acquaintance;
}

PersonId lastIncarnation(const World& w, SoulId soul) {
  if (!detail::validSoulId(w, soul)) return kNone;
  const Soul& s = w.soul(soul);
  if (s.current != kNone) return s.current;
  return s.incarnations.empty() ? kNone : s.incarnations.back();
}

namespace detail {

Day departureDay(const World& w, PersonId id, Day fallback) {
  for (size_t i = w.facts.size(); i-- > 0;) {
    const Fact& f = w.facts[i];
    if (f.kind == FactKind::MovedOut && f.actors.size() == 1 && f.actors[0] == id) return f.day;
  }
  return fallback;
}

std::string firstNameOf(const World& w, PersonId id) {
  return validPersonId(w, id) ? safeText(w.person(id).firstName) : tr("ui.common.someone");
}

std::string fullNameOf(const World& w, PersonId id) {
  return validPersonId(w, id) ? safeText(w.person(id).fullName()) : tr("ui.common.nobody");
}

const char* sexed(const Person& p, const char* male, const char* female) { return p.sex == Sex::Male ? male : female; }

std::string formatYearsLater(int years) {
  if (years <= 0) return tr("ui.common.no_time");
  return tr("ui.skip.years_later", {{"years", years}});
}

// Generations between p and an ancestor (1 = child), or 0.
static int echoDescentDepth(const World& w, PersonId p, PersonId ancestor, int maxDepth) {
  if (p == kNone || maxDepth <= 0) return 0;
  const Person& x = w.person(p);
  if (x.mother == ancestor || x.father == ancestor) return 1;
  int best = 0;
  for (PersonId par : {x.mother, x.father}) {
    const int d = echoDescentDepth(w, par, ancestor, maxDepth - 1);
    if (d > 0 && (best == 0 || d + 1 < best)) best = d + 1;
  }
  return best;
}

static TextGender echoGender(const Person& p) {
  return p.sex == Sex::Male ? TextGender::Masculine : TextGender::Feminine;
}

// "<past>'s granddaughter": the whole phrase, so each language orders it.
static std::string echoDescendant(const std::string& pastName, const Person& p, int depth) {
  const std::vector<TextArg> args = {{"past", pastName}, {"g", echoGender(p)}, {"depth", depth}};
  switch (depth) {
    case 1: return tr("ui.echo.child_of", args);
    case 2: return tr("ui.echo.grandchild_of", args);
    case 3: return tr("ui.echo.great_grandchild_of", args);
    case 4: return tr("ui.echo.great_great_grandchild_of", args);
    default: return tr("ui.echo.descendant_of", args);
  }
}

EchoIndex buildEchoIndex(const World& w, SoulId soul) {
  EchoIndex out;
  if (!validSoulId(w, soul)) return out;
  const Soul& s = w.soul(soul);
  const PersonId cur = currentSelf(w, soul);
  const std::string curName = cur != kNone ? firstNameOf(w, cur) : std::string();

  std::vector<PersonId> past; // newest first, so the most recent life wins ties
  for (size_t i = s.incarnations.size(); i-- > 0;)
    if (s.incarnations[i] != s.current) past.push_back(s.incarnations[i]);
  if (past.empty()) return out;

  // Partners of past selves, from the chronicle (the sim clears `partner` at death).
  std::map<PersonId, std::pair<PersonId, bool>> partnerOf; // person -> (past self, married)
  for (const Fact& f : w.facts) {
    if ((f.kind != FactKind::Bond && f.kind != FactKind::Wedding) || f.actors.size() < 2) continue;
    for (int k = 0; k < 2; ++k) {
      const PersonId self = f.actors[size_t(k)], other = f.actors[size_t(1 - k)];
      if (other == kNone || !containsId(past, self)) continue;
      auto it = partnerOf.find(other);
      if (it == partnerOf.end()) partnerOf[other] = {self, f.kind == FactKind::Wedding};
      else if (it->second.first == self && f.kind == FactKind::Wedding) it->second.second = true;
    }
  }

  struct Best { int score = 0; PersonId pastSelf = kNone; std::string tie; };
  for (PersonId id : w.living) {
    if (id == cur) continue;
    const Person& p = w.person(id);
    Best best;
    auto offer = [&](int score, PersonId x, const std::string& tie) {
      if (score > best.score) best = Best{score, x, tie};
    };
    for (PersonId x : past) {
      const Person& px = w.person(x);
      const std::string xn = firstNameOf(w, x);
      const int depth = echoDescentDepth(w, id, x, 8);
      const std::vector<TextArg> who = {{"past", xn}, {"g", echoGender(p)}};
      if (depth > 0) offer(100 - depth, x, echoDescendant(xn, p, depth));
      if (px.mother == id || px.father == id) offer(95, x, tr("ui.echo.parent_of", who));
      if (sharesParent(p, px)) offer(90, x, tr("ui.echo.sibling_of", who));
      auto pit = partnerOf.find(id);
      if (pit != partnerOf.end() && pit->second.first == x)
        offer(pit->second.second ? 85 : 80, x, tr(pit->second.second ? "ui.echo.spouse_of" : "ui.echo.former_partner_of", who));
      if (const Opinion* o = w.opinion(x, id)) {
        if (o->affinity >= w.cfg.social.friendThreshold && o->familiarity >= kKnewFamiliarity)
          offer(60, x, tr("ui.echo.friend_of", who));
        else if (o->affinity <= w.cfg.social.enemyThreshold)
          offer(60, x, tr("ui.echo.enemy_of", who));
      }
    }
    // Memories of a past self.
    PersonId remembered = kNone;
    double impression = 0.0;
    for (const Memory& m : p.memories)
      if (containsId(past, m.subject) && (remembered == kNone || m.strength > impression)) {
        remembered = m.subject;
        impression = m.impression;
      }
    if (remembered != kNone) {
      const char* key = impression > 0.3    ? "ui.echo.remembers_fondly"
                        : impression < -0.3 ? "ui.echo.remembers_bitterly"
                                            : "ui.echo.remembers_vaguely";
      offer(40, remembered, tr(key, {{"name", firstNameOf(w, remembered)}}));
    }
    if (best.score == 0) continue;
    EchoNote n;
    n.present = true;
    n.bPlayerOnly = true;
    n.pastSelf = best.pastSelf;
    n.remembersPastSelf = remembered != kNone;
    n.text = safeText(curName.empty() ? tr("ui.echo.note", {{"tie", best.tie}})
                                      : tr("ui.echo.note_unknowable", {{"tie", best.tie}, {"name", curName}}));
    out[id] = n;
  }
  return out;
}

PersonId formerPartner(const World& w, PersonId self) {
  if (!validPersonId(w, self)) return kNone;
  if (w.person(self).partner != kNone) return w.person(self).partner;
  // The sim clears `partner` at death; the chronicle still knows.
  for (size_t i = w.facts.size(); i-- > 0;) {
    const Fact& f = w.facts[i];
    if (f.kind != FactKind::Bond && f.kind != FactKind::Wedding && f.kind != FactKind::Breakup) continue;
    if (f.actors.size() < 2 || (f.actors[0] != self && f.actors[1] != self)) continue;
    if (f.kind == FactKind::Breakup) return kNone;
    return f.actors[0] == self ? f.actors[1] : f.actors[0];
  }
  return kNone;
}

std::string pastLifeTie(const World& w, SoulId soul, PersonId p, bool* tied) {
  *tied = false;
  if (!validSoulId(w, soul) || !validPersonId(w, p)) return std::string();
  const Soul& s = w.soul(soul);
  for (size_t i = s.incarnations.size(); i-- > 0;) {
    const PersonId x = s.incarnations[i];
    if (x == s.current && w.person(x).alive()) continue;
    if (x == p) {
      *tied = true;
      return safeText(tr("ui.echo.own_child", {{"past", firstNameOf(w, x)}}));
    }
    const int depth = echoDescentDepth(w, p, x, 8);
    if (depth > 0) {
      *tied = true;
      return safeText(tr("ui.echo.note", {{"tie", echoDescendant(firstNameOf(w, x), w.person(p), depth)}}));
    }
  }
  const Person& m = w.person(p);
  if (m.household != kNone) {
    const BuildingId home = w.households[size_t(m.household)].home;
    if (home != kNone)
      for (const HomeRef& h : s.homes)
        if (h.building == home && h.generation == w.building(home).generation) {
          *tied = true;
          return safeText(tr("ui.echo.lives_in_old_house", {{"past", firstNameOf(w, h.incarnation)}}));
        }
  }
  return std::string();
}

} // namespace detail
} // namespace ui
} // namespace ih
