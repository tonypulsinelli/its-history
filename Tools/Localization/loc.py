#!/usr/bin/env python3
"""Localization tools for It's History (a game by Apoth/TP). Owner: Localization (LOC).

Python 3.8+, standard library only. One CLI, several subcommands:

  extract [--check]        Data/Narrative/*.json -> Data/Localization/StringTables/Narrative_<Stem>.csv
  pseudo  [--check]        StringTables/*.csv -> Pseudo/*.csv, and the "cases" of pseudo_vectors.json
  budgets [--update-baseline]   overflow of pseudo-expanded text vs MaxChars (ratchet: overflow_baseline.json)
  lint-code [--update-baseline] hard-coded player-facing strings in Game/Source and Libs/UI
                                (ratchet: hardcoded_baseline.json)
  check                    everything CI needs (this is what ctest runs)
  report                   markdown audit summary on stdout

Rules shared with the C++ lib (Libs/Localization) are in Docs/Studios/localization.md ("Contract"), copied in
Data/Localization/README.md. Where the contract leaves an edge open, the decision taken here is
written next to the code as "EDGE:" so the C++ side can mirror it.
"""
import argparse
import csv
import fnmatch
import io
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
CREDIT = "Apoth/TP"
HEADER = ["Key", "SourceString", "Comment", "MaxChars"]
KEY_RE = re.compile(r"^[A-Za-z0-9_.\-]+$")
COMPONENT_RE = re.compile(r"^[A-Za-z0-9_\-]+$")
ARG_NAME_RE = re.compile(r"^[A-Za-z_][A-Za-z0-9_]*$")
PLURAL_KEYS = ("zero", "one", "two", "few", "many", "other")
BLOCK_KINDS = ("plural", "ordinal", "gender")
ARG_WEIGHT = 8  # an arg counts as 8 visible characters in the overflow check


class Paths:
    def __init__(self, repo):
        self.repo = os.path.abspath(repo)
        self.narrative = os.path.join(self.repo, "Data", "Narrative")
        self.loc = os.path.join(self.repo, "Data", "Localization")
        self.tables = os.path.join(self.loc, "StringTables")
        self.pseudo = os.path.join(self.loc, "Pseudo")
        self.rules = os.path.join(self.loc, "extract_rules.json")
        self.vectors = os.path.join(self.loc, "pseudo_vectors.json")
        self.budgets = os.path.join(self.loc, "budgets.json")
        self.overflow_baseline = os.path.join(self.loc, "overflow_baseline.json")
        self.hardcoded_baseline = os.path.join(self.loc, "hardcoded_baseline.json")
        self.hardcoded_ignore = os.path.join(self.loc, "hardcoded_ignore.json")
        self.glossary = os.path.join(self.loc, "glossary.json")
        # English tables other studios write directly in our CSV format (UI-28: Libs/UI/Strings/UI_<Area>.csv).
        self.source_tables = [os.path.join(self.repo, "Libs", "UI", "Strings")]


def rel(paths, p):
    return os.path.relpath(p, paths.repo).replace(os.sep, "/")


def load_json(p):
    with open(p, "r", encoding="utf-8") as f:
        return json.load(f)


def dump_json(obj):
    return json.dumps(obj, indent=2, ensure_ascii=False) + "\n"


def write_text(p, text):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def read_text(p):
    with open(p, "r", encoding="utf-8", newline="") as f:
        return f.read()


# ---------------------------------------------------------------------------
# Text format (UE FText::Format subset): parser shared by pseudo, lengths, checks
# ---------------------------------------------------------------------------
#
# Grammar, as implemented (the C++ lib must match it):
#   * Escapes: a backtick followed by one of  {  }  |  `  is that literal character.
#     EDGE: inside a quoted form text, `" is also an escape (a literal quote).
#     EDGE: a backtick followed by anything else (or at the end) is a literal backtick.
#   * {name} is an arg: everything up to the next '}' is the name, copied verbatim.
#     EDGE: a '{' with no later '}' is a literal '{' (and an error for 'check').
#     EDGE: a stray '}' or an unescaped '|' outside a block is literal text (an error for 'check').
#   * Right after an arg, "|plural(", "|ordinal(" or "|gender(" (exact, lower case) opens a block.
#     Anything else after the arg ('|foo(') is literal text.
#   * Block forms are separated by ',' and the block ends at ')'.
#     plural/ordinal forms are KEY=TEXT (KEY is letters and spaces before '='); gender forms are TEXT.
#     EDGE: a form text starting with '"' is quoted: it runs to the next unescaped '"'; whatever
#     follows the closing quote up to ',' or ')' is kept verbatim and is neither pseudo'd nor counted.
#     Unquoted form text runs to the next unescaped ',' or ')'. Form texts may hold {args} and
#     nested blocks, but a nested block must be in a quoted form (an error for 'check'), because
#     Unreal splits an unquoted form at its first ','. Whitespace inside form texts is form text (visible, counted).
#     EDGE: an unterminated block (no ')') ends at the end of the string (an error for 'check').


class Lit:
    __slots__ = ("raw", "ch")

    def __init__(self, raw, ch):
        self.raw = raw  # source spelling ("a" or "`{")
        self.ch = ch    # the visible character

    @property
    def escaped(self):
        return self.raw != self.ch


class Arg:
    __slots__ = ("name",)

    def __init__(self, name):
        self.name = name


class Form:
    __slots__ = ("key", "quoted", "body", "trail")

    def __init__(self, key, quoted, body, trail):
        self.key = key        # raw "one=" (with any spaces) or "" for gender
        self.quoted = quoted  # True if the text was written "..."
        self.body = body      # list of nodes
        self.trail = trail    # raw text between a closing quote and the next ',' / ')'


class Block:
    __slots__ = ("arg", "kind", "forms", "closed")

    def __init__(self, arg, kind):
        self.arg = arg
        self.kind = kind
        self.forms = []
        self.closed = False


def _parse_nodes(s, i, stops, escapes, errors):
    nodes = []
    n = len(s)
    while i < n:
        c = s[i]
        if c in stops:
            return nodes, i
        if c == "`":
            if i + 1 < n and s[i + 1] in escapes:
                nodes.append(Lit(s[i:i + 2], s[i + 1]))
                i += 2
            else:
                nodes.append(Lit("`", "`"))
                i += 1
            continue
        if c == "{":
            j = s.find("}", i + 1)
            if j < 0:
                errors.append("unbalanced '{' at %d" % i)
                nodes.append(Lit("{", "{"))
                i += 1
                continue
            name = s[i + 1:j]
            if not ARG_NAME_RE.match(name):
                errors.append("bad arg name {%s}" % name)
            i = j + 1
            kind = None
            for k in BLOCK_KINDS:
                if s.startswith("|" + k + "(", i):
                    kind = k
                    break
            if kind is None:
                nodes.append(Arg(name))
                continue
            i += len(kind) + 2
            blk, i = _parse_block(s, i, name, kind, errors)
            nodes.append(blk)
            continue
        if c == "}":
            errors.append("unbalanced '}' at %d" % i)
        elif c == "|":
            errors.append("unescaped '|' at %d" % i)
        nodes.append(Lit(c, c))
        i += 1
    return nodes, i


def _parse_block(s, i, arg, kind, errors):
    blk = Block(arg, kind)
    n = len(s)
    form_esc = "{}|`"
    while True:
        if i >= n:
            errors.append("unterminated |%s( block for {%s}" % (kind, arg))
            return blk, i
        key = ""
        if kind != "gender":
            j = i
            while j < n and (s[j].isalpha() or s[j] == " "):
                j += 1
            if j < n and s[j] == "=":
                key = s[i:j + 1]
                i = j + 1
        if i < n and s[i] == '"':
            body, i = _parse_nodes(s, i + 1, '"', form_esc + '"', errors)
            if i >= n:
                errors.append("unterminated quoted form in {%s}" % arg)
                blk.forms.append(Form(key, True, body, ""))
                return blk, i
            i += 1  # closing quote
            j = i
            while j < n and s[j] not in ",)":
                j += 1
            trail = s[i:j]
            i = j
            blk.forms.append(Form(key, True, body, trail))
        else:
            body, i = _parse_nodes(s, i, ",)", form_esc, errors)
            # UE reads an unquoted form up to the next ',' or ')', so a nested block there splits
            # the outer block in Unreal. Nested blocks must sit in a quoted form.
            if any(isinstance(nd, Block) for nd in body):
                errors.append("nested |%s( in an unquoted form of {%s}: quote the form" % (
                    next(nd.kind for nd in body if isinstance(nd, Block)), arg))
            blk.forms.append(Form(key, False, body, ""))
        if kind != "gender" and not key:
            errors.append("|%s( form without a key (one=, other=...) in {%s}: quote forms that hold ','" % (kind, arg))
        if i >= n:
            errors.append("unterminated |%s( block for {%s}" % (kind, arg))
            return blk, i
        if s[i] == ",":
            i += 1
            continue
        # ')'
        blk.closed = True
        return blk, i + 1


def parse(s, errors=None):
    if errors is None:
        errors = []
    nodes, _ = _parse_nodes(s, 0, "", "{}|`", errors)
    return nodes


