"""Unit tests for Tools/Localization/loc.py (It's History, a game by Apoth/TP)."""
import contextlib
import io
import json
import os
import shutil
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import loc  # noqa: E402

REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
REAL = loc.Paths(REPO)
CMAP = loc.load_pseudo_map(REAL)


def quiet(fn, *a, **k):
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        rc = fn(*a, **k)
    return rc, buf.getvalue()


class PseudoTests(unittest.TestCase):
    def test_vectors_reproduce(self):
        cases = loc.load_json(REAL.vectors)["cases"]
        self.assertGreaterEqual(len(cases), 30)
        for c in cases:
            self.assertEqual(loc.pseudo(c["source"], CMAP), c["expected"], c["source"])

    def test_vectors_cover_the_contract(self):
        srcs = [c["source"] for c in loc.load_json(REAL.vectors)["cases"]]
        self.assertIn("", srcs)
        self.assertTrue(any("|plural(" in s and s.count("{") >= 3 for s in srcs))
        self.assertTrue(any("|gender(" in s for s in srcs))
        self.assertTrue(any("|ordinal(" in s for s in srcs))
        self.assertTrue(any("`{" in s for s in srcs))
        self.assertTrue(any(any(ord(ch) > 127 for ch in s) for s in srcs))
        self.assertTrue(any("Apoth/TP" in s for s in srcs))

    def test_padding_rule(self):
        self.assertEqual(loc.pad_count(0), 0)
        self.assertEqual(loc.pad_count(5), 2)     # ceil(2.0)
        self.assertEqual(loc.pad_count(13), 6)    # ceil(5.2)
        self.assertEqual(loc.pad_count(20), 8)    # ceil(8.0)
        self.assertEqual(loc.pad_count(21), 7)    # ceil(6.3)
        self.assertEqual(loc.pad_count(100), 30)
        self.assertEqual(loc.pseudo("Hello", CMAP), "[Ĥéļļö~~]")

    def test_args_and_syntax_untouched(self):
        out = loc.pseudo("{n}|plural(one=a {x},other=b)", CMAP)
        self.assertTrue(out.startswith("[{n}|plural(one="))
        self.assertIn("{x}", out)
        self.assertIn(",other=", out)

    def test_credit_untouched(self):
        self.assertEqual(loc.pseudo("Apoth/TP", CMAP), "[Apoth/TP~~~~]")
        self.assertIn("Apoth/TP", loc.pseudo("A game by Apoth/TP.", CMAP))

    def test_longest_form_sets_length(self):
        nodes = loc.parse("{g}|gender(a,bbbb,cc)!")
        self.assertEqual(loc.visible_length(nodes), 5)
        # overflow length: args 8, longest form, brackets, padding
        self.assertEqual(loc.expanded_length("{name} {g}|gender(he,she,they) left"), 8 + 1 + 4 + 5 + 2 + loc.pad_count(10))

    def test_roundtrip_render_is_identity(self):
        tables, errors = loc.load_tables(REAL)
        self.assertEqual(errors, [])
        n = 0
        for rows in tables.values():
            for r in rows:
                self.assertEqual(loc.render(loc.parse(r["SourceString"])), r["SourceString"])
                n += 1
        for c in loc.load_json(REAL.vectors)["cases"]:
            self.assertEqual(loc.render(loc.parse(c["source"])), c["source"])
        self.assertGreater(n, 1000)


class FormatTests(unittest.TestCase):
    def test_errors(self):
        self.assertEqual(loc.format_errors("Hi {first}, `{not an arg`}"), [])
        self.assertTrue(loc.format_errors("{n}|plural(one=x)"))                # no other
        self.assertTrue(loc.format_errors("{g}|gender(he,she)"))               # 2 forms
        self.assertTrue(loc.format_errors("open { brace"))
        self.assertTrue(loc.format_errors("stray } brace"))
        self.assertTrue(loc.format_errors("a | pipe"))
        self.assertTrue(loc.format_errors("{n}|plural(one=x,other=y"))         # unterminated
        self.assertTrue(loc.format_errors("{n}|plural(won=x,other=y)"))        # bad key
        self.assertTrue(loc.format_errors("By Apoth/TP"))
        self.assertEqual(loc.format_errors('{g}|gender("a, b","c","d")'), [])

    def test_convert_text(self):
        pr = loc.load_json(REAL.rules)["pronounTokens"]
        self.assertEqual(loc.convert_text("{He_She} saw {him_her}.", pr),
                         "{subject_g}|gender(He,She,They) saw {subject_g}|gender(him,her,them).")
        self.assertEqual(loc.convert_text("[[body]] by Apoth/TP", pr), "{slot_body} by {credit}")
        self.assertEqual(loc.convert_text("a|b `c` {first}", pr), "a`|b ``c`` {first}")


