#!/usr/bin/env python3
"""Play the tenth mission that the menus of FTB2 offer, VILLAGE_SP2, to its end, from its files
(docs/re/gameplay-missions.md). Takes an FTB2 ISO, its extracted files, and the start of that mission.
"""
import math
import pathlib
import sys

from psp import launch
from watch_gameplay_common import Claims, stick, u32
from watch_gameplay_mission import deploy_next
from watch_gameplay_mission2 import named_node
from watch_gameplay_mission5 import DONE, unhurt
from watch_gameplay_mission7 import named_regions
from watch_gameplay_mission8 import WOUNDED, Play

FOLDER = "VILLAGE_SP2"
PLAZA, SLUMS, HELP, PHOTO, CHURCH, RAID, APPROACH = 0, 1, 3, 4, 5, 6, 7  # objectives
FIRST = 0x60815C0  # the region that a script waits for the player in
MARKED = 0x80000  # a bit of word D8 of those who are to be helped
RAIDERS = [f"raid_Dyn_{k}" for k in range(12)]
OTHERS = ["slumsnipes1_Dyn_0", "slumsnipes2_Dyn_0", "slumsnipes3_Dyn_0", "aptsnipes1_Dyn_0", "aptsnipes2_Dyn_0", "aptsnipes3_Dyn_0", "wesley_Dyn_0", "windowguy_Dyn_0"] + [
    f"{group}_Dyn_{k}" for group in ("windowdudes", "windowdudes2") for k in range(3)]


def in_sight(play, index, until):
    """Stands around someone at places that a line to them is free from, facing them, until something is so."""
    mission = play.mission
    for away in (30, 20, 45):
        x, y, z = mission.where(index)
        for k in range(12):
            px, pz = x + away * math.sin(k * math.pi / 6), z + away * math.cos(k * math.pi / 6)
            floor = mission.ground(px, pz, y)
            if floor is None or abs(floor - y) > 8 or mission.room(px, pz, floor) < 2:
                continue
            mission.go(px, pz, floor, 400_000)
            unhurt(mission)
            mission.face(x, z)
            if play.wait(3, until):
                return True
    return False


def main(disc, directory, state, next_state=None):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        psp.run_for(1_000_000)
        play = Play(psp, directory, FOLDER)
        mission = play.mission
        regions = named_regions(next(p for p in directory.rglob("SP2.ZDB") if p.parent.name == FOLDER).read_bytes())
        night = play.index("NIGHTOWL_Dyn_0")
        guards = [play.index(f"Guards_Dyn_{k}") for k in range(3)]
        every = (PLAZA, SLUMS, HELP, PHOTO, CHURCH, RAID, APPROACH)
        claims.check(mission.level_there() and [play.value(i) for i in every] == [0] * 7, "the level is there and nothing is done")
        claims.check([play.active(i) for i in every] == [0, 0, 1, 0, 0, 0, 1], "to go there and to help the wounded are the objectives")
        for name in OTHERS:
            if play.index(name) is not None:
                mission.kill(play.index(name))
                psp.run_for(100_000)

        # Another wounded one lies with the guards, who are not to be woken.
        lying = [i for i in range(2, 49) if mission.stance(i) == WOUNDED and play.health(i) == 0 and u32(psp, mission.object_at(i) + 0xD8) & MARKED]
        claims.check(len(lying) >= 8, f"{len(lying)} wounded people lie around: {lying}")
        helped = 0
        for i in lying:
            if play.value(HELP) == 1:
                break
            if play.heal(i):
                helped += 1
                play.wait(5)
                claims.check(play.value(HELP) == (helped >= 5), f"with {helped} healed the objective of helping is {play.value(HELP)}")

        task = play.all_tasks(PHOTO)[0]
        mission.photograph(named_node(mission, play.node(task)), lambda: play.variable(task) == DONE)
        claims.check(play.wait(5, lambda: play.value(PHOTO) == 1), "a photo (bonus)")

        claims.check(play.active(PLAZA) == play.active(SLUMS) == 0, "he is not yet an objective")
        claims.check(play.enter(FIRST, lambda: play.active(PLAZA) or play.active(SLUMS), 40), "in a region he is")
        claims.check(play.active(PLAZA) + play.active(SLUMS) == 1 and play.active(APPROACH) == 0, f"at one of two places: {'the plaza' if play.active(PLAZA) else 'the slums'}; going there is no objective any more")
        # Standing in their sight the mission was lost in two runs, so they are killed from here.
        for i in guards:
            mission.kill(i)
            play.wait(1)
        claims.check(not play.wait(8, lambda: play.value(PLAZA) == 1), "the three guards dead, out of sight, do not do it")
        claims.check(in_sight(play, night, lambda: play.value(PLAZA) == 1), "with him in view then it is done")
        claims.check(play.value(SLUMS) == 1, "for both places, which have one variable")

        psp.save(state.with_name("mission10-found.ppst"))
        claims.check(play.value(CHURCH) == 0, "the church is not done")
        people = [play.index(n) for n in ("Churchy1_Dyn_0", "Churchy1_Dyn_1", "Churchy2_Dyn_0")]
        for k, i in enumerate(people):
            claims.check(play.value(CHURCH) == 0, f"nor with {k} of its three people restrained")
            mission.restrain(i)
            play.wait(5)
        claims.check(play.wait(20, lambda: play.value(CHURCH) == 1), "with the third it is")
        claims.check(play.wait(40, lambda: play.active(RAID) == 1), "and the raid becomes an objective")
        psp.save(state.with_name("mission10-church.ppst"))
        claims.check(play.enter(regions["CHURCHMAIN"], lambda: False, 5) is False, "the player is in the church")
        began, dead = psp.status()["us"], set()
        while play.value(RAID) == 0 and psp.status()["us"] - began < 500e6:
            play.wait(4)
            for p in people:  # the raiders shoot at them
                psp.write(mission.object_at(p) + 0xA48, b"\0\0\x7a\x44")
            for name in RAIDERS:
                i = play.index(name)
                if i is not None and play.health(i) > 0 and math.dist(mission.where(i), mission.where(0)) < 600:
                    mission.kill(i)
                    dead.add(i)
        claims.check(play.value(RAID) == 1, f"the raid is done {(psp.status()['us'] - began) / 1e6:.0f} s after that, with {len(dead)} of 12 raiders killed as they came")
        claims.check(play.ended(90), "then the level leaves memory")
        if next_state:
            psp.run_for(20_000_000)
            deploy_next(psp, next_state)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (4, 5):
        sys.exit("usage: watch_gameplay_mission10.py ISO DIRECTORY STATE [STATE to save at the start of the next mission]")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