def render(nodes, lit_fn=None):
    """Re-emit nodes. lit_fn(list_of_Lit) -> str transforms runs of literal text."""
    out = []
    run = []

    def flush():
        if run:
            out.append(lit_fn(run) if lit_fn else "".join(x.raw for x in run))
            del run[:]

    for nd in nodes:
        if isinstance(nd, Lit):
            run.append(nd)
            continue
        flush()
        if isinstance(nd, Arg):
            out.append("{" + nd.name + "}")
        else:
            out.append("{" + nd.arg + "}|" + nd.kind + "(")
            for k, f in enumerate(nd.forms):
                if k:
                    out.append(",")
                out.append(f.key)
                if f.quoted:
                    out.append('"' + render(f.body, lit_fn) + '"' + f.trail)
                else:
                    out.append(render(f.body, lit_fn))
            if nd.closed:
                out.append(")")
    flush()
    return "".join(out)


def visible_length(nodes, arg_weight=0):
    """Visible code points; args count arg_weight; a block counts its longest form."""
    total = 0
    for nd in nodes:
        if isinstance(nd, Lit):
            total += 1
        elif isinstance(nd, Arg):
            total += arg_weight
        else:
            total += max([visible_length(f.body, arg_weight) for f in nd.forms] or [0])
    return total


def iter_args(nodes):
    for nd in nodes:
        if isinstance(nd, Arg):
            yield nd.name
        elif isinstance(nd, Block):
            yield nd.arg
            for f in nd.forms:
                for a in iter_args(f.body):
                    yield a


def iter_blocks(nodes):
    for nd in nodes:
        if isinstance(nd, Block):
            yield nd
            for f in nd.forms:
                for b in iter_blocks(f.body):
                    yield b


def format_errors(s):
    """Everything 'check' rejects in a SourceString."""
    errors = []
    nodes = parse(s, errors)
    for b in iter_blocks(nodes):
        if b.kind in ("plural", "ordinal"):
            keys = []
            for f in b.forms:
                k = f.key.strip().rstrip("=").strip()
                if not f.key:
                    errors.append("{%s}|%s form without KEY=" % (b.arg, b.kind))
                elif k not in PLURAL_KEYS:
                    errors.append("{%s}|%s unknown form '%s'" % (b.arg, b.kind, k))
                keys.append(k)
            if "other" not in keys:
                errors.append("{%s}|%s has no 'other' form" % (b.arg, b.kind))
            if len(set(keys)) != len(keys):
                errors.append("{%s}|%s repeats a form" % (b.arg, b.kind))
        elif len(b.forms) != 3:
            errors.append("{%s}|gender needs 3 forms (masculine,feminine,neuter), has %d" % (b.arg, len(b.forms)))
    if CREDIT in s:
        errors.append("contains the credit '%s' (use {credit})" % CREDIT)
    return errors


# ---------------------------------------------------------------------------
# Pseudo-localization
# ---------------------------------------------------------------------------
#
# 1. Wrap in "[" ... "]".
# 2. Map ASCII letters of literal text (not args, not block syntax, not plural keys) with the
#    pseudo_vectors.json "map". Escaped characters ("`{") are copied as written.
# 3. Pad: L = visible length of the SOURCE in code points, args excluded, each block counted as
#    its longest form (recursively). Tildes = ceil(L*0.4) if L <= 20 else ceil(L*0.3), computed
#    with integers: (4L+9)//10 and (3L+9)//10. They go just before the closing "]".
#    EDGE: an escape ("`{") counts as 1; "Apoth/TP" counts as its 8 characters; L=0 gives "[]".
# 4. Block syntax, args, keys, quotes and separators are copied verbatim; form texts are pseudo'd
#    (without their own brackets or padding).
# 5. "Apoth/TP" in literal text is left untouched. EDGE: it is matched inside one run of literal
#    characters, on the visible characters; a run is split by args and blocks.


def load_pseudo_map(paths):
    return load_json(paths.vectors)["map"]


def pad_count(L):
    return (4 * L + 9) // 10 if L <= 20 else (3 * L + 9) // 10


def _pseudo_run(run, cmap):
    vis = "".join(x.ch for x in run)
    keep = [False] * len(run)
    start = vis.find(CREDIT)
    while start >= 0:
        for k in range(start, start + len(CREDIT)):
            keep[k] = True
        start = vis.find(CREDIT, start + len(CREDIT))
    out = []
    for k, x in enumerate(run):
        if x.escaped or keep[k]:
            out.append(x.raw)
        else:
            out.append(cmap.get(x.ch, x.ch))
    return "".join(out)


def pseudo(s, cmap):
    nodes = parse(s)
    body = render(nodes, lambda run: _pseudo_run(run, cmap))
    return "[" + body + "~" * pad_count(visible_length(nodes)) + "]"


def expanded_length(s):
    """Pseudo-expanded visible length for budgets: args 8, longest forms, brackets and tildes."""
    nodes = parse(s)
    return visible_length(nodes, ARG_WEIGHT) + 2 + pad_count(visible_length(nodes))


# ---------------------------------------------------------------------------
# CSV (Unreal string table): Key,SourceString,Comment,MaxChars; UTF-8, LF, RFC 4180 quoting
# ---------------------------------------------------------------------------


def csv_field(v):
    v = "" if v is None else str(v)
    if any(c in v for c in ',"\r\n'):
        return '"' + v.replace('"', '""') + '"'
    return v


def write_csv_text(rows):
    lines = [",".join(HEADER)]
    for r in rows:
        lines.append(",".join(csv_field(r[h]) for h in HEADER))
    return "\n".join(lines) + "\n"


def read_csv_text(text):
    """Returns (header, rows as dicts, errors)."""
    errors = []
    if text.startswith("﻿"):
        errors.append("has a UTF-8 BOM")
        text = text[1:]
    if "\r" in text:
        errors.append("has CR line endings (LF only)")
    reader = csv.reader(io.StringIO(text, newline=""))
    all_rows = list(reader)
    if not all_rows:
        return [], [], errors + ["empty file"]
    header = all_rows[0]
    rows = []
    for k, r in enumerate(all_rows[1:], 2):
        if len(r) != len(header):
            errors.append("record %d has %d fields, header has %d" % (k, len(r), len(header)))
            continue
        rows.append(dict(zip(header, r)))
    return header, rows, errors


# ---------------------------------------------------------------------------
# Extraction
# ---------------------------------------------------------------------------

SEG_RE = re.compile(r"^([A-Za-z0-9_]+|\*|\*\*)(?:\[([^\]]*)\])?$")


def parse_text_path(path):
    segs = []
    for part in path.split("."):
        m = SEG_RE.match(part)
        if not m:
            raise ValueError("bad path segment %r in %r" % (part, path))
        key, arr = m.group(1), m.group(2)
        if key == "**":
            raise ValueError("'**' is only for internal patterns: %r" % path)
        segs.append((key, None if arr is None else arr))
    return segs


def generic_of_text_path(path):
    out = []
    for key, arr in parse_text_path(path):
        out.append(key)
        if arr is not None:
            out.append("[]")
    return out


def generic_pattern(path):
    out = []
    for part in path.split("."):
        if part.endswith("[]"):
            out.append(part[:-2])
            out.append("[]")
        else:
            out.append(part)
    return out


def match_generic(pattern, segs):
    """fnmatch per segment; '**' matches any number of segments."""
    if not pattern:
        return not segs
    p = pattern[0]
    if p == "**":
        for k in range(len(segs) + 1):
            if match_generic(pattern[1:], segs[k:]):
                return True
        return False
    if not segs:
        return False
    if p == "[]" or segs[0] == "[]":
        ok = p == segs[0]
    else:
        ok = fnmatch.fnmatchcase(segs[0], p)
    return ok and match_generic(pattern[1:], segs[1:])


def string_leaves(obj, segs=()):
    """(generic path segments, value) for every string in obj."""
    if isinstance(obj, dict):
        for k, v in obj.items():
            for x in string_leaves(v, segs + (k,)):
                yield x
    elif isinstance(obj, list):
        for v in obj:
            for x in string_leaves(v, segs + ("[]",)):
                yield x
    elif isinstance(obj, str):
        yield list(segs), obj


class ExtractError(Exception):
    pass


def walk_text(data, segs, skip_re, on_leaf, comps=(), ctx=(), errs=None):
    """Follow a text path; on_leaf(components, value, variant_index_or_None, ancestors)."""
    if not segs:
        if isinstance(data, str):
            on_leaf(list(comps), data, None, ctx)
        elif isinstance(data, list) and all(isinstance(x, str) for x in data):
            for k, v in enumerate(data):
                on_leaf(list(comps) + ["v%d" % k], v, k, ctx)
        return
    if not isinstance(data, dict):
        return
    key, arr = segs[0]
    if key == "*":
        items = [(k, v) for k, v in data.items() if not skip_re.match(k)]
    else:
        items = [(key, data[key])] if key in data else []
    for k, v in items:
        if arr is None:
            walk_text(v, segs[1:], skip_re, on_leaf, comps + (k,), ctx, errs)
            continue
        if not isinstance(v, list):
            continue
        base = comps if arr == "~" else comps + (k,)
        for idx, el in enumerate(v):
            if not isinstance(el, dict):
                errs.append("%s: element %d is not an object" % (".".join(base), idx))
                continue
            if arr == "#":
                comp = str(idx)
            elif arr == "~":
                comp = None
            else:
                comp = None
                for fld in arr.split("|"):
                    if isinstance(el.get(fld), str) and el.get(fld):
                        comp = el[fld]
                        break
                if comp is None:
                    errs.append("%s[%d]: no id field among %s" % (".".join(base), idx, arr))
                    continue
            nb = base if comp is None else base + (comp,)
            walk_text(el, segs[1:], skip_re, on_leaf, nb, ctx + (el,), errs)


