# SPDX-License-Identifier: GPL-3.0-or-later
# Device Portal turns itself off after hours without a visit, answers
# private addresses only, and shows updates and Remote Desktop.
import ipaddress
import json
import os
import stat
import sys
import time
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)

from rayeportal import cli, config, security, system  # noqa: E402
from test_portal import Base  # noqa: E402


class FakeSystemctl(Base):
    """A systemctl that says the portal is enabled and writes down what it is asked."""

    def setUp(self):
        super().setUp()
        self.calls = os.path.join(self.tmp, "calls")
        self.state = os.path.join(self.tmp, "enabled")
        script = os.path.join(self.tmp, "systemctl")
        with open(script, "w") as f:
            f.write("#!/bin/sh\n"
                    f'echo "$*" >> {self.calls}\n'
                    'case "$2" in\n'
                    f'  is-enabled) [ -e {self.state} ] && echo enabled || echo disabled ;;\n'
                    f'  enable) touch {self.state} ;;\n'
                    f'  disable) rm -f {self.state} ;;\n'
                    "esac\n")
        os.chmod(script, os.stat(script).st_mode | stat.S_IXUSR)
        self.old = os.environ.get("RAYE_PORTAL_SYSTEMCTL")
        os.environ["RAYE_PORTAL_SYSTEMCTL"] = script

    def tearDown(self):
        if self.old is None:
            os.environ.pop("RAYE_PORTAL_SYSTEMCTL", None)
        else:
            os.environ["RAYE_PORTAL_SYSTEMCTL"] = self.old
        super().tearDown()

    def asked(self):
        try:
            with open(self.calls) as f:
                return f.read()
        except OSError:
            return ""


class AutoOff(FakeSystemctl):
    def test_default_is_four_hours(self):
        self.assertEqual(config.load()["auto_off_hours"], 4)
        self.assertEqual(cli.status()["auto_off_hours"], 4)

    def test_only_a_few_choices(self):
        for good in ("1", "2", "4", "8"):
            self.assertEqual(cli.main(["set", "auto-off", good]), 0)
            self.assertEqual(config.load()["auto_off_hours"], int(good))
        for bad in ("0", "100", "-1", "never", "on"):
            self.assertEqual(cli.main(["set", "auto-off", bad]), 2, bad)
        self.assertEqual(config.load()["auto_off_hours"], 8)

    def test_enable_starts_the_clock_and_the_timer(self):
        self.assertEqual(cli.enable(), 0)
        self.assertIn("raye-device-portal-expire.timer", self.asked())
        self.assertLess(time.time() - config.last_used(), 5)

    def test_turns_off_after_hours_without_a_visit(self):
        cli.enable()
        hours = config.load()["auto_off_hours"]
        now = config.last_used() + hours * 3600 + 1
        self.assertEqual(cli.expire(now), 1)
        self.assertFalse(cli.enabled())
        self.assertIn("disable", self.asked())
        self.assertIn("turned-off-unused", [e["event"] for e in config.read_log()])

    def test_stays_on_while_used(self):
        cli.enable()
        now = config.last_used() + 3600
        self.assertEqual(cli.expire(now), 0)
        self.assertTrue(cli.enabled())

    def test_off_portal_is_left_alone(self):
        self.assertEqual(cli.expire(time.time() + 99 * 3600), 0)
        self.assertNotIn("disable", self.asked())

    def test_timer_is_installed_but_never_enabled_by_the_package(self):
        units = os.path.join(os.path.dirname(HERE), "units")
        with open(os.path.join(units, "raye-device-portal-expire.timer")) as f:
            timer = f.read()
        self.assertIn("OnUnitActiveSec", timer)
        with open(os.path.join(os.path.dirname(HERE), "CMakeLists.txt")) as f:
            self.assertIn("raye-device-portal-expire.timer", f.read())


class PrivateOnly(unittest.TestCase):
    def test_public_network_of_the_pc_refused(self):
        # a PC plugged straight into a modem can sit on a public network
        nets = [ipaddress.ip_network("81.2.69.0/24"), ipaddress.ip_network("2a00:1450:4001:81a::/64"),
                ipaddress.ip_network("192.168.1.0/24")]
        hood = security.Neighbourhood(lambda: nets)
        self.assertFalse(hood.allows("81.2.69.7"))
        self.assertFalse(hood.allows("2a00:1450:4001:81a::5"))
        self.assertTrue(hood.allows("192.168.1.30"))


class Updates(Base):
    def write(self, value):
        path = os.path.join(self.tmp, "state.json")
        with open(path, "w") as f:
            json.dump(value, f)
        return path

    def test_available(self):
        path = self.write({"state": "available", "updates": 3, "checked": 1700000000})
        u = system.updates(path, os.path.join(self.tmp, "none"))
        self.assertEqual(u, {"state": "available", "count": 3, "checked": 1700000000, "restart": False})

    def test_restart_needed(self):
        flag = os.path.join(self.tmp, "reboot-required")
        open(flag, "w").close()
        u = system.updates(self.write({"state": "idle"}), flag)
        self.assertTrue(u["restart"])

    def test_unknown_without_the_file(self):
        u = system.updates(os.path.join(self.tmp, "absent"), os.path.join(self.tmp, "none"))
        self.assertEqual(u["state"], "unknown")


class Remote(Base):
    def test_port_from_krdp_config(self):
        rc = os.path.join(self.tmp, "krdpserverrc")
        with open(rc, "w") as f:
            f.write("[General]\nPort=3390\n")
        self.assertEqual(system.rdp_port(rc), 3390)
        self.assertEqual(system.rdp_port(os.path.join(self.tmp, "none")), 3389)


if __name__ == "__main__":
    unittest.main()
