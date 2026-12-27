"""Check the Git index or an exported source zip against the publication list."""
import hashlib
from pathlib import Path
import subprocess
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
EXPECTED = set("""
.gitattributes .gitignore .recomp.json CHANGELOG.md LICENSE Makefile README.md
controller_irc_keyboard.vdf host.patch irc_native.ini play.sh prepare.py requirements.txt
runtime/ally.c runtime/ally_gpu.c runtime/ally_gpu.h runtime/ally_menu.c runtime/ally_motion.c runtime/ally_rumble.c
runtime/ally_save.c runtime/ally_visual.c runtime/finish.frag runtime/visual_span.h
tools/apply_motion.py tools/apply_save_hooks.py tools/check_source.py
""".split())


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT)


def audit(names, read):
    if set(names) != EXPECTED or len(names) != len(EXPECTED):
        raise SystemExit(f"Unexpected manifest: {set(names) ^ EXPECTED} or repeated entries")
    for name in sorted(names):
        data = read(name)
        text = data.decode("utf-8")
        if len(data) > 65536 or "\0" in text or "\r" in text:
            raise SystemExit(f"Unexpected file format: {name}")
        print(hashlib.sha256(data).hexdigest(), name)


if __name__ == "__main__":
    if len(sys.argv) == 1:
        audit(git("ls-files", "-z").decode().rstrip("\0").split("\0"),
              lambda name: git("show", ":" + name))
    else:
        with zipfile.ZipFile(sys.argv[1]) as archive:
            files = [f for f in archive.namelist() if not f.endswith("/")]
            prefix = files[0].split("/")[0] + "/"
            if not prefix.startswith("international-rally-championship-ally-") or not all(
                    f.startswith(prefix) for f in files):
                raise SystemExit("Unexpected archive prefix")
            audit([f[len(prefix):] for f in files], lambda name: archive.read(prefix + name))