PRONOUN_TOKENS = ("he_she", "He_She", "him_her", "his_her", "His_Her")
TOKEN_RE = re.compile(r"\{([A-Za-z_][A-Za-z0-9_]*)\}|\[\[([A-Za-z_][A-Za-z0-9_]*)\]\]")


def convert_text(s, pronouns):
    """Narrative text -> contract format. Returns (format string, set of slot names)."""
    out = []
    i = 0
    n = len(s)
    while i < n:
        if s.startswith(CREDIT, i):
            out.append("{credit}")
            i += len(CREDIT)
            continue
        m = TOKEN_RE.match(s, i)
        if m:
            if m.group(1) is not None:
                tok = m.group(1)
                out.append(pronouns.get(tok, "{" + tok + "}"))
            else:
                out.append("{slot_" + m.group(2) + "}")
            i = m.end()
            continue
        c = s[i]
        if c in "{}|`":
            out.append("`" + c)
        else:
            out.append(c)
        i += 1
    return "".join(out)


def table_rows_for_file(paths, rules, frule):
    """Extract one Narrative file. Returns (rows, errors, notes)."""
    errors = []
    src = os.path.join(paths.narrative, frule["file"])
    data = load_json(src)
    skip_re = re.compile(rules.get("wildcardSkipKeys", "^$"))
    skip_values = [re.compile(x) for x in frule.get("skipValues", [])]
    pronouns = rules["pronounTokens"]
    glossary = rules["args"]
    roles_field = frule.get("tokenRolesField")
    rows = {}
    positional = []
    bad_rules = set()

    for rule in frule["text"]:
        segs = parse_text_path(rule["path"])
        hits = [0]

        def on_leaf(comps, value, variant, ctx, rule=rule, hits=hits):
            if value.strip() == "":
                return
            if any(rx.search(value) for rx in skip_values):
                return
            if "keyParts" in rule:
                kp = rule["keyParts"]
                if (not isinstance(kp, list) or not kp
                        or not all(isinstance(i, int) and not isinstance(i, bool) and 0 <= i < len(comps) for i in kp)):
                    if ("keyParts", rule["path"]) not in bad_rules:
                        bad_rules.add(("keyParts", rule["path"]))
                        errors.append("%s: keyParts must be a non-empty list of component indexes below %d"
                                      % (rule["path"], len(comps)))
                    return
                # The key is chosen components only, so a dotted id ("fact.wedding") can be the whole key:
                # SIM-27 TextRef templateId "Narrative_SimFallbacks/<id>" names the row by its id alone.
                key = ".".join(comps[i] for i in rule["keyParts"])
                if not re.match(r"^[A-Za-z0-9_-]+(\.[A-Za-z0-9_-]+)*$", key):
                    errors.append("%s: key %r has characters outside [A-Za-z0-9_.-]" % (rule["path"], key))
                    return
            else:
                for c in comps:
                    if not COMPONENT_RE.match(c):
                        errors.append("%s: key component %r has characters outside [A-Za-z0-9_-]" % (rule["path"], c))
                        return
                key = ".".join(comps)
            hits[0] += 1
            text = convert_text(value, pronouns)
            roles = {}
            if roles_field:
                for anc in ctx:
                    if isinstance(anc.get(roles_field), dict):
                        roles = anc[roles_field]
            comment = build_comment(frule["file"], rule, text, variant, glossary, roles)
            if key in rows:
                errors.append("%s: duplicate key %s" % (frule["file"], key))
            rows[key] = {"Key": key, "SourceString": text, "Comment": comment, "MaxChars": ""}

        walk_text(data, segs, skip_re, on_leaf, errs=errors)
        if hits[0] == 0:
            errors.append("%s: text rule %r matched nothing (stale rule?)" % (frule["file"], rule["path"]))
        if "[#]" in rule["path"]:
            positional.append(rule["path"])

    # Every string must be classified as text or internal.
    text_generic = [generic_of_text_path(r["path"]) for r in frule["text"]]
    internal = [generic_pattern(p) for p in rules.get("internalEverywhere", []) + frule.get("internal", [])]
    unclassified = {}
    for segs, _v in string_leaves(data):
        if any(match_generic(t, segs) or match_generic(t + ["[]"], segs) for t in text_generic):
            continue
        if any(match_generic(p, segs) for p in internal):
            continue
        unclassified.setdefault(".".join(segs).replace(".[]", "[]"), 0)
        unclassified[".".join(segs).replace(".[]", "[]")] += 1
    for p in sorted(unclassified):
        errors.append("%s: string field %s is not classified (add it to text or internal in extract_rules.json)" % (frule["file"], p))
    return [rows[k] for k in sorted(rows)], errors, positional


def build_comment(fname, rule, text, variant, glossary, roles):
    parts = [rule.get("context", "").strip()]
    if variant is not None:
        parts.append("Variant %d: the game picks one variant at random; each must stand alone." % variant)
    args = []
    for a in iter_args(parse(text)):
        if a not in args:
            args.append(a)
    descs = []
    for a in args:
        if a.startswith("slot_"):
            d = "filled by the game with a %s line from this table" % a[5:]
        else:
            d = glossary.get(a, "")
            role = roles.get(a)
            if a == "subject_g":
                role = next((roles[t] for t in PRONOUN_TOKENS if isinstance(roles.get(t), str)), None)
            if isinstance(role, str) and role:
                d = "%s (in this interaction: %s)" % (d, role) if d else role
        descs.append("{%s}: %s" % (a, d or "see Data/Narrative/SCHEMA.md"))
    if descs:
        parts.append("Args: " + "; ".join(descs) + ".")
    if any(a == "subject_g" for a in args):
        parts.append("Pronoun forms are masculine,feminine,neuter (they).")
    parts.append("Source: Data/Narrative/%s %s." % (fname, rule["path"]))
    return " ".join(p for p in parts if p)


def table_file(paths, table, pseudo_dir=False):
    return os.path.join(paths.pseudo if pseudo_dir else paths.tables, table + ".csv")


def extract_all(paths):
    """Returns ({table: csv text}, errors, positional rule list)."""
    rules = load_json(paths.rules)
    budgets = load_budgets(paths)
    out = {}
    errors = []
    positional = []
    bad_rules = set()
    listed = set()
    for frule in rules["files"]:
        listed.add(frule["file"])
        rows, errs, pos = table_rows_for_file(paths, rules, frule)
        errors.extend(errs)
        positional.extend("%s %s" % (frule["file"], p) for p in pos)
        for r in rows:
            mc = max_chars_for(budgets, frule["table"], r["Key"])
            r["MaxChars"] = "" if mc is None else str(mc)
        out[frule["table"]] = write_csv_text(rows)
    for table, text, errs in source_tables(paths, budgets):
        errors.extend(errs)
        if text is None:
            continue
        if table in out:
            errors.append("%s: table id clashes with another table" % table)
            continue
        out[table] = text
    skipped = set(rules.get("skippedFiles", {}))
    for root, _dirs, files in os.walk(paths.narrative):
        for f in files:
            relp = os.path.relpath(os.path.join(root, f), paths.narrative).replace(os.sep, "/")
            if relp.endswith(".json") and relp not in listed and relp not in skipped:
                errors.append("Data/Narrative/%s is not in extract_rules.json (files or skippedFiles)" % relp)
    return out, errors, positional


def source_tables(paths, budgets):
    """Tables another studio owns in our CSV format: read, check, default empty MaxChars from budgets.json,
    and re-emit canonically. The owner's English is never changed. Yields (table, csv text, errors)."""
    for folder in getattr(paths, "source_tables", []):
        if not os.path.isdir(folder):
            continue
        rel = os.path.relpath(folder, paths.repo).replace(os.sep, "/")
        for f in sorted(os.listdir(folder)):
            if not f.endswith(".csv"):
                continue
            table = f[:-4]
            errs = []
            if not re.match(r"^[A-Za-z][A-Za-z0-9_]*$", table):
                yield table, None, ["%s/%s: table file name must be letters, digits and _" % (rel, f)]
                continue
            header, rows, cerr = read_csv_text(read_text(os.path.join(folder, f)))
            errs += ["%s/%s: %s" % (rel, f, e) for e in cerr]
            if header != list(HEADER):
                errs.append("%s/%s: header must be %s" % (rel, f, ",".join(HEADER)))
                yield table, None, errs
                continue
            for r in rows:
                if not r.get("MaxChars"):
                    mc = max_chars_for(budgets, table, r["Key"])
                    r["MaxChars"] = "" if mc is None else str(mc)
            yield table, write_csv_text(sorted(rows, key=lambda r: r["Key"])), errs


