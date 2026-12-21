# SPDX-License-Identifier: GPL-3.0-or-later
"""Every word Settings reads from its data comes in all the languages
Raye offers, and each reader picks the user's."""
import json
import os
import pathlib
import runpy
import sys
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "portal"))
from rayeportal import text  # noqa: E402

# the layout and search files write Portuguese as "_pt"
SUFFIXES = ["fr", "es", "de", "pt", "it", "uk", "hu", "ru"]
CODES = ["en", "fr", "de", "es", "hu", "it", "pt_BR", "ru", "uk"]


def walk(value):
    if isinstance(value, dict):
        yield value
        value = list(value.values())
    if isinstance(value, list):
        for item in value:
            yield from walk(item)


class TestDataLanguages(unittest.TestCase):
    def test_layout_and_search(self):
        paths = [ROOT / "data" / "layout.json", *sorted((ROOT / "data" / "search").glob("*.json"))]
        for path in paths:
            for entry in walk(json.loads(path.read_text(encoding="utf-8"))):
                for key in ("label", "name", "summary"):
                    if key + "_fr" not in entry:
                        continue
                    for suffix in SUFFIXES:
                        with self.subTest(path.name, text=entry[key], language=suffix):
                            self.assertTrue(entry.get(key + "_" + suffix, "").strip())

    def test_security_questions(self):
        catalog = json.loads((ROOT / "data" / "signin" / "questions.json").read_text(encoding="utf-8"))
        for question in catalog["questions"]:
            with self.subTest(question["id"]):
                self.assertEqual(sorted(question), sorted(["id", *CODES]))

    def test_vpn_file_type(self):
        xml = (ROOT / "data" / "mime" / "raye-wireguard.xml").read_text(encoding="utf-8")
        for code in CODES[1:]:
            self.assertIn('<comment xml:lang="%s">' % code, xml)

    def test_portal_words(self):
        self.assertEqual(sorted(text.TEXT), sorted(CODES))
        for code, words in text.TEXT.items():
            with self.subTest(code):
                self.assertEqual(sorted(words), sorted(text.TEXT["en"]))
                for key, value in words.items():
                    self.assertTrue(value.strip(), key)
                    self.assertEqual(sorted(part.split("}")[0] for part in value.split("{")[1:]),
                                     sorted(part.split("}")[0] for part in text.TEXT["en"][key].split("{")[1:]), key)

    def test_portal_reads_the_browser_language(self):
        for accept, code in (("hu-HU,en;q=0.8", "hu"), ("pt-PT", "pt_BR"), ("uk", "uk"),
                             ("fr-CA,fr;q=0.9", "fr"), ("ja,de;q=0.5", "de"), ("ja", "en"), ("", "en")):
            with self.subTest(accept):
                self.assertEqual(text.language(accept), code)

    def test_bookmarks_file_name(self):
        engine = runpy.run_path(str(ROOT / "data" / "libexec" / "windows-import"))
        name = engine["bookmarks_name"]
        self.assertEqual(name("en_US.UTF-8"), "Bookmarks from Windows.html")
        self.assertEqual(name("ja_JP"), "Bookmarks from Windows.html")
        self.assertEqual(name("fr_FR"), "Favoris de Windows.html")
        self.assertEqual(name("pt_PT.UTF-8"), name("pt_BR"))
        self.assertEqual(len({name(code) for code in CODES}), len(CODES))


if __name__ == "__main__":
    sys.dont_write_bytecode = True
    unittest.main()