class CsvTests(unittest.TestCase):
    def test_roundtrip(self):
        rows = [{"Key": "a.b", "SourceString": 'He said "hi", then\nleft', "Comment": "x,y", "MaxChars": "10"},
                {"Key": "a.c", "SourceString": "plain", "Comment": "", "MaxChars": ""}]
        text = loc.write_csv_text(rows)
        self.assertTrue(text.startswith("Key,SourceString,Comment,MaxChars\n"))
        self.assertNotIn("\r", text)
        header, back, errs = loc.read_csv_text(text)
        self.assertEqual(errs, [])
        self.assertEqual(back, rows)

    def test_validate_table(self):
        rows = [{"Key": "b", "SourceString": "x", "Comment": "", "MaxChars": ""},
                {"Key": "a", "SourceString": "x", "Comment": "", "MaxChars": ""},
                {"Key": "a", "SourceString": "x", "Comment": "", "MaxChars": "z"},
                {"Key": "bad key", "SourceString": "{g}|gender(a,b)", "Comment": "", "MaxChars": ""}]
        errs = "\n".join(loc.validate_table("T", rows))
        for needle in ("not sorted", "duplicate", "not a number", "outside", "3 forms"):
            self.assertIn(needle, errs)


RULES = {
    "schema": "x", "credit": "Apoth/TP",
    "wildcardSkipKeys": "^(notes?|id)$",
    "internalEverywhere": ["schema", "credit", "**.notes", "**.id"],
    "args": {"first": "first name of the subject"},
    "pronounTokens": {"he_she": "{subject_g}|gender(he,she,they)"},
    "skippedFiles": {},
    "files": [{
        "file": "demo.json", "table": "Narrative_Demo",
        "skipValues": ["^NOTE:"],
        "text": [
            {"path": "items[id].title", "context": "Title."},
            {"path": "items[id].lines", "context": "Lines."},
            {"path": "groups[~].cards[id].choices[#].label", "context": "Choice."},
            {"path": "banks.*", "context": "Bank."},
        ],
        "internal": ["items[].kind", "groups[].name"],
    }],
}
DEMO = {
    "schema": "s", "credit": "Apoth/TP", "notes": "dev only",
    "items": [
        {"id": "one", "title": "Hello {first}", "kind": "k", "lines": ["A", "NOTE: dev", "{he_she} left"]},
        {"id": "two", "title": "By Apoth/TP", "kind": "k"},
    ],
    "groups": [{"name": "G 1", "cards": [{"id": "c1", "choices": [{"label": "Yes"}, {"label": "No"}]}]}],
    "banks": {"notes": "skip me", "greet": ["Hi", "Yo"], "bye": "Bye"},
}


class TempRepo:
    def __init__(self, rules=RULES, demo=DEMO):
        self.root = tempfile.mkdtemp(prefix="loc_test_")
        self.paths = loc.Paths(self.root)
        os.makedirs(self.paths.narrative)
        os.makedirs(self.paths.loc)
        self.write(os.path.join(self.paths.narrative, "demo.json"), demo)
        self.write(self.paths.rules, rules)
        shutil.copy(REAL.vectors, self.paths.vectors)
        self.write(self.paths.budgets, {"default": 220, "tables": {"Narrative_Demo": [{"keys": "banks.*", "maxChars": 5}]}})
        for d in ("Game/Source/Mod/Private", "Libs/UI/Private", "Libs/UI/Tests"):
            os.makedirs(os.path.join(self.root, d))

    @staticmethod
    def write(p, obj):
        with open(p, "w", encoding="utf-8") as f:
            json.dump(obj, f, indent=2)

    def src(self, relp, text):
        with open(os.path.join(self.root, relp), "w", encoding="utf-8") as f:
            f.write(text)

    def close(self):
        shutil.rmtree(self.root)


class Args:
    check = False
    update_baseline = False
    verbose = False

    def __init__(self, **kw):
        self.__dict__.update(kw)


