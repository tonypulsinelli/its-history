#!/usr/bin/env python3
"""Validate the narrative data in Data/Narrative (NAR-01).

Usage: python3 Data/Narrative/tools/validate.py [--quiet]
Exit code 0 when clean, 1 when any check fails. Standard library only.
It's History, a game by Apoth/TP.
"""
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent

GRANT_HOOKS = {"yearly", "death", "incarnation", "birth", "readRecord", "visitHeadstone",
               "actOnPastLife", "hearStory"}
FILES = [
    "town", "rare_events", "life_events", "interactions", "knowledge_gating",
    "legacy_templates", "gossip", "achievements", "causal_loops", "ui_strings",
    "beats", "npc_lines",
]

TOKENS = {
    "name", "first", "surname", "other", "other_first", "teller", "author",
    "player", "age", "year", "born", "died", "cause", "house", "place", "job",
    "father", "child", "children_count", "gap", "he_she", "him_her", "his_her",
    "He_She", "His_Her", "relation", "deed",
}

FACT_KINDS = {
    "Birth", "Death", "Bond", "Breakup", "Wedding", "Conception", "Sabotage",
    "Insult", "Friendship", "Feud", "MovedIn", "MovedOut", "Building", "Diary",
    "Slip", "Town", "Achievement", "Reincarnation", "Killing", "Omen",
}

RECORD_KINDS = {
    "BirthRecord", "DeathRecord", "MarriageRecord", "Deed", "Newspaper",
    "Diary", "Letter", "DeadLetter", "Headstone", "Almanac",
}
# Kinds Narrative has asked Sim for: only allowed on a needs_sim legacy template.
REQUESTED_RECORD_KINDS = {"Will"}  # SIM-07 wills

EFFECT_KEYS = {
    "affinity", "familiarity", "romance", "uncanny", "wealth", "education",
    "culture.trust", "culture.romance", "culture.prosperity", "culture.fear",
    "culture.memory", "buildingCondition", "fact", "record", "learn",
    "achievementProgress", "unlock", "dir",
}

# Keys whose string values a player can see. Length, year and rating checks
# apply to these; rating also applies to every other string value.
PLAYER_KEYS = {
    "readingReaction", "noWill", "clerkFiling",
    "result", "subtitle", "labelOverride",
    "text", "label", "actor", "reply", "failReply", "resultText", "dream",
    "clear", "onEarned", "unlockText", "hiddenDescription", "lines",
    "overheard", "scratchings", "witnessLines", "titleCard", "firstMoments",
    "openingLines", "salutation", "signoff", "flavor", "examples", "template",
    "welcomeSign", "tagline", "story", "deedPhrase", "short", "body",
    "loved", "liked", "neutral", "disliked", "hated", "wary", "charmed",
    "investigating", "withChildren", "noChildren", "canSayOnceInked",
    "notebookPencil", "notebookInk",
}

# Words that would put intimacy on screen or in public text. Fix the line;
# never add an exception here. Matched as whole words, case-insensitive.
BANNED = [
    r"sex", r"sexy", r"sexual(ly)?", r"naked", r"nude", r"nudity", r"orgasm\w*",
    r"erotic\w*", r"intercourse", r"make love", r"making love", r"made love",
    r"slept with", r"sleep(s|ing)? with", r"hook(ed|ing)? up", r"aroused",
    r"arousal", r"undress\w*", r"lust\w*", r"seduc\w*", r"foreplay", r"horny",
    r"condoms?", r"porn\w*", r"genital\w*", r"breasts?", r"in bed together",
    r"one-night stand", r"booty call", r"bedroom eyes",
]
BANNED_RE = re.compile(r"\b(" + "|".join(BANNED) + r")\b", re.IGNORECASE)
TOKEN_RE = re.compile(r"\{([A-Za-z_]+)\}")
YEAR_RE = re.compile(r"\b(1[89]\d\d|20\d\d)\b")
ID_RE = re.compile(r"^[a-z][a-z0-9_]*$")

errors = []
SLOT_RE = re.compile(r"\[\[([a-z_]+)\]\]")
SLOTS = {"body", "epitaph", "scratching", "opening", "closing", "signoff",
         "salutation", "job", "headline", "children", "cause", "clauses"}
PUBLIC_KEYS = {"description", "envelope", "playerReactions", "name", "title"}


def err(file, path, msg):
    errors.append(f"{file}: {path}: {msg}")


