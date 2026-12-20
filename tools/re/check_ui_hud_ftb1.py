#!/usr/bin/env python3
"""usage: check_ui_hud_ftb1.py DIRECTORY

Check the claims marked confirmed and static in docs/re/ui-hud-ftb1.md on Fireteam Bravo 1's KEYSTONE.ZDB: where the HUD's model is,
how its nodes are laid out, which nodes it has under which, which have meshes, and where its lines of text stand; and on every AIMm
entry, where a map's lines are.
Reads layouts only. It never decodes an image or a mesh.
"""
import collections
import pathlib
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))  # for python3 -I
from check_gameplay_zrdr import entries  # noqa: E402
from check_ui_scripts import crc  # noqa: E402

NODE = 0xF0
NUMBERED = {"objective_": 17, "tcm_": 20, "message": 4, "text_game_update": 3, "text_": 6, "attach": 6, "indicator": 4}
# Under each group, in order, the children named so far. A child given as a hex number has no name found yet.
TREE = {
    (): ["compass", "autotarget", "tca", "teammateInfoBox", "MP_InfoBox", 0xAE1990BD, "updateNotification", "mission_timer", "action_timer",
         "threats", "reticule", 0x737F0D43, "action_icons", "TCM", "scopes", "gameupdatebox", "psp_icons", "messageWindow", "weaponSelection",
         "weaponInfoBox", "pause", "fader", "tacmap", "MP_scoreboard", "indicator1", "indicator2", "indicator3", "indicator4", "lookwhoistalkinghalo"],
    ("compass",): ["player", 0xE521309C],
    ("compass", 0xE521309C): ["plate", "SEAL_1"] + [f"objective_{n}" for n in range(1, 18)],
    ("autotarget",): ["at_icon1", "at_icon2"],
    ("tca",): ["primary", "text1"],
    ("teammateInfoBox",): ["teammate1", "teammate2"],
    ("teammateInfoBox", "teammate1"): ["text", "healthmeter", "conceal", "stance"],
    ("teammateInfoBox", "teammate1", "stance"): ["prone", "crouch", "stand"],
    ("teammateInfoBox", "teammate2"): ["text", "healthmeter", "conceal", "AI_icons"],
    ("teammateInfoBox", "teammate2", "AI_icons"): ["icon_moving", "icon_holding", "icon_attacking"],
    ("threats",): ["N", "E", "S", "W"],
    ("reticule",): ["XM8_auto_burst", "RPG", "block_shot", "digicam"],
    ("reticule", "XM8_auto_burst"): [0xCA825A56, "ray_north", "ray_south", "ray_west", "ray_east", "text_range"],
    ("reticule", "digicam"): ["led1", "led2"],
    ("TCM",): ["tcm_text"] + [f"tcm_{n}" for n in range(1, 21)],
    ("scopes",): ["binoculars", "sniper"],
    ("gameupdatebox",): ["text_game_update3", "text_game_update2", "text_game_update1"],
    ("psp_icons",): ["wireless", "free_look"],
    ("messageWindow",): ["message1", "message2", "message3", "message4"],
    ("weaponInfoBox",): ["bullets", "magazine", "attach1", "attach2", "weapon_small", "weapon"],
    ("weaponInfoBox", "bullets"): ["text_bullet_count"],
    ("weaponInfoBox", "magazine"): ["text_mag_count"],
    ("pause",): [f"text_{n}" for n in range(1, 7)],
    ("MP_scoreboard",): ["MP_score_icon", "MP_score_icon1", "MP_score_icon2", "title", "SEALs", "seal1", "Terrorists", "terrorist1"],
}
WORDS = ("text", "message1", "message2", "message3", "message4", "zoom", "range", "title", "SEALs", "seal1", "Terrorists", "terrorist1")


def u32(entry, at):
    return struct.unpack_from("<I", entry, at)[0]


def offsets(entry, at):
    begin, end = u32(entry, at), u32(entry, at + 4)
    return list(struct.unpack_from(f"<{(end - begin) // 4}I", entry, begin)) if begin <= end <= len(entry) and (end - begin) % 4 == 0 else None


def key(name):
    return crc(name) if isinstance(name, str) else name


def near(a, b):
    return all(abs(x - y) < 0.01 for x, y in zip(a, b))


