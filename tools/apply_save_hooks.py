"""Install IRC English 4.81 Ally checkpoints after lifting and before make."""
from pathlib import Path
import argparse

DECL = """
/* IRC481 Ally checkpoint callbacks */
extern int ally_save_race(int);
extern void ally_quick_result(void);
extern void ally_save_checkpoint(int, int);
extern int ally_save_resume(void);
extern void ally_save_level(uint32_t *, uint32_t *);
extern void ally_save_resumed(void);
"""

# 407EB1 first records the actual course for Quick Rally and Time Trial.
# The guest configuration writer uses pushad/popad and the usual file APIs.
BEFORE = """
if (ally_save_race(0)) {
    CALL(f_00451034, 0x401E24u);
    ally_save_checkpoint(0, 0);
}
"""

# This is the return site of the native results/record handler. HST writes
# are already complete. 40456D is the game's eligibility check for Continue.
AFTER = """
if (ally_save_race(1)) {
    CALL(f_00451034, 0x40B3BDu);
    CALL(f_0040456D, 0x40B3BDu);
    ally_save_checkpoint(1, eax != 0);
}
"""

# Enter by the same setup function as Load Simulation. The regular load
# advances the stage once, which is correct only for a completed stage.
RESUME = """
if (esi == 0x45EAF4u) {
    int phase_ = ally_save_resume();
    if (phase_) {
        CALL(f_00407E80, 0x408110u);
        ally_save_resumed();
        if (phase_ == 1) CALL(f_00407D99, 0x408110u);
        esi = phase_ == 1 ? 0x45EC54u : 0x45EC3Cu;
    }
}
"""

HOOKS = {
    "0040A881": "ally_quick_result();\n",
    "00401E24": BEFORE,
    "0040B3BD": AFTER,
    "00408110": RESUME,
    "00407E8E": "ally_save_level(&eax, &ebx);\n",
}


def patched_sources(folder):
    sources = {}
    found = {a: 0 for a in HOOKS}
    for path in sorted(folder.glob("code_*.c")):
        original = path.read_text(encoding="utf-8")
        s = original
        for address, hook in HOOKS.items():
            marker = "/* " + address + ":"
            found[address] += s.count(marker)
            if marker in s and hook + marker not in s:
                s = s.replace(marker, hook + marker)
        if s != original:
            anchor = '#include "lifted.h"'
            if s.count(anchor) != 1:
                raise ValueError(f"Unexpected includes in {path}")
            if DECL not in s:
                s = s.replace(anchor, anchor + "\n" + DECL, 1)
            sources[path] = s
    if any(v != 1 for v in found.values()):
        raise ValueError(f"Expected one 4.81 instruction per hook, got {found}")
    return sources


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gen", type=Path, nargs="?", default=Path(__file__).parent / "gen")
    parser.add_argument("--check", action="store_true", help="Validate anchors without writing")
    args = parser.parse_args()
    changes = patched_sources(args.gen)
    if not args.check:
        for path, text in changes.items():
            path.write_text(text, encoding="utf-8")
    print("IRC481 checkpoint hooks:", len(changes), "files", "pending" if args.check else "updated")
