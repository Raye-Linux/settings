#!/usr/bin/python3
"""The plain page on a real terminal: page_keys.py SCRIPT WHICH KEYS [EARLY]

Types EARLY before the page is there and KEYS once it is, then prints what
the terminal showed."""
import os
import pty
import select
import subprocess
import sys
import time

script, which, keys = sys.argv[1:4]
early = sys.argv[4] if len(sys.argv) > 4 else ""
master, slave = pty.openpty()


def own_terminal():
    os.setsid()
    os.close(os.open(os.ttyname(0), os.O_RDWR))


page = subprocess.Popen(["sh", script, "page", which, "me"], stdin=slave, stdout=slave, stderr=slave,
                        preexec_fn=own_terminal)
os.close(slave)
shown, typed = b"", False
# nobody can type there before the page's program runs
time.sleep(0.5 if early else 0)
os.write(master, early.encode())
end = time.monotonic() + 8
while time.monotonic() < end:
    if select.select([master], [], [], 0.1)[0]:
        try:
            shown += os.read(master, 4096)
        except OSError:
            break
    elif page.poll() is not None:
        break
    if not typed and b"files and apps" in shown:
        typed = True
        time.sleep(0.8)
        if keys == "TERM":
            subprocess.run(["pkill", "-TERM", "-g", str(page.pid)], check=False)
        else:
            os.write(master, keys.encode())
if page.poll() is None:
    subprocess.run(["pkill", "-KILL", "-g", str(page.pid)], check=False)
    print("STILL OPEN")
page.wait()
sys.stdout.write(shown.decode(errors="replace"))