class ExtractTests(unittest.TestCase):
    def setUp(self):
        self.t = TempRepo()

    def tearDown(self):
        self.t.close()

    def test_rows_keys_and_determinism(self):
        rc, _ = quiet(loc.cmd_extract, self.t.paths, Args())
        self.assertEqual(rc, 0)
        p = os.path.join(self.t.paths.tables, "Narrative_Demo.csv")
        first = loc.read_text(p)
        _h, rows, _e = loc.read_csv_text(first)
        got = {r["Key"]: r for r in rows}
        self.assertEqual(sorted(got), sorted([
            "banks.bye", "banks.greet.v0", "banks.greet.v1", "cards.c1.choices.0.label", "cards.c1.choices.1.label",
            "items.one.lines.v0", "items.one.lines.v2", "items.one.title", "items.two.title"]))
        self.assertEqual(got["items.one.lines.v2"]["SourceString"], "{subject_g}|gender(he,she,they) left")
        self.assertEqual(got["items.two.title"]["SourceString"], "By {credit}")
        self.assertIn("{first}: first name of the subject", got["items.one.title"]["Comment"])
        self.assertIn("Variant 2", got["items.one.lines.v2"]["Comment"])
        self.assertEqual(got["banks.bye"]["MaxChars"], "5")
        self.assertEqual(got["items.one.title"]["MaxChars"], "220")
        self.assertNotIn("Apoth/TP", first.replace("Comment", ""))
        rc, _ = quiet(loc.cmd_extract, self.t.paths, Args())
        self.assertEqual(loc.read_text(p), first)
        rc, _ = quiet(loc.cmd_extract, self.t.paths, Args(check=True))
        self.assertEqual(rc, 0)

    def test_check_catches_drift(self):
        quiet(loc.cmd_extract, self.t.paths, Args())
        demo = json.loads(json.dumps(DEMO))
        demo["items"][0]["title"] = "Hello again {first}"
        self.t.write(os.path.join(self.t.paths.narrative, "demo.json"), demo)
        rc, out = quiet(loc.cmd_extract, self.t.paths, Args(check=True))
        self.assertEqual(rc, 1)
        self.assertIn("stale", out)

    def test_source_tables_are_copied_with_default_maxchars(self):
        os.makedirs(os.path.join(self.t.root, "Libs", "UI", "Strings"))
        self.t.src("Libs/UI/Strings/UI_Demo.csv",
                   "Key,SourceString,Comment,MaxChars\n"
                   "ui.demo.b,\"{n}|plural(one=One season,other={n} seasons)\",Cooldown,\n"
                   "ui.demo.a,Not now.,Refusal,30\n")
        rc, out = quiet(loc.cmd_extract, self.t.paths, Args())
        self.assertEqual(rc, 0, out)
        text = loc.read_text(os.path.join(self.t.paths.tables, "UI_Demo.csv"))
        _h, rows, errs = loc.read_csv_text(text)
        self.assertEqual(errs, [])
        self.assertEqual([r["Key"] for r in rows], ["ui.demo.a", "ui.demo.b"])   # sorted
        self.assertEqual(rows[0]["MaxChars"], "30")                               # owner's limit kept
        self.assertEqual(rows[1]["MaxChars"], "220")                              # empty -> budgets default
        self.assertEqual(rows[1]["SourceString"], "{n}|plural(one=One season,other={n} seasons)")
        self.t.src("Libs/UI/Strings/UI_Demo.csv", "Key,SourceString,Comment,MaxChars\nui.demo.a,Changed,Refusal,30\n")
        rc, out = quiet(loc.cmd_extract, self.t.paths, Args(check=True))
        self.assertEqual(rc, 1)
        self.assertIn("UI_Demo.csv is stale", out)

    def test_bad_source_table_is_an_error_not_a_crash(self):
        os.makedirs(os.path.join(self.t.root, "Libs", "UI", "Strings"))
        self.t.src("Libs/UI/Strings/UI_Bad.csv", "Key,Text\nui.bad.a,Hi\n")
        self.t.src("Libs/UI/Strings/Narrative_Demo.csv", "Key,SourceString,Comment,MaxChars\nui.x,Hi,C,\n")
        self.t.src("Libs/UI/Strings/UI bad.csv", "Key,SourceString,Comment,MaxChars\nui.x,Hi,C,\n")
        rc, out = quiet(loc.cmd_extract, self.t.paths, Args())
        self.assertEqual(rc, 1)
        self.assertIn("UI_Bad.csv: header must be", out)
        self.assertIn("Narrative_Demo: table id clashes", out)
        self.assertIn("table file name must be", out)

    def test_key_parts(self):
        rules = json.loads(json.dumps(RULES))
        rules["files"][0]["text"][0] = {"path": "items[id].title", "context": "Title.", "keyParts": [1]}
        t = TempRepo(rules=rules)
        try:
            rows, errs, _ = loc.table_rows_for_file(t.paths, rules, rules["files"][0])
            self.assertIn("one", [r["Key"] for r in rows])
            for bad in ([5], "1", [], [True]):
                rules["files"][0]["text"][0]["keyParts"] = bad
                rows, errs, _ = loc.table_rows_for_file(t.paths, rules, rules["files"][0])
                self.assertEqual(len([e for e in errs if "keyParts" in e]), 1, (bad, errs))
        finally:
            t.close()

    def test_check_warns_on_drift_and_fails_when_strict(self):
        quiet(loc.cmd_extract, self.t.paths, Args())
        quiet(loc.cmd_pseudo, self.t.paths, Args())
        quiet(loc.cmd_budgets, self.t.paths, Args(update_baseline=True))
        rc, out = quiet(loc.cmd_check, self.t.paths, Args(strict=True))
        self.assertEqual(rc, 0, out)
        demo = json.loads(json.dumps(DEMO))
        demo["items"][0]["title"] = "Hello again {first}"
        self.t.write(os.path.join(self.t.paths.narrative, "demo.json"), demo)
        rc, out = quiet(loc.cmd_check, self.t.paths, Args())
        self.assertEqual(rc, 0, out)
        self.assertIn("loc check WARNING", out)
        rc, out = quiet(loc.cmd_check, self.t.paths, Args(strict=True))
        self.assertEqual(rc, 1, out)

    def test_unclassified_and_stale_rules_fail(self):
        demo = json.loads(json.dumps(DEMO))
        demo["items"][0]["brandNew"] = "Is this player text?"
        self.t.write(os.path.join(self.t.paths.narrative, "demo.json"), demo)
        rules = json.loads(json.dumps(RULES))
        rules["files"][0]["text"].append({"path": "nothing[id].here"})
        self.t.write(self.t.paths.rules, rules)
        rc, out = quiet(loc.cmd_extract, self.t.paths, Args())
        self.assertEqual(rc, 1)
        self.assertIn("items[].brandNew is not classified", out)
        self.assertIn("matched nothing", out)

    def test_unlisted_file_fails(self):
        self.t.write(os.path.join(self.t.paths.narrative, "other.json"), {"x": "y"})
        rc, out = quiet(loc.cmd_extract, self.t.paths, Args())
        self.assertEqual(rc, 1)
        self.assertIn("other.json is not in extract_rules.json", out)

    def test_pseudo_and_overflow_ratchet(self):
        quiet(loc.cmd_extract, self.t.paths, Args())
        rc, _ = quiet(loc.cmd_pseudo, self.t.paths, Args())
        self.assertEqual(rc, 0)
        rc, _ = quiet(loc.cmd_pseudo, self.t.paths, Args(check=True))
        self.assertEqual(rc, 0)
        tables, _ = loc.load_tables(self.t.paths)
        over = loc.compute_overflows(tables)
        # "Bye" -> 3 + 2 + 2 = 7 > 5 ; "Hi"/"Yo" -> 2 + 2 + 1 = 5 fits
        self.assertEqual([o["key"] for o in over], ["banks.bye"])
        rc, out = quiet(loc.cmd_budgets, self.t.paths, Args())
        self.assertEqual(rc, 1)
        self.assertIn("NEW OVERFLOW Narrative_Demo banks.bye: 7 > 5", out)
        quiet(loc.cmd_budgets, self.t.paths, Args(update_baseline=True))
        rc, _ = quiet(loc.cmd_budgets, self.t.paths, Args())
        self.assertEqual(rc, 0)