def compare_outputs(expected, folder, label):
    """Stale-output check. expected: {table: text}. Returns list of problems."""
    probs = []
    for table, text in sorted(expected.items()):
        p = os.path.join(folder, table + ".csv")
        if not os.path.exists(p):
            probs.append("%s: %s.csv is missing" % (label, table))
        elif read_text(p) != text:
            probs.append("%s: %s.csv is stale" % (label, table))
    if os.path.isdir(folder):
        for f in sorted(os.listdir(folder)):
            if f.endswith(".csv") and f[:-4] not in expected:
                probs.append("%s: %s has no source table (delete it)" % (label, f))
    return probs


def write_outputs(expected, folder):
    os.makedirs(folder, exist_ok=True)
    for f in os.listdir(folder):
        if f.endswith(".csv") and f[:-4] not in expected:
            os.remove(os.path.join(folder, f))
    for table, text in sorted(expected.items()):
        write_text(os.path.join(folder, table + ".csv"), text)


def cmd_extract(paths, args):
    out, errors, positional = extract_all(paths)
    for e in errors:
        print("ERROR " + e)
    if errors:
        return 1
    if args.check:
        probs = compare_outputs(out, paths.tables, "extract")
        for p in probs:
            print("STALE " + p)
        if probs:
            print("Run: python3 Tools/Localization/loc.py extract && python3 Tools/Localization/loc.py pseudo")
            return 1
        print("extract: %d tables up to date" % len(out))
        return 0
    write_outputs(out, paths.tables)
    nrows = sum(len(read_csv_text(t)[1]) for t in out.values())
    print("extract: wrote %d tables (%d rows) to %s" % (len(out), nrows, rel(paths, paths.tables)))
    return 0


# ---------------------------------------------------------------------------
# Tables on disk
# ---------------------------------------------------------------------------


def load_tables(paths, folder=None):
    """{table: rows}; raises nothing, returns (tables, errors)."""
    folder = folder or paths.tables
    tables = {}
    errors = []
    if not os.path.isdir(folder):
        return tables, ["%s is missing" % rel(paths, folder)]
    for f in sorted(os.listdir(folder)):
        if not f.endswith(".csv"):
            continue
        header, rows, errs = read_csv_text(read_text(os.path.join(folder, f)))
        for e in errs:
            errors.append("%s: %s" % (f, e))
        if header != HEADER:
            errors.append("%s: header is %s, expected %s" % (f, ",".join(header), ",".join(HEADER)))
        tables[f[:-4]] = rows
    return tables, errors


def validate_table(name, rows, check_sorted=True):
    errors = []
    seen = set()
    prev = None
    for r in rows:
        k = r.get("Key", "")
        where = "%s %s" % (name, k)
        if not KEY_RE.match(k):
            errors.append("%s: key has characters outside [A-Za-z0-9_.-]" % where)
        if k in seen:
            errors.append("%s: duplicate key" % where)
        seen.add(k)
        if check_sorted and prev is not None and k < prev:
            errors.append("%s: rows are not sorted by key" % where)
        prev = k
        mc = r.get("MaxChars", "")
        if mc and not mc.isdigit():
            errors.append("%s: MaxChars %r is not a number" % (where, mc))
        for e in format_errors(r.get("SourceString", "")):
            errors.append("%s: %s" % (where, e))
    return errors


# ---------------------------------------------------------------------------
# Pseudo command
# ---------------------------------------------------------------------------

VECTOR_SOURCES = [
    "",
    "Hello",
    "Rest in peace",
    "It's History",
    "Press any key to be born.",
    "WELCOME TO MARROW FALLS. Drive slow, we know your mother.",
    "The Marrow River drops twenty-six feet over the Falls, and the town has argued about the Falls ever since.",
    "{name}",
    "Killed by {other}.",
    "{first} married {other_first}. St. Agnes, Saturday.",
    "{name}, {age}, DIES",
    "{subject_g}|gender(He,She,They) died by suicide.",
    "I knew {name}. {subject_g}|gender(He,She,They) {deed}, and never once mentioned it after.",
    "Beloved by all who knew {subject_g}|gender(him,her,them)",
    "{subject_g}|gender(\"He, at last\",\"She, at last\",\"They, at last\") rests.",
    "{n}|plural(one=One year later.,other={n} years later.)",
    "{gap}|plural(zero=No time at all.,one=A year later. {first} is still here.,other=\"{gap} years later, and {first} is gone.\")",
    "{children_count}|plural(one=\"one child, {child}\",other=\"{children_count} children, among them {child}\")",
    "You finished {n}|ordinal(one=st,two=nd,few=rd,other=th).",
    "{n}|plural(one=\"one {subject_g}|gender(son,daughter,child)\",other=\"{n} {subject_g}|gender(sons,daughters,children)\")",
    "Braces `{like this`} and a pipe `| and a backtick ``.",
    "`{name`} is not an arg.",
    "Café au lait, naïve über straße — 日本",
    "Été à Marrow Falls",
    "A game by {credit}",
    "A game by Apoth/TP",
    "It's History. A game by Apoth/TP.",
    "Apoth/TP",
    "TOWN OF MARROW FALLS / REGISTER OF BIRTHS\n{slot_body}\n{slot_clerkNote}",
    "Exactly twenty chars",
    "Exactly twenty-one c.",
    "a \"quoted\" word, and a comma",
    "A stray } and | pipe, then an {unclosed brace",
    "{n}|plural(one=one,other=many",
]


def build_vectors(paths):
    cmap = load_pseudo_map(paths)
    return [{"source": s, "expected": pseudo(s, cmap)} for s in VECTOR_SOURCES]


def pseudo_tables(paths, tables):
    cmap = load_pseudo_map(paths)
    out = {}
    for name, rows in sorted(tables.items()):
        prow = []
        for r in rows:
            prow.append({"Key": r["Key"], "SourceString": pseudo(r["SourceString"], cmap),
                         "Comment": r["Comment"], "MaxChars": r["MaxChars"]})
        out[name] = write_csv_text(prow)
    return out


def vectors_text(paths):
    doc = load_json(paths.vectors)
    doc["cases"] = build_vectors(paths)
    return dump_json(doc)


def cmd_pseudo(paths, args):
    tables, errors = load_tables(paths)
    for e in errors:
        print("ERROR " + e)
    if errors:
        return 1
    out = pseudo_tables(paths, tables)
    vt = vectors_text(paths)
    if args.check:
        probs = compare_outputs(out, paths.pseudo, "pseudo")
        if read_text(paths.vectors) != vt:
            probs.append("pseudo: pseudo_vectors.json cases are stale")
        for p in probs:
            print("STALE " + p)
        if probs:
            print("Run: python3 Tools/Localization/loc.py pseudo")
            return 1
        print("pseudo: %d tables and %d vectors up to date" % (len(out), len(VECTOR_SOURCES)))
        return 0
    write_outputs(out, paths.pseudo)
    write_text(paths.vectors, vt)
    print("pseudo: wrote %d tables to %s and %d cases to %s" % (
        len(out), rel(paths, paths.pseudo), len(VECTOR_SOURCES), rel(paths, paths.vectors)))
    return 0


# ---------------------------------------------------------------------------
# Budgets and overflow
# ---------------------------------------------------------------------------


def load_budgets(paths):
    if not os.path.exists(paths.budgets):
        return {"tables": {}, "default": None}
    return load_json(paths.budgets)


def max_chars_for(budgets, table, key):
    """First matching rule of the table, then of '*', then the default."""
    for scope in (table, "*"):
        for rule in budgets.get("tables", {}).get(scope, []):
            if fnmatch.fnmatchcase(key, rule["keys"]):
                return rule["maxChars"]
    return budgets.get("default")


def compute_overflows(tables):
    over = []
    for name, rows in sorted(tables.items()):
        for r in rows:
            mc = r.get("MaxChars", "")
            if not mc.isdigit():
                continue
            n = expanded_length(r["SourceString"])
            if n > int(mc):
                over.append({"table": name, "key": r["Key"], "length": n, "limit": int(mc)})
    return over


def overflow_baseline_text(over):
    doc = {
        "schema": "its-history/localization/overflow_baseline@1",
        "credit": CREDIT,
        "notes": "Rows whose pseudo-expanded length (args count 8, longest plural/gender form, brackets and padding) already exceeded MaxChars when the ratchet started. 'loc.py check' fails only on rows not listed here. Shrink this list, never grow it by hand: python3 Tools/Localization/loc.py budgets --update-baseline.",
        "count": len(over),
        "rows": [{"table": o["table"], "key": o["key"], "length": o["length"], "limit": o["limit"]} for o in over],
    }
    return dump_json(doc)


def overflow_ratchet(paths, tables):
    """Returns (new overflows, fixed baseline entries, all overflows)."""
    over = compute_overflows(tables)
    base = set()
    if os.path.exists(paths.overflow_baseline):
        for r in load_json(paths.overflow_baseline).get("rows", []):
            base.add((r["table"], r["key"]))
    new = [o for o in over if (o["table"], o["key"]) not in base]
    now = set((o["table"], o["key"]) for o in over)
    fixed = sorted(b for b in base if b not in now)
    return new, fixed, over