def walk(file, node, path="", key=None):
    if isinstance(node, dict):
        if "id" in node and isinstance(node["id"], str) and not ID_RE.match(node["id"]):
            err(file, path, f"id '{node['id']}' is not lowercase snake_case")
        if "factKind" in node and node["factKind"] not in FACT_KINDS:
            err(file, path, f"unknown factKind '{node['factKind']}'")
        requested_ok = (file == "legacy_templates" and node.get("simStatus") == "needs_sim"
                        and node.get("recordKind") in REQUESTED_RECORD_KINDS)
        if "recordKind" in node and isinstance(node["recordKind"], str) and node["recordKind"] not in RECORD_KINDS and not requested_ok:
            err(file, path, f"unknown recordKind '{node['recordKind']}'")
        for k in ("effects", "success", "fail", "effectsOnFire"):
            eff = node.get(k)
            if isinstance(eff, dict) and isinstance(eff.get("effects"), dict):
                eff = eff["effects"]
            TEXT_KEYS = {"text", "resultText", "failReply", "reply", "lines", "actor", "note", "notes"}
            if isinstance(eff, dict) and k != "effects" and any(x in TEXT_KEYS for x in eff) and not any(x in EFFECT_KEYS for x in eff):
                continue  # a success/fail block that holds text, not effects
            if isinstance(eff, dict):
                for ek in eff:
                    if ek not in EFFECT_KEYS:
                        err(file, path + "." + k, f"unknown effect key '{ek}'")
        for k, v in node.items():
            walk(file, v, f"{path}.{k}" if path else k, k)
    elif isinstance(node, list):
        ids = [x["id"] for x in node if isinstance(x, dict) and isinstance(x.get("id"), str)]
        dupes = {i for i in ids if ids.count(i) > 1}
        for d in sorted(dupes):
            err(file, path, f"duplicate id '{d}'")
        for i, v in enumerate(node):
            walk(file, v, f"{path}[{i}]", key)
    elif isinstance(node, str):
        m = BANNED_RE.search(node)
        if m:
            err(file, path, f"rating: '{m.group(0)}' in \"{node[:80]}\"")
        for tok in TOKEN_RE.findall(node):
            if tok not in TOKENS:
                err(file, path, f"unknown token {{{tok}}}")
        for slot in SLOT_RE.findall(node):
            if slot not in SLOTS:
                err(file, path, f"unknown [[{slot}]] slot")
        if key in PLAYER_KEYS and re.search(r"suicid", node, re.I):
            if not re.search(r"by suicide", node, re.I) or re.search(r"committ\w* suicide|kill\w* (him|her|them)sel", node, re.I):
                err(file, path, f"suicide wording: say 'died by suicide', never a method: \"{node[:80]}\"")
        if key in PUBLIC_KEYS and YEAR_RE.search(node):
            err(file, path, f"numeric year in shown text: \"{node[:80]}\"")
        if key in PLAYER_KEYS or (file == "town" and key in ("description", "geography", "folkVersion", "officialVersion")):
            if len(node) > 220:
                err(file, path, f"player line is {len(node)} chars (max 220)")
            if YEAR_RE.search(node):
                err(file, path, f"numeric year in player text: \"{node[:80]}\"")