def check_lines(root, claim):
    """A map's lines are a vector at B4 of its record, 40 after its routes; their points are in the map's box."""
    for path in sorted(root.rglob("*")):
        if path.suffix.upper() != ".ZDB":
            continue
        for _, entry in entries(path.read_bytes(), b"AIMm"):
            top, first, last = u32(entry, 0), u32(entry, 0x28), u32(entry, 0x2C)
            for i in range((last - first) // 0x20 if first <= last <= len(entry) else 0):
                low = struct.unpack_from("<3f", entry, first + 0x20 * i + 8)
                high = struct.unpack_from("<3f", entry, first + 0x20 * i + 20)
                at = u32(entry, top + 0x14 + 4 * i)
                begin, end = (u32(entry, at + 0xB4), u32(entry, at + 0xB8)) if at + 0xBC <= len(entry) else (1, 0)
                claim(begin <= end <= len(entry) and (end - begin) % 0x18 == 0, "a map's lines are a vector of 18-byte records at B4")
                for line in range(begin, end, 0x18) if begin <= end <= len(entry) and (end - begin) % 0x18 == 0 else ():
                    p0, p1 = u32(entry, line), u32(entry, line + 4)
                    fits = p0 <= p1 <= len(entry) and (p1 - p0) % 8 == 0
                    claim(fits, "a line's points are a vector of 8-byte records")
                    for p in range(p0, p1, 8) if fits else ():
                        cell, part = u32(entry, p), u32(entry, p + 4)
                        x = low[0] + ((cell >> 6 & 0x1FFF) + (part & 15) / 10) * 10
                        z = low[2] + ((cell >> 19) + (part >> 4 & 15) / 10) * 10
                        claim(low[0] - 1 <= x <= high[0] + 11 and low[2] - 1 <= z <= high[2] + 11, "a line's points lie in its map's box")


def main():
    seen, bad = collections.Counter(), collections.Counter()

    def claim(ok, what):
        seen[what] += 1
        bad[what] += not ok

    files = [p for p in sorted(pathlib.Path(sys.argv[1]).rglob("*")) if p.name.upper() == "KEYSTONE.ZDB"]
    claim(len(files) == 1, "the disc has one KEYSTONE.ZDB")
    if not files:
        print("  BAD no KEYSTONE.ZDB")
        return 1
    assets = [e for _, e in entries(files[0].read_bytes(), b"ASST")]
    claim(len(assets) == 1, "it has one ASST entry")
    entry = assets[0]
    roots = [at - 4 for at in range(4, len(entry) - NODE, 4) if u32(entry, at) == crc("HUD.mb")]
    claim(len(roots) == 1, "one node of the ASST entry is named HUD.mb")

    names = {crc(n): n for group in TREE.values() for n in group if isinstance(n, str)}
    names |= {crc(f"{p}{n}"): f"{p}{n}" for p, most in NUMBERED.items() for n in range(1, most + 1)}
    nodes, parents = {}, {}

    def walk(at, path):
        children = offsets(entry, at + 0x50)
        meshes = offsets(entry, at + 0x9C)
        claim(children is not None and meshes is not None, "a node's children and meshes are lists of offsets at +50 and +9C, each a begin and an end")
        nodes.setdefault(path, at)
        claim(at not in parents, "no node is under two parents")
        parents[at] = path
        for child in children or []:
            claim(child + NODE <= len(entry), "a child's offset is inside the entry")
            if child + NODE <= len(entry):
                walk(child, path + (u32(entry, child + 4),))

    walk(roots[0], ())
    claim(len(parents) == 268, "HUD.mb has 268 nodes below and with it")

    def children(path):
        at = nodes.get(tuple(key(n) for n in path))
        return [u32(entry, c + 4) for c in offsets(entry, at + 0x50)] if at is not None else None

    for path, wanted in TREE.items():
        got = children(path)
        claim(got is not None and [key(n) for n in wanted] == [g for g in got if g in names or g in map(key, wanted)], "a group's children, in order, as the spec lists them")

    def meshes(path):
        at = nodes.get(tuple(key(n) for n in path))
        return len(offsets(entry, at + 0x9C)) if at is not None else -1

    def place(path):
        at = nodes.get(tuple(key(n) for n in path))
        return struct.unpack_from("<3f", entry, at + 0x40) if at is not None else (float("nan"),) * 3

    for path in nodes:
        if path and path[-1] in {crc(w) for w in WORDS} | {h for h, n in names.items() if n.startswith("text") or n == "tcm_text"}:
            claim(len(offsets(entry, nodes[path] + 0x9C)) == 0, "a node that places a line of text has no mesh")
    for path in (("compass", "player"), ("compass", 0xE521309C), ("tacmap", "SEAL_1")) + tuple(("tacmap", f"objective_{n}") for n in range(1, 17)):
        claim(near(place(path)[:2], (162.5, 80.0)), "the compass and the map's signs stand at x 162.5, y 80")
    for path in (("compass", 0xE521309C, "plate"), ("compass", 0xE521309C, "SEAL_1")) + tuple(("compass", 0xE521309C, f"objective_{n}") for n in range(1, 18)):
        claim(meshes(path) == 1, "each sign of the compass is one mesh")
    for n in range(1, 5):
        claim(near(place(("messageWindow", f"message{n}")), (-122.91, 82.19 + 9.5 * (n - 1), 0)), "the message lines are 9.5 apart, the first lowest")
    for n in range(1, 4):
        claim(near(place(("gameupdatebox", f"text_game_update{n}")), (-94.71, -99 + 10 * (n - 1), 0)), "the game update lines are 10 apart, the first lowest")
    claim(near(place(("gameupdatebox",)), (0, 0, 9)), "the game update box stands 9 nearer")
    for n in range(1, 7):
        claim(near(place(("pause", f"text_{n}")), (0, 30 - 10 * n, 0)), "the pause lines are 10 apart from y 20 down")
    for n in range(1, 11):
        left, right = place(("TCM", f"tcm_{n}")), place(("TCM", f"tcm_{n + 10}"))
        claim(near(right, (-left[0], left[1], left[2])) and left[0] < 0, "the team menu's 20 slots are two arcs, 11 to 20 the mirror of 1 to 10")
        claim(near(place(("TCM", f"tcm_{n}", "text")), (-8.8, -2.5, 0)) and meshes(("TCM", f"tcm_{n}", "icon")) == 1, "each slot has a text at (-8.8, -2.5) and an icon")
    for n in (1, 2):
        claim(meshes(("teammateInfoBox", f"teammate{n}", "healthmeter")) == 1, "each teammate's box has a health meter of one mesh")
    claim(near(place(("teammateInfoBox", "teammate1", "text")), (80.14, -86.71)) and near(place(("teammateInfoBox", "teammate2", "text")), (80.14, -102.96)),
          "the names stand at x 80.14, y -86.71 and -102.96")

    check_lines(pathlib.Path(sys.argv[1]), claim)

    for what, n in seen.items():
        print(f"  {'BAD' if bad[what] else 'ok '} {what}: {n - bad[what]} of {n}")
    return 1 if sum(bad.values()) else 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: check_ui_hud_ftb1.py DIRECTORY")
    sys.exit(main())