def cmd_budgets(paths, args):
    tables, errors = load_tables(paths)
    for e in errors:
        print("ERROR " + e)
    if errors:
        return 1
    new, fixed, over = overflow_ratchet(paths, tables)
    by_table = {}
    for o in over:
        by_table[o["table"]] = by_table.get(o["table"], 0) + 1
    print("overflow: %d rows over MaxChars when pseudo-expanded (%d in baseline, %d new)" % (
        len(over), len(over) - len(new), len(new)))
    for t in sorted(by_table):
        print("  %-32s %d" % (t, by_table[t]))
    if args.update_baseline:
        write_text(paths.overflow_baseline, overflow_baseline_text(over))
        print("overflow: wrote %s (%d rows)" % (rel(paths, paths.overflow_baseline), len(over)))
        return 0
    for o in new:
        print("NEW OVERFLOW %s %s: %d > %d" % (o["table"], o["key"], o["length"], o["limit"]))
    if fixed:
        print("overflow: %d baseline rows now fit; shrink the baseline with --update-baseline" % len(fixed))
    if args.verbose:
        for o in over:
            print("  %s %s: %d > %d" % (o["table"], o["key"], o["length"], o["limit"]))
    return 1 if new else 0


# ---------------------------------------------------------------------------
# lint-code: hard-coded player-facing strings in C++
# ---------------------------------------------------------------------------

LINT_ROOTS = ("Game/Source", "Libs/UI")
TEST_PATH_RE = re.compile(r"(^|/)(Tests?|Testing|Specs?)/|Tests?\.(h|cpp)$|Spec\.(h|cpp)$|(^|/)ItsHistoryQA/")
IGNORE_CONTEXT_RE = re.compile(
    r"\b(UE_LOG|UE_CLOG|ensureMsgf|ensureAlwaysMsgf|checkf|verifyf|check|printf|fprintf|snprintf|sprintf|puts|"
    r"std::cerr|std::cout|std::clog|CHECK|REQUIRE|assert|static_assert|UE_LOGFMT|"
    r"FAutoConsoleCommand\w*|FAutoConsoleVariable\w*|TAutoConsoleVariable|RegisterConsoleCommand|"
    r"RegisterConsoleVariable|IConsoleManager|FConsoleCommand\w*)\b")
PRINTF_SPEC_RE = re.compile(r"%[-+ #0]*\d*(?:\.\d+)?(?:hh|h|ll|l|L|z|j|t)?[diouxXeEfgGcspn%]")


class CppLiteral:
    __slots__ = ("start", "end", "line", "text")

    def __init__(self, start, end, line, text):
        self.start, self.end, self.line, self.text = start, end, line, text


def lex_cpp(src):
    """Returns (sanitized code, literals). Sanitized: comments and literal bodies blanked,
    lengths and newlines kept, so offsets line up. Adjacent literals are merged."""
    out = list(src)
    lits = []
    i, n, line = 0, len(src), 1

    def blank(a, b):
        for k in range(a, b):
            if out[k] != "\n":
                out[k] = " "

    while i < n:
        c = src[i]
        if c == "\n":
            line += 1
            i += 1
        elif src.startswith("//", i):
            j = src.find("\n", i)
            j = n if j < 0 else j
            blank(i, j)
            i = j
        elif src.startswith("/*", i):
            j = src.find("*/", i + 2)
            j = n if j < 0 else j + 2
            line += src.count("\n", i, j)
            blank(i, j)
            i = j
        elif c == "'" and not (i > 0 and (src[i - 1].isalnum() and src[i - 1] not in "LuU8")):
            j = i + 1
            while j < n and src[j] != "'" and src[j] != "\n":
                j += 2 if src[j] == "\\" else 1
            blank(i + 1, min(j, n))
            i = j + 1
        elif c == '"':
            # raw string? look back for R, LR, u8R ...
            k = i - 1
            if k >= 0 and src[k] == "R" and (k == 0 or not (src[k - 1].isalnum() or src[k - 1] == "_") or src[k - 1] in "Lu8U"):
                m = re.match(r'"([^()\\\s]{0,16})\(', src[i:])
                if m:
                    delim = ")" + m.group(1) + '"'
                    j = src.find(delim, i + m.end())
                    j = n if j < 0 else j
                    text = src[i + m.end():j]
                    end = min(n, j + len(delim))
                    lits.append(CppLiteral(i, end, line, text))
                    line += src.count("\n", i, end)
                    blank(i + 1, end - 1)
                    i = end
                    continue
            j = i + 1
            buf = []
            while j < n and src[j] != '"':
                if src[j] == "\\" and j + 1 < n:
                    buf.append(src[j:j + 2])
                    j += 2
                    continue
                if src[j] == "\n":
                    break
                buf.append(src[j])
                j += 1
            lits.append(CppLiteral(i, min(j + 1, n), line, "".join(buf)))
            blank(i + 1, min(j, n))
            i = j + 1
        else:
            i += 1
    code = "".join(out)
    merged = []
    for L in lits:
        if merged and code[merged[-1].end:L.start].strip() == "":
            prev = merged[-1]
            merged[-1] = CppLiteral(prev.start, L.end, prev.line, prev.text + L.text)
        else:
            merged.append(L)
    return code, merged


def unescape_c(s):
    return re.sub(r"\\(.)", lambda m: {"n": "\n", "t": "\t", "r": "\r", "0": "\0", '"': '"', "\\": "\\", "'": "'"}.get(m.group(1), m.group(1)), s)


def fingerprint(s):
    """The literal as written (escapes kept, so "\\n" stays visible), whitespace collapsed."""
    return " ".join(s.split())


def call_ranges(code, name_re):
    """(start, open_paren, close_paren) for each call to a name matching name_re."""
    res = []
    for m in name_re.finditer(code):
        j = m.end()
        while j < len(code) and code[j] in " \t\r\n":
            j += 1
        if j >= len(code) or code[j] != "(":
            continue
        depth = 0
        k = j
        while k < len(code):
            if code[k] == "(":
                depth += 1
            elif code[k] == ")":
                depth -= 1
                if depth == 0:
                    break
            k += 1
        res.append((m.start(), j, k))
    return res


def statement_context(code, pos):
    a = max(code.rfind(";", 0, pos), code.rfind("{", 0, pos), code.rfind("}", 0, pos))
    return code[a + 1:pos]


def line_of(code, pos):
    return code.count("\n", 0, pos) + 1


def is_preprocessor(code, pos):
    ls = code.rfind("\n", 0, pos) + 1
    return code[ls:pos].lstrip().startswith("#")


FROMSTRING_RE = re.compile(r"\bFText\s*::\s*FromString\b")
CULTUREINV_RE = re.compile(r"\bFText\s*::\s*AsCultureInvariant\b")
INVTEXT_RE = re.compile(r"\bINVTEXT\b")
LOCTEXT_RE = re.compile(r"\bLOCTEXT\b")
NSLOCTEXT_RE = re.compile(r"\bNSLOCTEXT\b")
LOCNS_RE = re.compile(r'^[ \t]*#[ \t]*define[ \t]+LOCTEXT_NAMESPACE[ \t]+"([^"]*)"', re.M)


def has_letter(s):
    return any(ch.isalpha() for ch in s)


def looks_like_prose(text):
    v = unescape_c(text)
    if " " not in v and "\n" not in v:
        return False
    stripped = PRINTF_SPEC_RE.sub("", v)
    if not has_letter(stripped):
        return False
    if re.match(r"^\s*ih[._]\w", v):  # console command / cvar
        return False
    return True


def lint_file(relpath, src):
    """Returns (hits, loctext entries). hit = dict(path, kind, text, line)."""
    code, lits = lex_cpp(src)
    hits = []
    loc = []
    in_ui_lib = relpath.startswith("Libs/UI/")
    flagged = set()

    def ctx_ignored(pos):
        return bool(IGNORE_CONTEXT_RE.search(statement_context(code, pos)))

    def lits_in(a, b):
        return [L for L in lits if a < L.start < b]

    for kind, rx in (("FText::FromString", FROMSTRING_RE), ("FText::AsCultureInvariant", CULTUREINV_RE),
                     ("INVTEXT", INVTEXT_RE)):
        for start, op, cl in call_ranges(code, rx):
            if is_preprocessor(code, start) or ctx_ignored(start):
                continue
            inner = lits_in(op, cl)
            direct = code[op + 1:cl].strip()
            for L in inner:
                # the whole argument is this literal (maybe in TEXT()) -> always a hit;
                # a literal deeper inside (ternary, Printf format, Join separator) -> a hit if it has words
                lit_only = re.fullmatch(r'(TEXT\s*\(\s*)?"\s*"(\s*\))?', re.sub(r'"[^"\n]*"', '""', direct))
                words = has_letter(PRINTF_SPEC_RE.sub("", unescape_c(L.text)))
                if lit_only or words:
                    hits.append({"path": relpath, "kind": kind, "text": fingerprint(L.text), "line": L.line})
                    flagged.add(L.start)
    for start, op, cl in call_ranges(code, LOCTEXT_RE):
        if is_preprocessor(code, start):
            continue
        inner = lits_in(op, cl)
        if len(inner) >= 2:
            nss = [m for m in LOCNS_RE.finditer(src) if m.start() < start]
            ns = nss[-1].group(1) if nss else ""
            loc.append({"path": relpath, "ns": ns, "key": inner[0].text, "text": inner[1].text, "line": inner[0].line})
    for start, op, cl in call_ranges(code, NSLOCTEXT_RE):
        if is_preprocessor(code, start):
            continue
        inner = lits_in(op, cl)
        if len(inner) >= 3:
            loc.append({"path": relpath, "ns": inner[0].text, "key": inner[1].text, "text": inner[2].text, "line": inner[0].line})
    if in_ui_lib:
        for L in lits:
            if L.start in flagged or is_preprocessor(code, L.start) or ctx_ignored(L.start):
                continue
            if looks_like_prose(L.text):
                hits.append({"path": relpath, "kind": "std::string prose", "text": fingerprint(L.text), "line": L.line})
    return hits, loc