class BudgetTests(unittest.TestCase):
    def test_first_match_then_star_then_default(self):
        b = {"default": 220, "tables": {"T": [{"keys": "a.*.desc", "maxChars": 110}, {"keys": "a.*", "maxChars": 50}],
                                        "*": [{"keys": "z.*", "maxChars": 9}]}}
        self.assertEqual(loc.max_chars_for(b, "T", "a.x.desc"), 110)
        self.assertEqual(loc.max_chars_for(b, "T", "a.x.name"), 50)
        self.assertEqual(loc.max_chars_for(b, "U", "z.q"), 9)
        self.assertEqual(loc.max_chars_for(b, "U", "q"), 220)

    def test_real_budgets_use_repo_limits(self):
        b = loc.load_budgets(REAL)
        self.assertEqual(b["default"], 220)
        self.assertEqual(loc.max_chars_for(b, "Narrative_Achievements", "achievements.x.description"), 110)
        self.assertEqual(loc.max_chars_for(b, "Narrative_NpcLines", "banks.greeting.byBand.loved.v0"), 140)


class LintTests(unittest.TestCase):
    def test_game_source_rules(self):
        src = r'''
#define LOCTEXT_NAMESPACE "Demo"
void F() {
  A->SetText(FText::FromString(TEXT("Hello there")));   // hit
  B->SetText(FText::FromString("Plain literal"));        // hit
  C->SetText(INVTEXT("Invariant words"));                // hit
  D->SetText(FText::AsCultureInvariant(TEXT("Culture inv")));  // hit
  E->SetText(FText::FromString(bX ? TEXT("At school") : FString::Printf(TEXT("At work, %s"), *J)));  // 2 hits
  F->SetText(FText::FromString(FString::Printf(TEXT("%d:%02d"), H, M)));  // no letters: fine
  G->SetText(FText::FromString(Name));                   // variable: fine
  UE_LOG(LogTemp, Log, TEXT("%s"), *FText::FromString(TEXT("log only")).ToString());  // ignored
  H->SetText(LOCTEXT("Key1", "Good text"));
  I->SetText(NSLOCTEXT("Other", "Key2", "Also good"));
  // FText::FromString(TEXT("in a comment"))
}
#undef LOCTEXT_NAMESPACE
'''
        hits, locs = loc.lint_file("Game/Source/Mod/Private/A.cpp", src)
        texts = sorted(h["text"] for h in hits)
        self.assertEqual(texts, sorted(["Hello there", "Plain literal", "Invariant words", "Culture inv",
                                        "At school", "At work, %s"]))
        self.assertEqual(sorted((e["ns"], e["key"]) for e in locs), [("Demo", "Key1"), ("Other", "Key2")])

    def test_libs_ui_prose(self):
        src = r'''
// "A comment with words"
#include "ItsHistoryUI/Thing.h"
std::string a() { return "You can't build here."; }
std::string b() { return "snake_case_id"; }
std::string c() { return std::string("Split ") + "across"; }
void d() { std::fprintf(stderr, "error in the file %s\n", p); }
const char* e = "ih.debug.toggle on";
const char* f = "%d %s";
'''
        hits, _ = loc.lint_file("Libs/UI/Private/X.cpp", src)
        self.assertEqual(sorted(h["text"] for h in hits), ["Split", "You can't build here."])

    def test_ratchet_and_collisions(self):
        t = TempRepo()
        try:
            t.src("Game/Source/Mod/Private/A.cpp", '#define LOCTEXT_NAMESPACE "N"\nX(FText::FromString(TEXT("Hi there")));\nY(LOCTEXT("K", "One"));\n')
            t.src("Game/Source/Mod/Private/B.cpp", '#define LOCTEXT_NAMESPACE "N"\nY(LOCTEXT("K", "Two"));\n')
            t.src("Libs/UI/Tests/T.cpp", 'auto s = "Test prose is ignored";\n')
            rc, out = quiet(loc.cmd_lint_code, t.paths, Args())
            self.assertEqual(rc, 1)
            self.assertIn("NEW HARD-CODED Game/Source/Mod/Private/A.cpp:2", out)
            self.assertIn("LOCTEXT COLLISION N/K", out)
            self.assertNotIn("Test prose", out)
            quiet(loc.cmd_lint_code, t.paths, Args(update_baseline=True))
            rc, out = quiet(loc.cmd_lint_code, t.paths, Args())
            self.assertEqual(rc, 0, out)
            # moving lines does not matter, a second copy does
            t.src("Game/Source/Mod/Private/A.cpp", '#define LOCTEXT_NAMESPACE "N"\n\n\nX(FText::FromString(TEXT("Hi  there")));\nY(LOCTEXT("K", "One"));\n')
            rc, _ = quiet(loc.cmd_lint_code, t.paths, Args())
            self.assertEqual(rc, 0)
            t.src("Game/Source/Mod/Private/A.cpp", 'X(FText::FromString(TEXT("Hi there")));\nZ(FText::FromString(TEXT("Hi there")));\n')
            rc, out = quiet(loc.cmd_lint_code, t.paths, Args())
            self.assertEqual(rc, 1)
            self.assertIn("(+1)", out)
        finally:
            t.close()


