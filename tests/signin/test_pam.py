"""The PAM side: only SDDM and the lock screen ever try a PIN; anything odd
falls back to the password (pam_raye_pin says "ignore")."""
import pathlib
import sys

DATA = pathlib.Path(__file__).resolve().parents[2] / "data" / "signin"
sys.path.insert(0, str(DATA))

def test_the_pam_profile_filters_services_and_falls_through():
    text = (DATA / "pam-configs" / "raye-pin").read_text()
    assert "Auth-Type: Primary" in text
    for block in ("Auth:", "Auth-Initial:"):
        body = text.split(block, 1)[1]
        lines = [l.strip() for l in body.splitlines()[1:3]]
        assert lines[0].split() == ["[success=ignore", "default=1]", "pam_succeed_if.so", "quiet", "service", "in", "sddm:kde"]
        assert lines[1].startswith("[success=end default=ignore]")
        # the C module: on a right PIN it clears PAM_AUTHTOK, so pam_kwallet5
        # never gets the PIN (tests/pam/tst_pam_raye_pin.c)
        assert lines[1].split()[-1] == "pam_raye_pin.so"
    prio = int(text.split("Priority:", 1)[1].split()[0])
    assert prio > 256  # before pam_unix, so pam_unix uses try_first_pass


def test_the_socket_is_per_connection_and_the_service_is_locked_down():
    socket_unit = (DATA / "units" / "raye-signind.socket").read_text()
    service = (DATA / "units" / "raye-signind@.service").read_text()
    assert "Accept=yes" in socket_unit and "SocketMode=0666" in socket_unit
    limits = dict(line.split("=", 1) for line in socket_unit.splitlines() if line.startswith("MaxConnections"))
    # one account can never take every place
    assert 0 < int(limits["MaxConnectionsPerSource"]) < int(limits["MaxConnections"])
    for want in ("StandardInput=socket", "ProtectHome=yes", "PrivateNetwork=yes", "StateDirectory=raye-signin",
                 "StateDirectoryMode=0700", "RuntimeMaxSec="):
        assert want in service
    # recovery runs chpasswd, which writes /etc/shadow
    assert "ProtectSystem=full" not in service and "ProtectSystem=strict" not in service


def test_the_service_starts_isolated_from_its_installed_folder(tmp_path):
    import shutil
    import subprocess
    for f in ("raye_signin.py", "raye_signind.py"):
        shutil.copy(DATA / f, tmp_path / f)
    r = subprocess.run(["python3", "-I", str(tmp_path / "raye_signind.py"), "--check"], cwd="/", capture_output=True)
    assert r.returncode == 0, r.stderr


def test_packaging_ships_and_removes_the_profile():
    root = DATA.parents[1]
    cmake = (root / "CMakeLists.txt").read_text()
    assert "pam-configs/raye-pin" in cmake and "pam_raye_pin MODULE" in cmake and "raye-signind.socket" in cmake
    assert "${KDE_INSTALL_LIBDIR}/security" in cmake
    assert "raye-pin" in (root / "debian" / "raye-settings.prerm").read_text()
    control = (root / "debian" / "control").read_text()
    depends = control.split("Depends: libnotify-bin", 1)[1].split("\n")[0]
    assert "libargon2-1" in depends and "libpam0g" in depends
    # the module is left out of dh_shlibdeps (no shlibs info for libpam in the chroot)
    assert "dh_shlibdeps -Xpam_raye_pin.so" in (root / "debian" / "rules").read_text()