def lint_sources(paths):
    files = []
    for root in LINT_ROOTS:
        base = os.path.join(paths.repo, root)
        for dp, _dn, fn in os.walk(base):
            for f in fn:
                if f.endswith((".h", ".cpp")):
                    rp = os.path.relpath(os.path.join(dp, f), paths.repo).replace(os.sep, "/")
                    if not TEST_PATH_RE.search(rp):
                        files.append(rp)
    hits, loc = [], []
    for rp in sorted(files):
        with open(os.path.join(paths.repo, rp), "r", encoding="utf-8", errors="replace") as fh:
            h, l = lint_file(rp, fh.read())
        hits.extend(h)
        loc.extend(l)
    ignore = load_hardcoded_ignore(paths)
    hits = [h for h in hits if (h["path"], h["text"]) not in ignore]
    return files, hits, loc


def load_hardcoded_ignore(paths):
    """Literals that are never shown to a player (filter word lists, parse tokens, font names, developer
    errors). Each entry names its file, its exact text and why; reviewed like code."""
    if not os.path.exists(paths.hardcoded_ignore):
        return set()
    out = set()
    for group in load_json(paths.hardcoded_ignore).get("groups", []):
        for t in group["texts"]:
            out.add((group["path"], t))
    return out


def count_hits(hits):
    counts = {}
    for h in hits:
        k = (h["path"], h["kind"], h["text"])
        counts[k] = counts.get(k, 0) + 1
    return counts


def hardcoded_baseline_text(hits, conflicts):
    counts = count_hits(hits)
    entries = [{"path": p, "kind": k, "text": t, "count": c} for (p, k, t), c in sorted(counts.items())]
    doc = {
        "schema": "its-history/localization/hardcoded_baseline@1",
        "credit": CREDIT,
        "notes": "Hard-coded player-facing strings in Game/Source and Libs/UI that existed when the ratchet started. Fingerprint = the literal's text with whitespace collapsed (no line numbers). 'loc.py check' fails on a fingerprint not listed for its file, or one that appears more often than 'count'. Fix strings by moving them to string tables or LOCTEXT, then shrink this file: python3 Tools/Localization/loc.py lint-code --update-baseline.",
        "total": len(hits),
        "entries": entries,
        "loctextCollisions": [{"ns": c["ns"], "key": c["key"], "files": sorted(set(w.rsplit(":", 1)[0] for w in c["where"]))} for c in conflicts],
    }
    return dump_json(doc)


def loctext_collisions(loc):
    by_ns = {}
    for e in loc:
        by_ns.setdefault(e["ns"], set()).add(e["path"])
    shared = {ns: sorted(p) for ns, p in by_ns.items() if len(p) > 1}
    by_key = {}
    for e in loc:
        by_key.setdefault((e["ns"], e["key"]), []).append(e)
    conflicts = []
    for (ns, key), es in sorted(by_key.items()):
        texts = sorted(set(x["text"] for x in es))
        if len(texts) > 1:
            conflicts.append({"ns": ns, "key": key, "texts": texts,
                              "where": sorted(set("%s:%d" % (x["path"], x["line"]) for x in es))})
    return shared, conflicts


def known_collisions(paths):
    if not os.path.exists(paths.hardcoded_baseline):
        return set()
    return set((c["ns"], c["key"]) for c in load_json(paths.hardcoded_baseline).get("loctextCollisions", []))


def lint_ratchet(paths, hits):
    base = {}
    if os.path.exists(paths.hardcoded_baseline):
        for e in load_json(paths.hardcoded_baseline).get("entries", []):
            base[(e["path"], e["kind"], e["text"])] = e["count"]
    new = []
    counts = count_hits(hits)
    for k, c in sorted(counts.items()):
        if c > base.get(k, 0):
            new.append((k, c - base.get(k, 0)))
    fixed = sum(max(0, c - counts.get(k, 0)) for k, c in base.items())
    return new, fixed


def cmd_lint_code(paths, args):
    files, hits, loc = lint_sources(paths)
    by_file = {}
    for h in hits:
        by_file[h["path"]] = by_file.get(h["path"], 0) + 1
    loc_by_file = {}
    for e in loc:
        loc_by_file[e["path"]] = loc_by_file.get(e["path"], 0) + 1
    print("lint-code: %d files scanned, %d hard-coded strings, %d LOCTEXT/NSLOCTEXT" % (len(files), len(hits), len(loc)))
    for p in sorted(set(by_file) | set(loc_by_file)):
        print("  %-64s hard-coded %4d   LOCTEXT %4d" % (p, by_file.get(p, 0), loc_by_file.get(p, 0)))
    shared, conflicts = loctext_collisions(loc)
    for ns, ps in sorted(shared.items()):
        print("LOCTEXT namespace '%s' is shared by %d files" % (ns, len(ps)))
    for c in conflicts:
        print("LOCTEXT COLLISION %s/%s has %d different texts: %s" % (c["ns"], c["key"], len(c["texts"]), ", ".join(c["where"])))
    if args.update_baseline:
        write_text(paths.hardcoded_baseline, hardcoded_baseline_text(hits, conflicts))
        print("lint-code: wrote %s (%d strings)" % (rel(paths, paths.hardcoded_baseline), len(hits)))
        return 0
    new, fixed = lint_ratchet(paths, hits)
    for (p, kind, text), extra in new:
        lines = [h["line"] for h in hits if (h["path"], h["kind"], h["text"]) == (p, kind, text)]
        print("NEW HARD-CODED %s:%s %s %r (+%d)" % (p, ",".join(map(str, lines)), kind, text, extra))
    if fixed:
        print("lint-code: %d baseline strings are gone; shrink the baseline with --update-baseline" % fixed)
    known = known_collisions(paths)
    rc = 1 if new else 0
    if any((c["ns"], c["key"]) not in known for c in conflicts):
        print("lint-code: new LOCTEXT collisions (same namespace and key, different text)")
        rc = 1
    return rc


# ---------------------------------------------------------------------------
# check
# ---------------------------------------------------------------------------


# ---------------------------------------------------------------------------
# sim text ids (SIM-27): every row id the sim names must exist in its table
# ---------------------------------------------------------------------------

SIM_FALLBACK_ID_RE = re.compile(r"^(fact|record|epitaph)\.[A-Za-z0-9_]+$")
# Literals of that shape in Sim/ that are record fields a life event tests (NarrativeEvents.cpp), not rows.
# Every other such literal is a row id, wherever it sits (ternary branch, helper return, variable).
SIM_ID_NOT_ROWS = {"record.kind", "record.author", "record.subject", "record.defaced", "record.mentionsPastSelf"}
TABLE_REF_RE = re.compile(r"^(Narrative_[A-Za-z]+)/(.*)$")


def sim_text_refs(paths):
    """Yields (relpath, line, table, key, exact) for each string-table row the sim names in Sim/.
    exact=False is a prefix the code finishes at run time ("Narrative_X/" + id)."""
    root = os.path.join(paths.repo, "Sim")
    for dirpath, dirs, names in os.walk(root):
        dirs.sort()
        for nm in sorted(names):
            if not nm.endswith((".cpp", ".h")):
                continue
            full = os.path.join(dirpath, nm)
            relp = rel(paths, full)
            code, lits = lex_cpp(read_text(full))
            for lit in lits:
                tail = code[lit.end:lit.end + 40].lstrip()
                m = TABLE_REF_RE.match(lit.text)
                if m:
                    key = m.group(2)
                    # "Narrative_X/" + id, or a bare prefix used to test a ref: a prefix, not a row
                    exact = not tail.startswith("+") and key != "" and not key.endswith(".")
                    yield relp, lit.line, m.group(1), key, exact
                elif SIM_FALLBACK_ID_RE.match(lit.text) and lit.text not in SIM_ID_NOT_ROWS:
                    yield relp, lit.line, "Narrative_SimFallbacks", lit.text, True


def sim_omen_ids(paths):
    """Omen ids in the sim's default config; Fate.cpp turns each into a Narrative_RareEvents row."""
    p = os.path.join(paths.repo, "Config", "defaults.json")
    if not os.path.exists(p):
        return []
    found = []

    def walk(o):
        if isinstance(o, dict):
            for k, v in o.items():
                if k == "omenPool" and isinstance(v, list):
                    found.extend(x.get("id", "") for x in v if isinstance(x, dict))
                else:
                    walk(v)
        elif isinstance(o, list):
            for v in o:
                walk(v)
    walk(load_json(p))
    return found


