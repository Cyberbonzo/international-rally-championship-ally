"""Build a private Linux source tree from a game owned by the user."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parent
UPSTREAM = "https://github.com/ericodeoliveira/international-rally-championship-recomp.git"
REV = "8bbfd621a634ba23401d6fc5877b11b8b4c3615f"
EXE_SHA256 = "a42c06151a9e8b79a92b04b8cd19c51ed004dd18f946563016111a62df38cab7"


def verify(exe):
    if not exe.is_file() or hashlib.sha256(exe.read_bytes()).hexdigest() != EXE_SHA256:
        raise SystemExit("Expected the English 4.81 RAL.EXE (see README).")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    src = ap.add_mutually_exclusive_group(required=True)
    src.add_argument("--game", type=Path, help="copy a prepared game directory including VAR")
    src.add_argument("--cue", type=Path, help="extract a BIN/CUE disc image")
    src.add_argument("--exe", type=Path, help="generate code only, supply game/ separately")
    ap.add_argument("--out", type=Path, default=ROOT / "build", help="new private directory")
    opts = ap.parse_args()
    dst = opts.out.resolve()
    if opts.exe:
        verify(opts.exe)
    if opts.game:
        verify(opts.game / "RAL.EXE")
        if opts.game.resolve() in [dst, *dst.parents]:
            ap.error("Keep the build outside the input directory.")
        for folder in ("FILES", "VAR"):
            if not (opts.game / folder).is_dir():
                ap.error("Incomplete game folder, missing " + folder)
    if opts.cue and not opts.cue.is_file():
        ap.error("Missing cue sheet.")
    if dst.exists():
        ap.error("Use a new output directory to protect existing data and saves.")
    dst.mkdir(parents=True)
    host = dst / "ircrecomp-src"

    def run(*args):
        subprocess.run(args, cwd=host, check=True)

    host.mkdir()
    run("git", "init", "-q")
    run("git", "-c", "core.autocrlf=false", "fetch", "--depth=1", UPSTREAM, REV)
    run("git", "-c", "core.autocrlf=false", "checkout", "-q", "--detach", REV)
    run("git", "apply", "--check", ROOT / "host.patch")
    run("git", "apply", ROOT / "host.patch")
    if opts.cue:
        run(sys.executable, "-c",
            "from ircrecomp.install import install; import sys; install(*sys.argv[1:])",
            opts.cue.resolve(), dst / "game", dst / "disc-work")
    elif opts.game:
        shutil.copytree(opts.game, dst / "game")
    exe = opts.exe.resolve() if opts.exe else dst / "game" / "RAL.EXE"
    verify(exe)
    gen = dst / "gen"
    run(sys.executable, "-m", "ircrecomp", "lift", exe, gen)
    for tool in ("apply_save_hooks.py", "apply_motion.py"):
        run(sys.executable, "-X", "utf8", ROOT / "tools" / tool, gen)
    shutil.copytree(host / "runtime", dst / "runtime")
    shutil.copytree(host / "third_party" / "dr_libs", dst / "third_party" / "dr_libs")
    shutil.copytree(ROOT / "runtime", dst / "runtime", dirs_exist_ok=True)
    frag = (ROOT / "runtime/finish.frag").read_text(encoding="utf8")
    (dst / "runtime/finish.inc").write_bytes((
        "static const char finish_fragment[]=\n" +
        "\n".join(json.dumps(s) for s in frag.splitlines(True)) + ";\n").encode())
    for name in ("Makefile", "irc_native.ini", "play.sh", "LICENSE"):
        shutil.copy2(ROOT / name, dst / name)
    print(f"Private build ready in {dst}. Keep game and generated sources local.")


if __name__ == "__main__":
    main()
