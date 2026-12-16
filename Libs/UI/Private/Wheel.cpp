// The interaction wheel and the one mutating entry point, performVerb().
#include "UICommon.h"

namespace ih {
namespace ui {

const char* const kGatedTopicReason = "Only you remember this. Find a this-life source to say it.";

namespace {

const char* wheelLead(KnowledgeSource s) {
  switch (s) {
    case KnowledgeSource::Lived: return "";
    case KnowledgeSource::Told: return "I heard that...";
    case KnowledgeSource::Read: return "I read that...";
    case KnowledgeSource::PublicRecord: return "The records say...";
  }
  return "";
}

bool wheelFactInvolves(const Fact& f, PersonId p) { return p != kNone && detail::containsId(f.actors, p); }

// Whom sabotage would split the target from: their partner, else whoever
// they are courting. Never the character themself.
PersonId wheelSabotagePartner(const World& w, PersonId me, PersonId target) {
  const Person& t = w.person(target);
  if (t.partner != kNone && t.partner != me && detail::validPersonId(w, t.partner) && w.person(t.partner).alive())
    return t.partner;
  for (const auto& kv : w.courtships) {
    const PersonId a = PersonId(uint32_t(kv.first >> 32));
    const PersonId b = PersonId(uint32_t(kv.first & 0xFFFFFFFFu));
    const PersonId other = a == target ? b : (b == target ? a : kNone);
    if (other == kNone || other == me || !detail::validPersonId(w, other) || !w.person(other).alive()) continue;
    return other;
  }
  return kNone;
}

// PlayerApi::sabotage (Sim/Private/Simulation.cpp) refuses unless the player
// knows one of the two with at least this familiarity. The sim hard-codes it
// (it is not in SimConfig); keep the two equal.
constexpr double kSabotageMinFamiliarity = 0.25;

bool wheelKnowsWell(const World& w, PersonId me, PersonId p) {
  const Opinion* o = w.opinion(me, p);
  return o && o->familiarity >= kSabotageMinFamiliarity;
}

// Worth repeating as gossip: not about the listener, and as significant as the
// sim's own gossip threshold (KnowledgeConfig::gossipMinSignificance).
bool wheelGossipFact(const World& w, const Fact& f, PersonId target) {
  return !wheelFactInvolves(f, target) && f.significance >= w.cfg.knowledge.gossipMinSignificance;
}

bool wheelGossipTopic(const World& w, const WheelTopicVM& t, PersonId target) {
  return !t.bGated && wheelGossipFact(w, w.fact(t.fact), target);
}

WheelVerbVM wheelVerb(Verb v, bool enabled, const std::string& reason, bool risky) {
  WheelVerbVM out;
  out.verb = v;
  out.label = toString(v);
  out.enabled = enabled;
  out.reason = reason;
  out.bRisky = risky;
  return out;
}

} // namespace

WheelVM buildWheel(const World& w, SoulId soul, PersonId target, int topicPage) {
  WheelVM vm;
  const PersonId me = detail::currentSelf(w, soul);
  if (me == kNone || !detail::validPersonId(w, target) || target == me || !w.person(target).alive()) return vm;
  const Person& self = w.person(me);
  const Person& them = w.person(target);
  vm.valid = true;
  vm.target = target;
  vm.targetName = detail::fullNameOf(w, target);
  vm.label = relationLabel(w, me, target);
  vm.labelText = w.opinion(me, target) ? toString(vm.label) : "Stranger";
  vm.actionsLeft = std::max(0, w.cfg.player.actionsPerWeek - w.playerActionsUsed);
  {
    const detail::EchoIndex echoes = detail::buildEchoIndex(w, soul);
    auto it = echoes.find(target);
    if (it != echoes.end()) vm.echo = it->second;
  }

  // Topics: ink first (about the target first, then the most significant).
  std::vector<std::pair<const KnownFact*, const Fact*>> ink;
  for (const KnownFact& k : self.knowledge) {
    const Fact& f = w.fact(k.fact);
    if (isMetaFact(f)) continue;
    ink.push_back({&k, &f});
  }
  std::stable_sort(ink.begin(), ink.end(), [&](const std::pair<const KnownFact*, const Fact*>& a,
                                               const std::pair<const KnownFact*, const Fact*>& b) {
    const bool ta = wheelFactInvolves(*a.second, target), tb = wheelFactInvolves(*b.second, target);
    if (ta != tb) return ta;
    if (a.second->significance != b.second->significance) return a.second->significance > b.second->significance;
    return a.first->learnedOn > b.first->learnedOn;
  });
  if (ink.size() > size_t(kMaxInkTopics)) ink.resize(size_t(kMaxInkTopics));
  // Past-life facts about the target or their parents: shown, never usable.
  std::vector<const Fact*> gated;
  for (FactId id : w.soul(soul).pastLifeFacts) {
    if (w.knows(me, id)) continue;
    const Fact& f = w.fact(id);
    if (isMetaFact(f)) continue;
    if (wheelFactInvolves(f, target) || wheelFactInvolves(f, them.mother) || wheelFactInvolves(f, them.father))
      gated.push_back(&f);
  }
  std::stable_sort(gated.begin(), gated.end(), [](const Fact* a, const Fact* b) {
    if (a->significance != b->significance) return a->significance > b->significance;
    return a->id > b->id;
  });
  if (gated.size() > size_t(kMaxGatedTopics)) gated.resize(size_t(kMaxGatedTopics));

  // Pages: kInkTopicsPerPage ink then kGatedTopicsPerPage gated on each.
  vm.inkTopicTotal = int(ink.size());
  vm.gatedTopicTotal = int(gated.size());
  const int inkPages = (vm.inkTopicTotal + kInkTopicsPerPage - 1) / kInkTopicsPerPage;
  const int gatedPages = (vm.gatedTopicTotal + kGatedTopicsPerPage - 1) / kGatedTopicsPerPage;
  vm.topicPageCount = std::max(1, std::max(inkPages, gatedPages));
  vm.topicPage = std::min(std::max(0, topicPage), vm.topicPageCount - 1);
  for (int i = vm.topicPage * kInkTopicsPerPage, end = std::min(vm.inkTopicTotal, i + kInkTopicsPerPage); i < end; ++i) {
    const KnownFact& k = *ink[size_t(i)].first;
    const Fact& f = *ink[size_t(i)].second;
    WheelTopicVM t;
    t.fact = f.id;
    t.text = displayFactText(w, f);
    t.source = k.source;
    t.stamp = sourceStamp(t.source);
    t.lead = wheelLead(t.source);
    t.aboutTarget = wheelFactInvolves(f, target);
    t.bGated = false;
    t.bSelectable = true;
    vm.topics.push_back(t);
  }
  for (int i = vm.topicPage * kGatedTopicsPerPage, end = std::min(vm.gatedTopicTotal, i + kGatedTopicsPerPage); i < end;
       ++i) {
    const Fact& f = *gated[size_t(i)];
    WheelTopicVM t;
    t.fact = f.id;
    t.text = displayFactText(w, f);
    t.stamp = "PAST LIFE";
    t.aboutTarget = wheelFactInvolves(f, target);
    t.bGated = true;
    t.bSelectable = false;
    t.reason = kGatedTopicReason;
    vm.topics.push_back(t);
  }

  // Verbs.
  const bool infant = w.stageOf(self) == LifeStage::Infant;
  const bool noTime = vm.actionsLeft <= 0;
  std::string blocked;
  if (infant) blocked = "You can only cry and coo.";
  else if (noTime) blocked = "No time left this week.";
  const bool open = blocked.empty();
  auto reasonOr = [&](const std::string& r) { return open ? r : blocked; };

  vm.verbs.push_back(wheelVerb(Verb::Talk, open, reasonOr(""), false));
  vm.verbs.push_back(wheelVerb(Verb::Joke, open, reasonOr(""), false));
  const bool romanceOff = detail::isMinor(w, self) || detail::isMinor(w, them) || w.closeKin(me, target);
  if (!romanceOff) {
    const bool taken = them.partner != kNone;
    vm.verbs.push_back(wheelVerb(Verb::Flirt, open, reasonOr(taken ? "They're with someone." : ""), taken));
  }
  vm.verbs.push_back(wheelVerb(Verb::Comfort, open, reasonOr(""), false));
  vm.verbs.push_back(wheelVerb(Verb::Argue, open, reasonOr("They will remember this."), true));
  // Over every ink topic, not just this page.
  bool anyGossip = false;
  for (const auto& kf : ink) anyGossip = anyGossip || wheelGossipFact(w, *kf.second, target);
  vm.verbs.push_back(wheelVerb(Verb::Gossip, open && anyGossip,
                               reasonOr(anyGossip ? "" : "You don't know anything worth repeating."), false));
  vm.verbs.push_back(wheelVerb(Verb::Insult, open, reasonOr("They will remember this."), true));
  vm.verbs.push_back(wheelVerb(Verb::Introduce, false, "Introductions aren't in the simulation yet.", false));
  vm.sabotagePartner = wheelSabotagePartner(w, me, target);
  const bool canSabotage = vm.sabotagePartner != kNone &&
                           (wheelKnowsWell(w, me, target) || wheelKnowsWell(w, me, vm.sabotagePartner));
  std::string sabReason = "If you're caught, the whole town hears.";
  if (vm.sabotagePartner == kNone) sabReason = "They aren't seeing anyone.";
  else if (!canSabotage) sabReason = "You don't know them well enough.";
  vm.verbs.push_back(wheelVerb(Verb::Sabotage, open && canSabotage, reasonOr(sabReason), true));
  return vm;
}

VerbOutcome performVerb(Simulation& sim, const VerbRequest& req) {
  VerbOutcome out;
  const World& w = sim.world();
  const SoulId soul = sim.playerSoul();
  const WheelVM wheel = buildWheel(w, soul, req.target);
  if (!wheel.valid) {
    out.result = VerbResult::NotAvailable;
    out.message = "There's nobody to talk to.";
    return out;
  }
  const WheelVerbVM* verb = nullptr;
  for (const WheelVerbVM& v : wheel.verbs)
    if (v.verb == req.verb) verb = &v;
  if (!verb) {
    out.result = VerbResult::NotAvailable;
    out.message = "Not an option.";
    return out;
  }
  if (!verb->enabled) {
    out.result = wheel.actionsLeft <= 0 ? VerbResult::NoActionsLeft : VerbResult::Refused;
    out.message = verb->reason;
    return out;
  }

  // Knowledge gating for topics: only ink, never pencil.
  FactId topic = req.topic;
  if (topic != kNone) {
    const bool inRange = topic >= 0 && topic < FactId(w.facts.size());
    if (!inRange || !sim.player().canDiscuss(topic) || isMetaFact(w.fact(topic))) {
      out.result = VerbResult::Gated;
      out.message = kGatedTopicReason;
      return out;
    }
  }
  if (req.verb == Verb::Gossip) {
    if (topic == kNone) {
      for (int page = 0; page < wheel.topicPageCount && topic == kNone; ++page) {
        const WheelVM paged = page == 0 ? wheel : buildWheel(w, soul, req.target, page);
        for (const WheelTopicVM& t : paged.topics)
          if (wheelGossipTopic(w, t, req.target)) {
            topic = t.fact;
            break;
          }
      }
    } else if (wheelFactInvolves(w.fact(topic), req.target)) {
      out.result = VerbResult::Refused;
      out.message = "That's not gossip, that's about them.";
      return out;
    } else if (!wheelGossipFact(w, w.fact(topic), req.target)) {
      // Same rule as buildWheel: only what the sim itself would spread.
      out.result = VerbResult::Refused;
      out.message = "That's not worth repeating.";
      return out;
    }
  }

  PlayerApi& api = sim.player();
  bool ok = false;
  switch (req.verb) {
    case Verb::Talk: ok = topic != kNone ? api.tellFact(req.target, topic) : api.befriend(req.target); break;
    case Verb::Gossip: ok = topic != kNone && api.tellFact(req.target, topic); break;
    case Verb::Joke:
    case Verb::Comfort: ok = api.befriend(req.target); break;
    case Verb::Flirt: ok = api.flirt(req.target); break;
    case Verb::Argue:
    case Verb::Insult: ok = api.insult(req.target); break;
    case Verb::Sabotage: ok = api.sabotage(req.target, wheel.sabotagePartner); break;
    case Verb::Introduce: ok = false; break;
  }
  out.result = ok ? VerbResult::Done : VerbResult::Refused;
  out.message = ok ? "" : "It didn't work.";
  return out;
}

} // namespace ui
} // namespace ih
