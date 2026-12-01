#!/usr/bin/env python3
"""Check docs/re/gameplay-collision.md against the running game. Takes an FTB2 ISO and its extracted files.

Walks the player about and compares its height with the level's polygons, then moves one polygon in memory and sees
whether the player follows, drops the player on slopes, and walks it into walls. Compares numbers only.
"""
import collections
import math
import pathlib
import random
import struct
import sys

from psp import USER_RAM, USER_RAM_SIZE, launch
from watch_gameplay_common import (LOCAL_VELOCITY, MOVE_STATE, POSITION, STAND, Claims, position, start, stick, u32, vector,
                                   yaw)

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_collision import entries, normal, polygons, worlds  # noqa: E402

RADIUS, SKIN, LIMIT = 6.0, 0.3, math.cos(math.radians(40))
SINKS, WADED = 21, 15  # materials that let the player sink, and through; see the spec
GRID = 50


class World:
    def __init__(self, entry):
        self.polygons = [p for root in worlds(entry) for p in polygons(entry, root)]
        self.cells = collections.defaultdict(list)
        for i, p in enumerate(self.polygons):
            xs, zs = [v[0] for v in p[3]], [v[2] for v in p[3]]
            for gx in range(int(min(xs) // GRID), int(max(xs) // GRID) + 1):
                for gz in range(int(min(zs) // GRID), int(max(zs) // GRID) + 1):
                    self.cells[gx, gz].append(i)

    def under(self, x, z):
        """(height, size of the normal's y, polygon) of every polygon above or below a point."""
        out = []
        for i in self.cells.get((int(x // GRID), int(z // GRID)), ()):
            corner = self.polygons[i][3]
            sides = {(b[0] - a[0]) * (z - a[2]) - (b[2] - a[2]) * (x - a[0]) > 0 for a, b in zip(corner, corner[1:] + corner[:1])}
            n = normal(corner)
            if len(sides) == 1 and n and abs(n[1]) > 1e-4:
                a = corner[0]
                out.append((a[1] - (n[0] * (x - a[0]) + n[2] * (z - a[2])) / n[1], abs(n[1]), self.polygons[i]))
        return out

    def near(self, x, z, reach):
        cells = [(gx, gz) for gx in range(int((x - reach) // GRID), int((x + reach) // GRID) + 1)
                 for gz in range(int((z - reach) // GRID), int((z + reach) // GRID) + 1)]
        return [self.polygons[i] for i in {i for c in cells for i in self.cells.get(c, ())}]


def rests_at(height, ny):
    """Where the feet are if a sphere at the feet rests on a plane with that height under the player."""
    return height + RADIUS * (1 / ny - 1)


def material(polygon):
    return polygon[1] >> 10 & 63


def center(corner):
    return tuple(sum(v[k] for v in corner) / len(corner) for k in range(3))


def edge_distance(corner, at):
    return min(abs((b[0] - a[0]) * (at[2] - a[2]) - (b[2] - a[2]) * (at[0] - a[0])) / (math.hypot(b[0] - a[0], b[2] - a[2]) or 1e-9)
               for a, b in zip(corner, corner[1:] + corner[:1]))


def closest(p, corner):
    """Distance from a point to a convex polygon."""
    return min(to_triangle(p, corner[0], b, c) for b, c in zip(corner[1:], corner[2:]))


def to_triangle(p, a, b, c):
    def sub(u, v):
        return tuple(x - y for x, y in zip(u, v))

    def dot(u, v):
        return sum(x * y for x, y in zip(u, v))

    def to_edge(u, v):
        edge, off = sub(v, u), sub(p, u)
        t = max(0.0, min(1.0, dot(edge, off) / (dot(edge, edge) or 1e-9)))
        return math.dist(p, tuple(x + t * y for x, y in zip(u, edge)))

    n = normal([a, b, c])
    if n:
        sides = []
        for u, v in ((a, b), (b, c), (c, a)):
            edge, off = sub(v, u), sub(p, u)
            cross = (edge[1] * off[2] - edge[2] * off[1], edge[2] * off[0] - edge[0] * off[2], edge[0] * off[1] - edge[1] * off[0])
            sides.append(dot(cross, n))
        if all(x >= 0 for x in sides) or all(x <= 0 for x in sides):
            return abs(dot(n, sub(p, a)))
    return min(to_edge(a, b), to_edge(b, c), to_edge(c, a))


def put(psp, x, y, z):
    psp.write(POSITION, struct.pack("<3f", x, y, z))


def face(psp, wanted):
    for _ in range(16):
        off = math.degrees(math.remainder(wanted - yaw(psp), 2 * math.pi))
        if abs(off) < 0.7:
            break
        amount, rate = (0.95, 165) if abs(off) > 25 else (0.6, 29) if abs(off) > 4 else (0.35, 8.5)
        stick(psp, -math.copysign(amount, off), 0)
        psp.run_for(int(max(13_000, min(abs(off) / rate, 0.9) * 1e6)))
        stick(psp)
        psp.run_for(30_000)


def loaded_level(psp, directory):
    ram = b"".join(psp.read(USER_RAM + at, 0x100000) for at in range(0, USER_RAM_SIZE, 0x100000))
    for path in sorted(directory.rglob("*")):
        if path.suffix.lower() == ".zdb":
            for tag, _, entry in entries(path.read_bytes()):
                if tag != "ISLE":
                    continue
                for root in worlds(entry):
                    for polygon in (p for p in polygons(entry, root, instances=False)):
                        corners_at = struct.unpack_from("<I", entry, polygon[0] + 0x14)[0]
                        found = ram.find(entry[corners_at:corners_at + 16 * len(polygon[3])])
                        # The first few polygons are enough to tell; the base must agree with a second look.
                        if found >= 0:
                            base = USER_RAM + found - corners_at
                            probe = len(entry) // 2 & ~15
                            same = sum(ram[base - USER_RAM + probe + k] == entry[probe + k] for k in range(0x4000))
                            if same > 0x2400:  # 0x2969 in FORT_SP, where much of it is pointers
                                return path.parent.name, entry, base
                        break
    return None


def walk(psp, world, claims):
    rng, spots = random.Random(5), []
    start(psp, STAND)
    for _ in range(40):
        stick(psp, *rng.choice(((0, 1), (0.75, 1), (-0.75, 1), (0, 1), (0.9, 0.6), (-0.9, 0.6), (0, -1))))
        for _ in range(6):
            psp.run_for(150_000)
            spots.append(position(psp))
        stick(psp)
        psp.run_for(400_000)
    tests = (("", 0, RADIUS), ("37 units off", 37, RADIUS))
    kept, dropped = [], collections.Counter()
    for x, y, z in spots:
        # Where the sphere can rest on one thing only: not on a material that sinks, nor beside a slope too steep to
        # stand on, where the player slides or jams. Decided from the level alone, not from how well it fits.
        around = [(closest((x, y + RADIUS, z), p[3]), p) for p in world.near(x, z, 14) if material(p) != WADED]
        if any(d < 9 and material(p) == SINKS for d, p in around):
            dropped["on material 21"] += 1
        elif any(d < 9 and abs((normal(p[3]) or (0, 1, 0))[1]) < LIMIT for d, p in around):
            dropped["beside something too steep"] += 1
        else:
            kept.append((x, y, z))
    print(f"  reported: {len(kept)} of {len(spots)} spots used; left out: {dict(dropped)}")
    for name, shift, radius in tests:
        gaps = [min((closest((x + shift, y + radius, z + shift), p[3]) for p in world.near(x + shift, z + shift, 14)
                     if material(p) != WADED), default=99) - radius for x, y, z in kept]
        good = sum(abs(g) < 0.05 for g in gaps)
        if not name:
            print("  reported: the gaps that are not:", [(round(g, 2), [round(v, 1) for v in k]) for g, k in zip(gaps, kept) if abs(g) >= 0.05])
        ok = good >= 0.95 * len(gaps) if not name else good < 0.4 * len(gaps)
        claims.check(ok and len(gaps) > 40, f"{'control, ' + name if name else 'a sphere of 6 whose lowest point is the feet touches the nearest polygon'}: {good} of {len(gaps)} within 0.05")


def edit(psp, world, base, claims):
    def settled():
        start(psp, STAND)
        stick(psp, 0, 0.3)
        psp.run_for(300_000)
        return position(psp)

    x, y, z = settled()
    _, _, below = min(world.under(x, z), key=lambda f: abs(f[0] - y))
    other = min((p for p in world.near(x, z, 60) if p[0] != below[0] and not p[5]
                 and edge_distance(p[3], (x, y, z)) > 25), key=lambda p: math.dist(center(p[3]), (x, y, z)))
    for name, polygon, want in (("the polygon below", below, 4.0), ("control, another polygon nearby", other, 0.0)):
        before = settled()[1]
        at = base + struct.unpack_from("<I", world.entry, polygon[0] + 0x14)[0]
        for k in range(len(polygon[3])):
            v = vector(psp, at + 16 * k)
            psp.write(at + 16 * k, struct.pack("<3f", v[0], v[1] + 4, v[2]))
        psp.run_for(300_000)
        rose = position(psp)[1] - before
        claims.check(abs(rose - want) < 0.3, f"{name} raised by 4: the player rises {rose:.2f}")


def materials(psp, world, base, claims):
    def change(polygon, number):
        psp.write(base + polygon[0] + 0xC, struct.pack("<I", polygon[1] & ~0xFC00 | number << 10))

    def settle(x, y, z):
        put(psp, x, y, z)
        stick(psp, 0, 0.3)
        psp.run_for(700_000)
        return position(psp)

    water = [p for p in world.polygons if material(p) == WADED and not p[5]]
    water = sorted(water, key=lambda p: -edge_distance(p[3], center(p[3])))[:4]
    for name, number in (("as it is", None), ("control, made material 12", 12), ("control, made material 11", 11)):
        depths = []
        for polygon in water:
            start(psp, STAND)
            x, y, z = center(polygon[3])
            if number is not None:
                for other in world.polygons:
                    if material(other) == WADED:
                        change(other, number)
            depths.append(settle(x, y + 4, z)[1] - y)
        ok = all(d < -1 for d in depths) if number is None else all(abs(d) < 0.05 for d in depths)
        claims.check(ok and len(water) == 4, f"dropped on a material 15 surface {name}: feet at {[round(d, 2) for d in depths]}")
    start(psp, STAND)
    x, y, z = settle(*position(psp))
    _, _, ground = min(world.under(x, z), key=lambda f: abs(f[0] - y))
    for number, want in ((12, 0.0), (SINKS, -0.8)):
        start(psp, STAND)
        change(ground, number)
        at = center(ground[3])
        rest = settle(at[0], at[1] + 6, at[2])[1]
        claims.check(abs(rest - at[1] - want) < 0.05, f"the ground made material {number}: feet at {rest - at[1]:.2f}, spec {want}")


def open_slopes(world, low, high):
    """Walkable polygons alone in their column, big enough to stand on, with a normal in a range."""
    for polygon in world.polygons:
        n = normal(polygon[3])
        if n and low < abs(n[1]) < high and material(polygon) != SINKS:
            at = center(polygon[3])
            if edge_distance(polygon[3], at) > 9 and len([f for f in world.under(at[0], at[2]) if abs(f[0] - at[1]) < 40]) == 1:
                yield polygon, at, n


def slopes(psp, world, claims):
    found = sorted(open_slopes(world, 0.72, 0.81), key=lambda f: abs(f[2][1]))
    for side, want in ((False, 5), (True, 1)):
        # The closest to the limit on each side.
        chosen = [f for f in found if (abs(f[2][1]) > LIMIT) == side]
        chosen = chosen[:6] if side else chosen[-6:]
        good, seen = 0, []
        for polygon, at, n in chosen:
            ny = abs(n[1])
            start(psp, STAND)
            put(psp, at[0], rests_at(at[1], ny) + 0.2, at[2])
            stick(psp, 0, 0.3)
            psp.run_for(100_000)
            stick(psp)
            psp.run_for(150_000)
            before = position(psp)
            state = u32(psp, MOVE_STATE) & 31
            psp.run_for(400_000)
            slid = math.dist(before[::2], position(psp)[::2])
            good += state == want and (slid > 0.5) == (want == 5)
            seen.append(round(ny, 4))
        claims.check(good == len(chosen) > 2, f"normal y {'above' if side else 'below'} cos 40 ({LIMIT:.4f}), {seen}: {good} of {len(chosen)} {'stand' if side else 'slide, state 5'}")
    # A wrong radius only shows where the ground is steep: by its error times 1/ny - 1.
    steep = sorted(open_slopes(world, 0.77, 0.92), key=lambda f: abs(f[2][1]))
    rests = []
    for polygon, at, n in steep[::max(1, len(steep) // 24)][:24]:
        ny = abs(n[1])
        start(psp, STAND)
        put(psp, at[0], rests_at(at[1], ny) + 0.1, at[2])
        stick(psp, 0, 0.25)
        psp.run_for(500_000)
        here = position(psp)
        on = min(world.under(here[0], here[2]), key=lambda f: abs(f[0] - here[1]), default=None)
        if on and on[2][0] == polygon[0] and edge_distance(polygon[3], here) > 6:
            rests.append((here[1], on[0], on[1]))
    for radius in (RADIUS, 5.0, 7.0, 0.0):
        good = sum(abs(y - height - radius * (1 / ny - 1)) < 0.05 for y, height, ny in rests)
        ok = good >= 0.8 * len(rests) if radius == RADIUS else good <= 0.2 * len(rests)
        claims.check(ok and len(rests) >= 10, f"{'' if radius == RADIUS else 'control, '}on slopes of ny 0.77 to 0.92 a sphere of {radius:.0f}: {good} of {len(rests)} within 0.05")
    uphill = list(open_slopes(world, 0.78, 0.96))
    uphill.sort(key=lambda f: abs(f[2][1]))
    results, wrong, full = [], 0, 65 * 39 / 103
    for polygon, at, n in uphill[::max(1, len(uphill) // 12)]:
        ny, sign = abs(n[1]), 1 if n[1] > 0 else -1
        for turn, scale in ((0, ny * ny), (math.pi, 1.0), (math.pi / 2, 1.0)):
            start(psp, STAND)
            face(psp, math.atan2(-n[0] * sign, -n[2] * sign) + turn)
            put(psp, at[0], rests_at(at[1], ny) + 0.05, at[2])
            stick(psp, 0, 0.5)
            psp.run_for(500_000)
            here = position(psp)
            on = min(world.under(here[0], here[2]), key=lambda f: abs(f[0] - here[1]), default=None)
            # Only while still on that plane.
            if on is None or on[2][0] != polygon[0] or u32(psp, MOVE_STATE) & 31 != 1:
                continue
            speed = -vector(psp, LOCAL_VELOCITY)[2]
            results.append(scale)
            wrong += abs(speed / full - scale) > 0.02
    claims.check(len(results) >= 8 and wrong <= len(results) // 10,
                 f"half stick on slopes: {len(results) - wrong} of {len(results)} at full speed across and down, normal y squared of it up")


def walls(psp, world, claims):
    rng = random.Random(4)
    choice = [p for p in world.polygons if (n := normal(p[3])) and abs(n[1]) < 0.05
              and max(v[1] for v in p[3]) - min(v[1] for v in p[3]) > 22]
    rng.shuffle(choice)
    stopped, tried, distances = 0, 0, []
    for polygon in choice:
        if tried == 24:
            break
        n, at = normal(polygon[3]), center(polygon[3])
        for sign in (1, -1):
            x, z = at[0] + sign * n[0] * 16, at[2] + sign * n[2] * 16
            ground = world.under(x, z)
            if len(ground) != 1 or ground[0][1] < 0.97 or abs(ground[0][0] - min(v[1] for v in polygon[3])) > 6:
                continue
            tried += 1
            start(psp, STAND)
            face(psp, math.atan2(-sign * n[0], -sign * n[2]))
            put(psp, x, ground[0][0] + 0.1, z)
            stick(psp, 0, 0.6)
            psp.run_for(1_200_000)
            here = position(psp)
            distances.append(round(sign * sum(n[k] * (here[k] - polygon[3][0][k]) for k in (0, 2)), 2))
            break
    stopped = sum(abs(d - RADIUS - SKIN) < 0.05 for d in distances)
    print("  reported: distance to the wall after walking at it for 1.2 s:", distances)
    # Many of these walls have something else in front of them, so they cannot all. But 6.3 must not be one distance of many.
    commonest = collections.Counter(distances).most_common(1)[0]
    claims.check(stopped >= 5 and abs(commonest[0] - 6.3) < 0.011, f"of {tried} walls, {stopped} stop the player 6.3 from them, the commonest distance {commonest}")


def main(disc, directory):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        start(psp, STAND)
        level = loaded_level(psp, directory)
        if level is None:
            print("no level of the disc is loaded")
            return 1
        name, entry, base = level
        world = World(entry)
        world.entry = entry
        print(f"{name}, level at {base:08x}, {len(world.polygons)} polygons")
        for part in (walk, edit, materials, slopes, walls):
            print(part.__name__)
            if part in (edit, materials):
                part(psp, world, base, claims)
            else:
                part(psp, world, claims)
        stick(psp)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("usage: watch_gameplay_collision.py ISO DIRECTORY")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
