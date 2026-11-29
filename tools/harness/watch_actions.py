#!/usr/bin/env python3
"""Check docs/re/actions.md against a mission. Takes as watch_levels.py: an FTB2 ISO, its extracted files and a save
state made in a mission, best at its start. Compares the nodes the game has hidden with what the ACTN entries say.
"""
import pathlib
import sys

from psp import USER_RAM, USER_RAM_SIZE, launch
from watch_levels import level_in

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_actions import directory_actions, hidden_at_start  # noqa: E402
from check_levels import tree, word  # noqa: E402


def main(disc, directory, state):
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        psp.run_for(100_000)
        ram = b"".join(psp.read(USER_RAM + at, 0x100000) for at in range(0, USER_RAM_SIZE, 0x100000))
    name, entry, _, at, base = level_in(ram, directory)
    folder = [p.parent for p in directory.rglob("*") if p.parent.name == name][0]
    said = hidden_at_start(directory_actions(folder))
    nodes = {n: (word(entry, n + 4), word(entry, n + 0x98) & 1, word(ram, base - USER_RAM + n + 0x98) & 1) for n in tree(entry, at)}
    hidden = {h for h, disc_bit, ram_bit in nodes.values() if disc_bit and not ram_bit}
    shown = {h for h, disc_bit, ram_bit in nodes.values() if ram_bit and not disc_bit}
    known = {h for h, disc_bit, _ in nodes.values() if disc_bit}
    kept = {h for h, _, ram_bit in nodes.values() if ram_bit} & said
    print(f"{name}: the game hid {len(hidden)} nodes, {len(hidden & said)} of them as ACTN says; it showed {len(shown)} hidden on disc")
    print(f"  ACTN hides {len(said & known)} nodes that the file shows; {len(kept)} of those are shown all the same, by the mission")
    return 0 if hidden and hidden <= said and not shown else 1


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit("usage: watch_actions.py ISO DIRECTORY STATE")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