def glossary_doc(terms=None):
    return {"schema": loc.GLOSSARY_SCHEMA, "credit": "Apoth/TP", "terms": terms if terms is not None else [
        {"id": "credit", "term": "Apoth/TP", "kind": "doNotTranslate", "definition": "d", "note": "n"},
        {"id": "town", "term": "Marrow Falls", "kind": "properNoun", "definition": "d", "note": "n"},
        {"id": "tavern", "term": "The Undertow", "kind": "properNoun", "definition": "d", "note": "n",
         "forms": ["Undertow Bar"]},
    ]}


class GlossaryTests(unittest.TestCase):
    def test_valid(self):
        self.assertEqual(loc.validate_glossary(glossary_doc()), [])

    def test_schema_errors(self):
        doc = glossary_doc()
        doc["schema"] = "x"
        doc["credit"] = "Apoth"
        errs = loc.validate_glossary(doc)
        self.assertTrue(any("schema" in e for e in errs))
        self.assertTrue(any("credit" in e for e in errs))
        terms = glossary_doc()["terms"] + [
            {"id": "town", "term": "Elsewhere", "kind": "properNoun", "definition": "d", "note": "n"},
            {"id": "bad_kind", "term": "X", "kind": "maybe", "definition": "d", "note": "n"},
            {"id": "empty", "term": " ", "kind": "properNoun", "definition": "d", "note": "n"},
            {"id": "dup_term", "term": "Marrow Falls", "kind": "properNoun", "definition": "d", "note": "n"},
            {"id": "forms", "term": "Y", "kind": "properNoun", "definition": "d", "note": "n", "forms": [""]},
            {"id": "extra", "term": "Z", "kind": "properNoun", "definition": "d", "note": "n", "colour": "red"},
        ]
        errs = "\n".join(loc.validate_glossary(glossary_doc(terms)))
        self.assertIn("duplicate id 'town'", errs)
        self.assertIn("bad_kind kind must be one of", errs)
        self.assertIn("empty needs a non-empty 'term'", errs)
        self.assertIn("duplicate term 'Marrow Falls'", errs)
        self.assertIn("forms forms must be", errs)
        self.assertIn("unknown field(s) colour", errs)
        no_credit = [t for t in glossary_doc()["terms"] if t["id"] != "credit"]
        self.assertTrue(any("doNotTranslate" in e for e in loc.validate_glossary(glossary_doc(no_credit))))
        self.assertTrue(loc.validate_glossary(glossary_doc([])))

    def test_matching_like_cpp(self):
        self.assertTrue(loc.contains_term("at the Undertow.", "Undertow"))
        self.assertFalse(loc.contains_term("Undertows", "Undertow"))
        self.assertTrue(loc.contains_term("(Marrow Falls)", "Marrow Falls"))
        self.assertFalse(loc.contains_term("marrow falls", "Marrow Falls"))
        self.assertEqual(loc.glossary_forms(glossary_doc()["terms"][2]), ["Undertow", "Undertow Bar"])

    def test_do_not_translate_survives_pseudo(self):
        tables = {"T": [{"Key": "a", "SourceString": "A game by Apoth/TP"},
                        {"Key": "b", "SourceString": "By the Acme Works"}]}
        errs, uses = loc.glossary_vs_tables(glossary_doc(), tables, CMAP)
        self.assertEqual(errs, [])
        self.assertEqual(uses, {"credit": 1})
        terms = glossary_doc()["terms"] + [
            {"id": "acme", "term": "Acme Works", "kind": "doNotTranslate", "definition": "d", "note": "n"}]
        errs, uses = loc.glossary_vs_tables(glossary_doc(terms), tables, CMAP)
        self.assertEqual(len(errs), 1)
        self.assertIn("'Acme Works' in T b is altered by pseudo-localization", errs[0])

    def test_check_reports_glossary(self):
        t = TempRepo()
        try:
            quiet(loc.cmd_extract, t.paths, Args())
            quiet(loc.cmd_pseudo, t.paths, Args())
            quiet(loc.cmd_budgets, t.paths, Args(update_baseline=True))
            rc, out = quiet(loc.cmd_check, t.paths, Args(strict=True))
            self.assertEqual(rc, 0, out)
            self.assertIn("no glossary.json", out)
            TempRepo.write(t.paths.glossary, glossary_doc())
            rc, out = quiet(loc.cmd_check, t.paths, Args(strict=True))
            self.assertEqual(rc, 0, out)
            self.assertIn("3 terms (doNotTranslate 1, translateConsistently 0, properNoun 2)", out)
            bad = glossary_doc()
            bad["terms"][1]["kind"] = "nope"
            TempRepo.write(t.paths.glossary, bad)
            rc, out = quiet(loc.cmd_check, t.paths, Args())
            self.assertEqual(rc, 1, out)
            self.assertIn("ERROR glossary: town kind must be one of", out)
        finally:
            t.close()


