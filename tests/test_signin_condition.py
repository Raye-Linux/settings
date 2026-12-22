# SPDX-License-Identifier: GPL-3.0-or-later
"""The offer of Files from Windows starts only on a PC with an NTFS volume."""
import fnmatch
import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
CONF = "data/autostart/only-with-windows.conf"


class TestSignInCondition(unittest.TestCase):
    def test_the_condition_reaches_the_unit_of_the_entry(self):
        source, target = (ROOT / "debian/raye-settings.install").read_text().split()
        self.assertEqual(source, CONF)
        unit = target.removeprefix("usr/lib/systemd/user/app-").removesuffix("@autostart.service.d")
        # systemd writes "-" as \x2d in the name of the unit
        self.assertTrue((ROOT / "data/autostart" / (unit.replace(r"\x2d", "-") + ".desktop")).is_file())

    def test_only_ntfs_volumes_match(self):
        lines = (ROOT / CONF).read_text().splitlines()
        pattern = next(x for x in lines if x.startswith("ConditionPathExistsGlob=")).split("=", 1)[1]
        for name, wanted in (("47710B022F23B232", True), ("1A2B-3C4D", False),
                             ("4cc53670-6cc2-4bee-8253-19465868bde0", False), ("2026-12-20-16-51-08-00", False)):
            self.assertEqual(fnmatch.fnmatchcase("/dev/disk/by-uuid/" + name, pattern), wanted, name)

    def test_an_offer_made_is_not_looked_at_again(self):
        self.assertIn("ConditionPathExists=!%S/raye-settings/windows-offered\n", (ROOT / CONF).read_text())
        code = (ROOT / "src/backends/windowsimport.cpp").read_text()
        self.assertIn('stateHome() + QStringLiteral("/raye-settings")', code)
        self.assertIn('QStringLiteral("/windows-offered")', code)


if __name__ == "__main__":
    unittest.main()