def main():
    quiet = "--quiet" in sys.argv
    data = {}
    for stem in FILES:
        p = ROOT / f"{stem}.json"
        if not p.exists():
            err(stem, "", "file missing")
            continue
        try:
            d = json.loads(p.read_text(encoding="utf-8"))
        except json.JSONDecodeError as e:
            err(stem, "", f"not strict JSON: {e}")
            continue
        data[stem] = d
        if d.get("schema") != f"its-history/narrative/{stem}@1":
            err(stem, "schema", f"expected its-history/narrative/{stem}@1, got {d.get('schema')!r}")
        if d.get("credit") != "Apoth/TP":
            err(stem, "credit", "credit must read exactly Apoth/TP")
        walk(stem, d)
        seen = {}
        def collect(n, path=""):
            if isinstance(n, dict):
                i = n.get("id")
                if isinstance(i, str):
                    if i in seen:
                        err(stem, path, f"id '{i}' also used at {seen[i]} (ids are unique per file)")
                    else:
                        seen[i] = path
                for k, v in n.items():
                    collect(v, f"{path}.{k}" if path else k)
            elif isinstance(n, list):
                for j, v in enumerate(n):
                    collect(v, f"{path}[{j}]")
        collect(d)

    # Beats: cross-check against the Gameplay studio's data.
    beats = data.get("beats")
    gp_path = ROOT.parent / "Gameplay" / "gameplay.json"
    if beats and not gp_path.exists():
        err("beats", "", "Data/Gameplay/gameplay.json is missing, so beats can't be checked")
    elif beats:
        gp = json.loads(gp_path.read_text(encoding="utf-8"))
        decks = {l["workplace"] for l in gp.get("ladders", [])}
        moods = {m["id"] for m in gp.get("moodlets", [])}
        miles = {m["id"] for m in gp.get("milestones", [])}
        dare_labels = {}
        for dd in gp.get("dares", []):
            dare_labels.setdefault(dd["place"], []).append(dd.get("label", ""))
        landmark_ids = {l["id"] for l in data.get("town", {}).get("landmarks", [])}
        num = lambda v: isinstance(v, (int, float)) and not isinstance(v, bool)
        seen_decks = set()
        for d in beats.get("decks", []):
            seen_decks.add(d["deck"])
            if d["deck"] not in decks:
                err("beats", d["deck"], "deck is not a gameplay.json ladders workplace")
            for c in d.get("cards", []):
                cid = c.get("id", "?")
                if not c.get("text"):
                    err("beats", cid, "card has no text")
                if d["deck"] == "School":
                    if c.get("stage") not in ("child", "adolescent"):
                        err("beats", cid, "school cards need stage child or adolescent")
                elif "stage" in c:
                    err("beats", cid, "only school cards take a stage")
                if "pastLife" in c and not isinstance(c["pastLife"], bool):
                    err("beats", cid, "pastLife must be true or false")
                lo, hi = c.get("minLevel", 1), c.get("maxLevel", 5)
                if not (isinstance(lo, int) and isinstance(hi, int) and 1 <= lo <= hi <= 5):
                    err("beats", cid, "minLevel/maxLevel must be whole numbers with 1 <= min <= max <= 5")
                if not 2 <= len(c.get("choices", [])) <= 3:
                    err("beats", cid, "a beat needs 2 or 3 choices")
                for ch in c.get("choices", []):
                    for k in ("label", "result"):
                        if not isinstance(ch.get(k), str) or not ch.get(k).strip():
                            err("beats", cid, f"a choice has no {k}")
                    perf = ch.get("performance")
                    if not num(perf):
                        err("beats", cid, "a choice needs a numeric performance")
                    elif not -0.06 <= perf <= 0.08:
                        err("beats", cid, "performance outside -0.06..0.08")
                    if ch.get("moodlet") and ch["moodlet"] not in moods:
                        err("beats", cid, f"moodlet '{ch['moodlet']}' not in gameplay.json")
        for w in decks - seen_decks:
            err("beats", w, "workplace has no beat deck")
        # Gameplay never repeats a card within 8 played days, so every band needs 9 first-life cards.
        for d in beats.get("decks", []):
            fresh = [c for c in d.get("cards", []) if not c.get("pastLife")]
            if d["deck"] == "School":
                bands = [(st, [c for c in fresh if c.get("stage") == st]) for st in ("child", "adolescent")]
            else:
                bands = [(f"level {n}", [c for c in fresh if c.get("minLevel", 1) <= n <= c.get("maxLevel", 5)])
                         for n in range(1, 6)]
            for band, cards in bands:
                if len(cards) < 9:
                    err("beats", d["deck"], f"{band} has {len(cards)} first-life cards; needs 9 so none repeats within 8 days")
        for m in miles - {m["id"] for m in beats.get("milestones", [])}:
            err("beats", m, "milestone has no scene text")
        for m in beats.get("milestones", []):
            if m.get("gameplayPending") and m["id"] in miles:
                err("beats", m["id"], "gameplay.json has this milestone now: remove gameplayPending")
            if m["id"] not in miles and not m.get("gameplayPending"):
                err("beats", m["id"], "not a gameplay.json milestone")
        gp_ch = {c["stage"]: c["title"] for c in gp.get("chapters", [])}
        nar_ch = {c["stage"]: c["title"] for c in beats.get("chapters", [])}
        if gp_ch != nar_ch:
            err("beats", "chapters", "stages or titles differ from gameplay.json chapters")
        for dp in beats.get("darePlaces", []):
            if dp["place"] not in dare_labels:
                err("beats", dp["place"], "not a gameplay.json dare place")
            elif not dp.get("labelOverride") and any(re.search(r"train|rail|trestle", l, re.I) for l in dare_labels[dp["place"]]):
                err("beats", dp["place"], "Marrow Falls has no railway: give a labelOverride")
            if dp.get("landmark") and dp["landmark"] not in landmark_ids:
                err("beats", dp["place"], f"landmark '{dp['landmark']}' not in town.json")
        for pl in set(dare_labels) - {dp["place"] for dp in beats.get("darePlaces", [])}:
            err("beats", pl, "dare place has no name")

    # Cross-references.
    ach = {a["id"]: a for a in data.get("achievements", {}).get("achievements", [])}
    names = {a["name"] for a in ach.values()}
    for a in ach.values():
        if len(a.get("description", "")) > 110:
            err("achievements", a["id"], "description over 110 chars")
        if not a.get("name"):
            err("achievements", a["id"], "missing name")
        grant = a.get("grant")
        if grant is None:
            continue
        if not isinstance(grant, list) or not grant:
            err("achievements", a["id"], "grant must be a non-empty list of rules")
            continue
        for r in grant:
            if not isinstance(r, dict) or set(r) - {"hook", "when"}:
                err("achievements", a["id"], "grant rule has keys other than hook/when")
                continue
            if r.get("hook") not in GRANT_HOOKS:
                err("achievements", a["id"], f"grant hook '{r.get('hook')}' not one of {sorted(GRANT_HOOKS)}")
            w = r.get("when")
            if not isinstance(w, list) or not w or not all(isinstance(c, str) and c.strip() for c in w):
                err("achievements", a["id"], "grant 'when' must be a non-empty list of condition strings")
            elif any(re.search(r"[+*/]|[A-Za-z_)\]]\s*-\s*[A-Za-z_(]", c) for c in w):
                err("achievements", a["id"], "grant conditions can't do arithmetic; use 'or'")
    for required in ["Extinction", "Your Own Father", "Your Own Mother", "Your Own Heir",
                     "Your Own Grandchild", "Dead Letter", "Haunting", "Here Lies Me",
                     "Wrong About Me", "Old Soul", "Home Again", "Unmarked", "Dynasty",
                     "Legend", "Ghost Town", "Ordinary Life"]:
        if ach and required not in names:
            err("achievements", "", f"bible achievement '{required}' missing")
    if ach:
        multi = sum(1 for a in ach.values() if a.get("multiLife"))
        if multi * 3 < len(ach):
            err("achievements", "", f"only {multi}/{len(ach)} need more than one life (bible: at least a third)")

    loops = data.get("causal_loops", {}).get("loops", [])
    loop_ids = {l["id"] for l in loops}
    for l in loops:
        a = l.get("achievement")
        if a and a not in ach:
            err("causal_loops", l["id"], f"achievement '{a}' not in achievements.json")

    town = data.get("town", {})
    landmarks = {l["id"] for l in town.get("landmarks", [])}
    for leg in town.get("legends", {}).get("items", []):
        for h in leg.get("hints", []):
            if h not in loop_ids and h not in ach and h != "rare_events":
                err("town", leg["id"], f"hint '{h}' is not a loop, achievement or 'rare_events'")
    for ev in data.get("rare_events", {}).get("events", []):
        for lm in ev.get("requires", {}).get("landmarks", []):
            if lm not in landmarks:
                err("rare_events", ev["id"], f"landmark '{lm}' not in town.json")
    for ev in data.get("life_events", {}).get("events", []):
        loc = ev.get("location")
        if isinstance(loc, str) and loc not in landmarks and loc not in ("home", "any", "anywhere"):
            err("life_events", ev["id"], f"location '{loc}' not a landmark id or 'home'")

    for ev in data.get("life_events", {}).get("events", []):
        if ev.get("stage") == "Death":
            when = " ".join(ev.get("trigger", {}).get("when", []))
            if "suicide" not in when:
                err("life_events", ev["id"], "Death-stage trigger must exclude DeathKind::Suicide")

    if errors:
        print(f"{len(errors)} problem(s):")
        for e in errors:
            print("  " + e)
        return 1
    if not quiet:
        counts = {
            "landmarks": len(landmarks),
            "rare events": len(data["rare_events"]["events"]),
            "life events": len(data["life_events"]["events"]),
            "achievements": len(ach),
            "causal loops": len(loops),
            "beat cards": sum(len(d.get("cards", [])) for d in data.get("beats", {}).get("decks", [])),
        }
        print("Narrative data OK: " + ", ".join(f"{v} {k}" for k, v in counts.items()))
    return 0


if __name__ == "__main__":
    sys.exit(main())