class RealRepoTests(unittest.TestCase):
    def test_glossary_is_valid(self):
        doc = loc.load_json(REAL.glossary)
        self.assertEqual(loc.validate_glossary(doc), [])
        self.assertGreaterEqual(len(doc["terms"]), 40)
        town = json.load(open(os.path.join(REAL.narrative, "town.json"), encoding="utf-8"))
        names = {t["term"] for t in doc["terms"]}
        for group in ("streets", "parks", "districts", "landmarks"):
            for e in town[group]:
                self.assertIn(e["name"], names, "%s %s" % (group, e["id"]))
        self.assertIn(town["town"]["name"], names)

    def test_no_credit_in_any_source_string(self):
        tables, _ = loc.load_tables(REAL)
        for name, rows in tables.items():
            for r in rows:
                self.assertNotIn("Apoth/TP", r["SourceString"], "%s %s" % (name, r["Key"]))

    def test_every_table_has_rows_and_valid(self):
        tables, errors = loc.load_tables(REAL)
        self.assertEqual(errors, [])
        self.assertGreaterEqual(len(tables), 13)
        self.assertIn("Narrative_SimFallbacks", tables)
        for name, rows in tables.items():
            self.assertTrue(rows, name)
            self.assertEqual(loc.validate_table(name, rows), [])

    def test_every_sim_text_id_is_a_row(self):
        tables, _ = loc.load_tables(REAL)
        refs = list(loc.sim_text_refs(REAL))
        self.assertGreaterEqual(sum(1 for r in refs if r[4]), 50)
        self.assertEqual(loc.check_sim_ids(REAL, tables), [])


