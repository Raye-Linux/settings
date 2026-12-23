#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Settings' entry: Win+U and Win+Pause open the pages they open in Windows."""

import configparser
import pathlib
import unittest

ENTRY = pathlib.Path(__file__).resolve().parent.parent / "data" / "org.raye.settings.desktop"


class SettingsEntry(unittest.TestCase):
    def setUp(self):
        self.entry = configparser.ConfigParser(interpolation=None, delimiters="=")
        self.entry.optionxform = str
        self.entry.read(ENTRY, encoding="utf-8")

    def test_each_action_has_its_key_and_page(self):
        want = {"Accessibility": ("Meta+U", "settings:accessibility"), "About": ("Meta+Pause", "settings:system/about")}
        listed = self.entry["Desktop Entry"]["Actions"].strip(";").split(";")
        self.assertEqual(listed, list(want))
        for name, (key, page) in want.items():
            action = self.entry[f"Desktop Action {name}"]
            self.assertEqual(action["X-KDE-Shortcuts"], key)
            self.assertEqual(action["Exec"], f"raye-settings {page}")


if __name__ == "__main__":
    unittest.main()
