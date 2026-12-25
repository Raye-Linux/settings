#!/usr/bin/python3
"""The plain page on a real terminal: page_keys.py SCRIPT WHICH KEYS [EARLY [SOON]]

Types EARLY before the page is there, SOON when it has just come up and KEYS
once it says which keys it takes, then prints what the terminal showed."""
import os
import pty
import select
import subprocess
import sys
import time

script, which, keys = sys.argv[1:4]
early = sys.argv[4] if len(sys.argv) > 4 else ""
soon = sys.argv[5] if len(sys.argv) > 5 else ""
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
end = time.monotonic() + 15
while time.monotonic() < end:
    if select.select([master], [], [], 0.1)[0]:
        try:
            shown += os.read(master, 4096)
        except OSError:
            break
    elif page.poll() is not None:
        break
    if soon and b"files and apps" in shown:
        # key by key, as a person does
        for key in soon.replace("\\n", "\n"):
            os.write(master, key.encode())
            time.sleep(0.1)
        soon = ""
    if not typed and b"Press Enter" in shown:
        typed = True
        time.sleep(0.8)
        end = min(end, time.monotonic() + 3)
        if keys in ("TERM", "KILL"):
            subprocess.run(["pkill", "-" + keys, "-g", str(page.pid)], check=False)
        else:
            os.write(master, b"\0" if keys == "NUL" else keys.replace("\\n", "\n").encode())
if page.poll() is None:
    subprocess.run(["pkill", "-KILL", "-g", str(page.pid)], check=False)
    print("STILL OPEN")
page.wait()
sys.stdout.write(shown.decode(errors="replace"))