def check_sim_ids(paths, tables):
    errs = []
    keys = {name: {r["Key"] for r in rows} for name, rows in tables.items()}
    for relp, line, table, key, exact in sim_text_refs(paths):
        have = keys.get(table)
        if have is None:
            errs.append("sim ids: %s:%d names table %s, which does not exist" % (relp, line, table))
        elif exact and key not in have:
            errs.append("sim ids: %s:%d names %s/%s, which is not a row" % (relp, line, table, key))
        elif not exact and not any(k.startswith(key) for k in have):
            errs.append("sim ids: %s:%d builds %s/%s..., and no row starts that way" % (relp, line, table, key))
    rare = keys.get("Narrative_RareEvents", set())
    for oid in sim_omen_ids(paths):
        k = "almanacOmens.omens.%s.almanac" % oid
        if k not in rare:
            errs.append("sim ids: omen %r in Config/defaults.json has no Narrative_RareEvents row %s" % (oid, k))
    return errs


def cmd_check(paths, args):
    fails = []
    # Drift caused by other studios (Narrative text, new code strings) only warns unless --strict,
    # so another studio's local-ci never fails on Localization's data. LOC runs --strict.
    warns = []
    print("== extract --check")
    out, errors, _pos = extract_all(paths)
    for e in errors:
        print("ERROR " + e)
    warns += errors
    probs = compare_outputs(out, paths.tables, "extract")
    for p in probs:
        print("STALE " + p)
    warns += probs

    print("== validate string tables")
    tables, terr = load_tables(paths)
    for name, rows in sorted(tables.items()):
        terr += validate_table(name, rows)
    for e in terr:
        print("ERROR " + e)
    fails += terr
    nrows = sum(len(r) for r in tables.values())
    print("%d tables, %d rows" % (len(tables), nrows))

    print("== pseudo --check")
    if tables:
        pout = pseudo_tables(paths, tables)
        pp = compare_outputs(pout, paths.pseudo, "pseudo")
        if read_text(paths.vectors) != vectors_text(paths):
            pp.append("pseudo: pseudo_vectors.json cases are stale")
        cmap = load_pseudo_map(paths)
        for case in load_json(paths.vectors).get("cases", []):
            if pseudo(case["source"], cmap) != case["expected"]:
                pp.append("pseudo: vector %r does not reproduce" % case["source"])
        for p in pp:
            print("STALE " + p)
        fails += pp

    print("== sim text ids")
    serr = check_sim_ids(paths, tables)
    for e in serr:
        print("ERROR " + e)
    print("%d problems" % len(serr))
    warns += serr

    print("== glossary")
    gerr = check_glossary(paths, tables)
    for e in gerr:
        print("ERROR " + e)
    fails += gerr

    print("== overflow ratchet")
    new, fixed, over = overflow_ratchet(paths, tables)
    print("%d rows overflow when pseudo-expanded (%d baseline, %d new)" % (len(over), len(over) - len(new), len(new)))
    for o in new:
        msg = "NEW OVERFLOW %s %s: %d > %d" % (o["table"], o["key"], o["length"], o["limit"])
        print(msg)
        warns.append(msg)
    if fixed:
        print("note: %d baseline rows now fit (python3 Tools/Localization/loc.py budgets --update-baseline)" % len(fixed))

    print("== lint-code ratchet")
    files, hits, loc = lint_sources(paths)
    lnew, lfixed = lint_ratchet(paths, hits)
    shared, conflicts = loctext_collisions(loc)
    print("%d files, %d hard-coded strings (%d new), %d LOCTEXT" % (len(files), len(hits), sum(x for _k, x in lnew), len(loc)))
    for (p, kind, text), extra in lnew:
        msg = "NEW HARD-CODED %s %s %r (+%d)" % (p, kind, text, extra)
        print(msg)
        warns.append(msg)
    known = known_collisions(paths)
    for c in conflicts:
        msg = "LOCTEXT COLLISION %s/%s: %s" % (c["ns"], c["key"], ", ".join(c["where"]))
        if (c["ns"], c["key"]) in known:
            print("known " + msg)
        else:
            print("NEW " + msg)
            warns.append(msg)
    if lfixed:
        print("note: %d baseline strings are gone (python3 Tools/Localization/loc.py lint-code --update-baseline)" % lfixed)

    print("== result")
    if warns and getattr(args, "strict", False):
        fails += warns
    elif warns:
        print("loc check WARNING: %d drift items from other studios' changes (not a failure here;"
              " Localization re-baselines with: loc.py extract && loc.py pseudo && loc.py budgets"
              " --update-baseline && loc.py lint-code --update-baseline, then loc.py check --strict)" % len(warns))
    if fails:
        print("loc check FAILED: %d problems" % len(fails))
        return 1
    print("loc check passed")
    return 0


# ---------------------------------------------------------------------------
# glossary (Data/Localization/glossary.json; the C++ checker applies it to translations)
# ---------------------------------------------------------------------------

GLOSSARY_SCHEMA = "its-history/localization/glossary@1"
GLOSSARY_KINDS = ("doNotTranslate", "translateConsistently", "properNoun")


def glossary_forms(term):
    """The term and its extra forms, each without a leading 'The ' (as Libs/Localization matches them)."""
    out = []
    for f in [term["term"]] + list(term.get("forms", [])):
        out.append(f[4:] if f.startswith("The ") and len(f) > 4 else f)
    return out


def contains_term(text, form):
    """Whole-word, case-sensitive match (ASCII letters/digits are word bytes), like containsTerm() in C++."""
    at = text.find(form)
    while at != -1:
        end = at + len(form)
        before = text[at - 1] if at > 0 else ""
        after = text[end] if end < len(text) else ""
        if not (before.isascii() and before.isalnum()) and not (after.isascii() and after.isalnum()):
            return True
        at = text.find(form, at + 1)
    return False


def validate_glossary(doc):
    """Schema errors of a glossary document (list of strings)."""
    errs = []
    if not isinstance(doc, dict):
        return ["glossary: not a JSON object"]
    if doc.get("schema") != GLOSSARY_SCHEMA:
        errs.append("glossary: schema must be %r" % GLOSSARY_SCHEMA)
    if doc.get("credit") != CREDIT:
        errs.append("glossary: credit must be %r" % CREDIT)
    terms = doc.get("terms")
    if not isinstance(terms, list) or not terms:
        return errs + ["glossary: terms must be a non-empty array"]
    ids, words = set(), set()
    for i, t in enumerate(terms):
        where = "glossary: terms[%d]" % i
        if not isinstance(t, dict):
            errs.append(where + " is not an object")
            continue
        tid = t.get("id")
        if not isinstance(tid, str) or not tid.strip():
            errs.append(where + " has no id")
        elif tid in ids:
            errs.append("glossary: duplicate id %r" % tid)
        else:
            ids.add(tid)
            where = "glossary: %s" % tid
        for k in ("term", "definition", "note"):
            if not isinstance(t.get(k), str) or not t.get(k).strip():
                errs.append(where + " needs a non-empty %r" % k)
        if t.get("kind") not in GLOSSARY_KINDS:
            errs.append(where + " kind must be one of " + ", ".join(GLOSSARY_KINDS))
        forms = t.get("forms", [])
        if not isinstance(forms, list) or not all(isinstance(f, str) and f.strip() for f in forms):
            errs.append(where + " forms must be an array of non-empty strings")
        if isinstance(t.get("term"), str):
            if t["term"] in words:
                errs.append(where + " duplicate term %r" % t["term"])
            words.add(t["term"])
        extra = set(t) - {"id", "term", "kind", "definition", "note", "forms"}
        if extra:
            errs.append(where + " unknown field(s) " + ", ".join(sorted(extra)))
    if not any(isinstance(t, dict) and t.get("term") == CREDIT and t.get("kind") == "doNotTranslate" for t in terms):
        errs.append("glossary: %r must be a doNotTranslate term" % CREDIT)
    return errs


def glossary_vs_tables(doc, tables, cmap):
    """doNotTranslate terms that occur in English rows must survive pseudo-localization verbatim,
    or the pseudo build would already show them 'translated'. Returns (errors, uses per id)."""
    errs, uses = [], {}
    dnt = [t for t in doc.get("terms", []) if isinstance(t, dict) and t.get("kind") == "doNotTranslate"]
    for name, rows in sorted(tables.items()):
        for r in rows:
            src = r["SourceString"]
            for t in dnt:
                for f in glossary_forms(t):
                    if not contains_term(src, f):
                        continue
                    uses[t["id"]] = uses.get(t["id"], 0) + 1
                    if f not in pseudo(src, cmap):
                        errs.append("glossary: doNotTranslate %r in %s %s is altered by pseudo-localization"
                                    % (f, name, r["Key"]))
    return errs, uses


def check_glossary(paths, tables):
    if not os.path.exists(paths.glossary):
        print("no glossary.json (skipped)")
        return []
    try:
        doc = load_json(paths.glossary)
    except ValueError as e:
        return ["glossary: invalid JSON: %s" % e]
    errs = validate_glossary(doc)
    if errs:
        return errs
    cmap = load_pseudo_map(paths)
    perr, uses = glossary_vs_tables(doc, tables, cmap)
    kinds = {}
    for t in doc["terms"]:
        kinds[t["kind"]] = kinds.get(t["kind"], 0) + 1
    print("%d terms (%s); doNotTranslate in English rows: %d" % (
        len(doc["terms"]), ", ".join("%s %d" % (k, kinds.get(k, 0)) for k in GLOSSARY_KINDS), sum(uses.values())))
    return perr


# ---------------------------------------------------------------------------
# report
# ---------------------------------------------------------------------------