class SimIdTests(unittest.TestCase):
    def test_missing_ids_and_prefixes(self):
        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, "Sim", "Private"))
            with open(os.path.join(d, "Sim", "Private", "A.cpp"), "w") as f:
                f.write('auto a = simLine("fact.died", {});\n'
                        'auto t = simLine(x ? "fact.died" : "fact.ternary", {});\n'
                        'static const char* stage() { return "fact.helper"; }\n'
                        'if (v == "record.mentionsPastSelf") {}\n'
                        '// "fact.in_comment"\n'
                        'auto b = simLine("fact.nope", {});\n'
                        'if (r.field == "record.kind") {}\n'
                        'auto c = "Narrative_SimFallbacks/" + id;\n'
                        'auto e = "Narrative_RareEvents/omens." + id;\n'
                        'auto g = "Narrative_Missing/x";\n'
                        'const char* k = "epitaph.gone";\n')
            paths = loc.Paths(d)
            tables = {"Narrative_SimFallbacks": [{"Key": "fact.died"}], "Narrative_RareEvents": [{"Key": "x.y"}]}
            errs = loc.check_sim_ids(paths, tables)
            text = "\n".join(errs)
            self.assertIn("fact.nope", text)
            self.assertNotIn("fact.died", text)
            self.assertNotIn("record.kind", text)
            self.assertIn("omens....", text)
            self.assertIn("Narrative_Missing", text)
            self.assertIn("epitaph.gone", text)
            self.assertIn("fact.ternary", text)
            self.assertIn("fact.helper", text)
            self.assertNotIn("mentionsPastSelf", text)
            self.assertNotIn("in_comment", text)
            self.assertEqual(len(errs), 6)


if __name__ == "__main__":
    unittest.main()
