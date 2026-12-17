"""Tests for the Unreal pipeline runner entry Game/Scripts/ith_loc_pipeline.py (LOC-06).
It's History, a game by Apoth/TP. Runs without Unreal: only the .po rewriting and the dry run."""
import importlib.util
import io
import os
import tempfile
import unittest
from contextlib import redirect_stdout

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
SCRIPT = os.path.join(REPO, "Game", "Scripts", "ith_loc_pipeline.py")


def load():
    spec = importlib.util.spec_from_file_location("ith_loc_pipeline", SCRIPT)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


PO = '''msgid ""
msgstr ""
"Project-Id-Version: Game\\n"

#. Key:	a
msgctxt "ItsHistory.Narrative_Demo,a"
msgid "Hello {first}"
msgstr ""

#. Key:	b
msgctxt "ItsHistory.Narrative_Demo,b"
msgid "Two "
"lines"
msgstr "Ya traducido"

#. Key:	c
msgctxt "ItsHistory.Narrative_Demo,c"
msgid "By Apoth/TP"
msgstr ""
'''


class PipelineTests(unittest.TestCase):
    def setUp(self):
        self.mod = load()

    def write(self, text):
        fd, path = tempfile.mkstemp(suffix=".po")
        with os.fdopen(fd, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        self.addCleanup(os.remove, path)
        return path

    def test_placeholder_fills_only_empty(self):
        path = self.write(PO)
        n = self.mod.pseudo_po(path, lambda t: "[ES] " + t, only_empty=True)
        out = open(path, encoding="utf-8").read()
        self.assertEqual(n, 2)
        self.assertIn('msgstr "[ES] Hello {first}"', out)
        self.assertIn('msgstr "Ya traducido"', out)           # a real translation is kept
        self.assertIn('msgstr "[ES] By Apoth/TP"', out)
        self.assertIn('"Project-Id-Version: Game\\n"', out)    # header untouched

    def test_pseudo_overwrites_all_but_header(self):
        path = self.write(PO)
        n = self.mod.pseudo_po(path, lambda t: "X", only_empty=False)
        self.assertEqual(n, 3)

    def test_escapes_round_trip(self):
        for raw in ['C:\\new', 'L1\r\nL2', 'say "hi"\tthen', 'back\\slash at end\\']:
            esc = self.mod._po_escape(raw)
            self.assertEqual(self.mod._po_unescape(esc), raw, repr(raw))
        path = self.write('msgid ""\nmsgstr ""\n\nmsgid "C:\\\\new \\"q\\""\nmsgstr ""\n')
        self.mod.pseudo_po(path, lambda t: "[ES] " + t, only_empty=True)
        self.assertIn('msgstr "[ES] C:\\\\new \\"q\\""', open(path, encoding="utf-8").read())

    def test_steps_and_cultures(self):
        self.assertIn("placeholder", self.mod.DEFAULT_STEPS)
        self.assertEqual(self.mod.PLACEHOLDER_CULTURES, {"es": "[ES] "})
        for st in self.mod.DEFAULT_STEPS:
            self.assertTrue(os.path.isfile(os.path.join(REPO, "Game", "Scripts", "ith_loc_%s.py" % st)), st)

    def test_dry_run(self):
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = self.mod.main(["--dry-run"])
        self.assertEqual(rc, 0, buf.getvalue())
        self.assertIn("IH_LOC_GATHER=OK 8 steps", buf.getvalue())

    def test_configs_list_cultures(self):
        cfg = os.path.join(REPO, "Game", "Config", "Localization")
        for name in self.mod.GATHER_STEPS.values():
            text = open(os.path.join(cfg, name), encoding="utf-8").read()
            if "CulturesToGenerate" in text:
                for c in ("en", "en-XA", "es"):
                    self.assertRegex(text, r"(?m)^CulturesToGenerate=%s\r?$" % c, name)


if __name__ == "__main__":
    unittest.main()