WORD_RE = re.compile(r"[^\W\d_]+(?:['’][^\W\d_]+)*", re.UNICODE)


def visible_text(s):
    """English visible text of a format string: literal runs plus every plural/gender form."""
    out = []

    def walk(nodes):
        for nd in nodes:
            if isinstance(nd, Lit):
                out.append(nd.ch)
            elif isinstance(nd, Arg):
                out.append(" ")
            else:
                for f in nd.forms:
                    out.append(" ")
                    walk(f.body)
    walk(parse(s))
    return "".join(out)


def word_count(s):
    nodes = parse(s)

    def longest(nodes):
        # words of the longest path (one form per block), so pronoun forms aren't counted thrice
        buf = []
        total = 0
        for nd in nodes:
            if isinstance(nd, Lit):
                buf.append(nd.ch)
            else:
                buf.append(" ")
                if isinstance(nd, Block):
                    total += max([longest(f.body) for f in nd.forms] or [0])
        return total + len(WORD_RE.findall("".join(buf)))
    return longest(nodes)


HAZARDS = [
    ("a/an before an arg", re.compile(r"(?:^|[\s\"'(])(?:[Aa]n?|AN?) \{(?!subject_g)")),
    ("possessive 's on an arg", re.compile(r"\}['’]s\b")),
    ("English plural -s on an arg", re.compile(r"\{[a-z_]+\}s\b")),
    ("number arg + plural noun (needs a plural form)", re.compile(r"\{(?:age|gap|children_count|year|born|died)\} [a-z]+s\b")),
    ("singular verb after they-form pronoun", re.compile(r"\|gender\([Hh]e,[Ss]he,[Tt]hey\) (?:is|was|has|does|isn't|wasn't|hasn't|doesn't)\b|\|gender\([Hh]e,[Ss]he,[Tt]hey\)['’]s\b")),
    ("ALL-CAPS line with name args (names are not upper-cased)", None),
    ("subject-less fragment inserted into a sentence ({deed}/{cause}/{relation})", re.compile(r"\{(?:deed|cause|relation)\}")),
    ("leading/trailing space (built by concatenation)", re.compile(r"^\s|\s$")),
    ("preposition baked in before an address/place arg", re.compile(r"\b(?:on|at|in|from|to|into) \{(?:house|place|job)\}")),
    ("composition of slots (sentence order fixed in English)", re.compile(r"\{slot_[A-Za-z]+\}.*\{slot_[A-Za-z]+\}", re.S)),
]
NAME_ARGS = ("name", "first", "surname", "other", "other_first", "child", "player")


def hazards(tables):
    found = {h[0]: [] for h in HAZARDS}
    for tname, rows in sorted(tables.items()):
        for r in rows:
            s = r["SourceString"]
            for label, rx in HAZARDS:
                if rx is None:
                    letters = [c for c in re.sub(r"\{[^}]*\}", "", visible_text(s)) if c.isalpha()]
                    if len(letters) >= 6 and all(c.isupper() for c in letters) and \
                            any("{%s}" % a in s for a in NAME_ARGS):
                        found[label].append((tname, r["Key"], s))
                elif rx.search(s):
                    found[label].append((tname, r["Key"], s))
    return found


def cmd_report(paths, args):
    tables, errors = load_tables(paths)
    rules = load_json(paths.rules)
    out = []
    w = out.append
    w("# Localization audit (tools)")
    w("")
    w("*It's History*, a game by Apoth/TP. Generated by `python3 Tools/Localization/loc.py report`.")
    w("")
    if errors:
        w("**Table errors:** %d (run `loc.py check`)." % len(errors))
        w("")
    w("## String tables")
    w("")
    w("| Table | Source | Rows | Words | Characters |")
    w("|---|---|---:|---:|---:|")
    src_of = {f["table"]: f["file"] for f in rules["files"]}
    tr = tw = tc = 0
    for name, rows in sorted(tables.items()):
        words = sum(word_count(r["SourceString"]) for r in rows)
        chars = sum(visible_length(parse(r["SourceString"])) for r in rows)
        tr += len(rows)
        tw += words
        tc += chars
        w("| %s | Data/Narrative/%s | %d | %d | %d |" % (name, src_of.get(name, "?"), len(rows), words, chars))
    w("| **Total** | | **%d** | **%d** | **%d** |" % (tr, tw, tc))
    w("")
    w("Words count the longest plural/gender form once; args are not words.")
    w("")
    new, fixed, over = overflow_ratchet(paths, tables)
    w("## Text length (pseudo-expanded vs MaxChars)")
    w("")
    w("%d rows overflow when pseudo-expanded (args count 8, longest form, brackets and padding); %d are new since the baseline." % (len(over), len(new)))
    w("")
    if over:
        byt = {}
        for o in over:
            byt.setdefault(o["table"], []).append(o)
        w("| Table | Overflowing rows | Worst (length / limit) |")
        w("|---|---:|---|")
        for t in sorted(byt):
            worst = max(byt[t], key=lambda o: o["length"] - o["limit"])
            w("| %s | %d | `%s` %d / %d |" % (t, len(byt[t]), worst["key"], worst["length"], worst["limit"]))
        w("")
    files, hits, loc = lint_sources(paths)
    lnew, _lf = lint_ratchet(paths, hits)
    w("## Hard-coded player-facing strings in C++")
    w("")
    w("%d files scanned (Game/Source, Libs/UI; tests excluded): %d hard-coded strings, %d LOCTEXT/NSLOCTEXT. %d new since the baseline." % (
        len(files), len(hits), len(loc), sum(x for _k, x in lnew)))
    w("")
    byf = {}
    for h in hits:
        byf.setdefault(h["path"], {}).setdefault(h["kind"], 0)
        byf[h["path"]][h["kind"]] += 1
    locf = {}
    for e in loc:
        locf[e["path"]] = locf.get(e["path"], 0) + 1
    w("| File | Hard-coded | Kinds | LOCTEXT |")
    w("|---|---:|---|---:|")
    for p in sorted(set(byf) | set(locf)):
        kinds = byf.get(p, {})
        w("| %s | %d | %s | %d |" % (p, sum(kinds.values()), ", ".join("%s %d" % (k, v) for k, v in sorted(kinds.items())), locf.get(p, 0)))
    w("")
    shared, conflicts = loctext_collisions(loc)
    if shared:
        w("LOCTEXT namespaces used by more than one file (fine while keys stay unique per namespace):")
        w("")
        for ns, ps in sorted(shared.items()):
            w("- `%s`: %s" % (ns, ", ".join(ps)))
        w("")
    w("LOCTEXT key collisions (same namespace and key, different text): %d." % len(conflicts))
    for c in conflicts:
        w("- `%s` / `%s`: %s" % (c["ns"], c["key"], ", ".join(c["where"])))
    w("")
    hz = hazards(tables)
    w("## Localization hazards in Data/Narrative (asks for Narrative)")
    w("")
    w("| Pattern | Rows |")
    w("|---|---:|")
    for label, _rx in HAZARDS:
        w("| %s | %d |" % (label, len(hz[label])))
    w("")
    for label, _rx in HAZARDS:
        if not hz[label]:
            continue
        w("**%s** (%d), e.g.:" % (label, len(hz[label])))
        w("")
        for t, k, s in hz[label][:4]:
            w("- `%s` `%s`: %s" % (t, k, s.replace("\n", "\\n")))
        w("")
    _o, _e, positional = extract_all(paths)
    if positional:
        w("Arrays with no id, keyed by position (ask Narrative for ids): " + "; ".join("`%s`" % p for p in positional) + ".")
        w("")
    print("\n".join(out))
    return 0


# ---------------------------------------------------------------------------


def main(argv=None):
    ap = argparse.ArgumentParser(prog="loc.py", description="It's History localization tools (Apoth/TP).")
    ap.add_argument("--repo", default=DEFAULT_REPO, help="repo root (default: two levels up from this file)")
    sub = ap.add_subparsers(dest="cmd")
    p = sub.add_parser("extract", help="Data/Narrative -> StringTables")
    p.add_argument("--check", action="store_true", help="fail if the committed CSVs are stale")
    p = sub.add_parser("pseudo", help="StringTables -> Pseudo, and pseudo_vectors.json cases")
    p.add_argument("--check", action="store_true", help="fail if the committed pseudo files are stale")
    p = sub.add_parser("budgets", help="overflow of pseudo-expanded text vs MaxChars")
    p.add_argument("--update-baseline", action="store_true")
    p.add_argument("-v", "--verbose", action="store_true")
    p = sub.add_parser("lint-code", help="hard-coded strings in Game/Source and Libs/UI")
    p.add_argument("--update-baseline", action="store_true")
    p = sub.add_parser("check", help="everything CI checks")
    p.add_argument("--strict", action="store_true",
                   help="also fail on drift from other studios (stale tables, new overflow or hard-coded strings)")
    sub.add_parser("report", help="markdown audit summary")
    args = ap.parse_args(argv)
    if not args.cmd:
        ap.print_help()
        return 2
    paths = Paths(args.repo)
    fn = {"extract": cmd_extract, "pseudo": cmd_pseudo, "budgets": cmd_budgets,
          "lint-code": cmd_lint_code, "check": cmd_check, "report": cmd_report}[args.cmd]
    return fn(paths, args)


if __name__ == "__main__":
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main())
