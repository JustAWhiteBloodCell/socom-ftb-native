#!/usr/bin/env python3
"""Play the fourth mission to its end, as watch_gameplay_mission.py does the first, and check what is new in it.

Takes an FTB2 ISO, its extracted files, and the state that watch_gameplay_mission3.py saves at the start of that mission.
"""
import pathlib
import struct
import sys
import zlib

from psp import HarnessError, launch
from watch_gameplay_common import Claims, stick
from watch_gameplay_mission import Mission, deploy_next, named_node

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "re"))
from check_gameplay_missions import groups, objectives, tasks  # noqa: E402

STEALTH, EXTRACTION, STASH, BOAT, CAPTURE, VILLA = range(6)
TASK_CAPTURE, TASK_VILLA, TASK_EXTRACTION = 6, 8, 5
TRIES = 3
ENGAGE = 16  # the script sets 16 to 0 when he gives up: perhaps how far he shoots
EARLIER = (0xE1A4019C, 0x6F2B067F)  # a script tests that both are 2 before it makes the stash an objective


def main(disc, directory, state, next_state=None):
    claims = Claims()
    with launch(disc, stopped=True) as psp:
        psp.run_for(1_000_000)
        psp.load(state)
        stick(psp)
        psp.run_for(300_000)
        mission = Mission(psp, directory, "VILLA_SP")
        listed, task_list = list(objectives(mission.data)), list(tasks(mission.data))

        def value(i):
            return mission.value(listed[i][0])

        def active(i):
            return mission.campaign_value(listed[i][2])

        def index(name):
            return mission.indices.get(zlib.crc32(name.encode()))

        start = mission.where(1)
        claims.check(mission.level_there(), "the level is in memory")
        claims.check(all(mission.campaign_value(h) == 2 for h in EARLIER), "the two variables of earlier missions are 2")
        claims.check([i for i in range(6) if active(i) == 1] == [EXTRACTION, BOAT, CAPTURE, VILLA], "four objectives are active, the stash is not")
        claims.check(task_list[TASK_CAPTURE][1] == 2, "the capture is a task of kind 2")
        for name in groups(mission.data):
            for k in range(12):
                if name.startswith(b"gr_Pop_") and (i := index(f"{name.decode()}_Dyn_{k}")) is not None:
                    mission.kill(i)
                    psp.run_for(200_000)
        for name in ("sbathroom_Dyn_0", "GardenGuard_Dyn_0", "DancinDude_Dyn_0"):
            mission.kill(index(name))
            psp.run_for(200_000)
        mission.heal()
        claims.check(value(VILLA) == 0 and value(BOAT) == 0, "with the guards dead nothing is done")

        # The boat is disabled by the teammate: Circle for the orders, Right for the one on offer, Cross to give it.
        boat = named_node(mission, zlib.crc32(b"disable_boat"))
        mission.stand_by(boat, (18,))
        psp.write(mission.object_at(1) + 0x18, struct.pack("<3f", boat[0] + 20, boat[1], boat[2] + 10))
        psp.run_for(800_000)
        mission.tap(square=True)
        psp.run_for(3_000_000)
        claims.check(value(BOAT) == 0, "Square does nothing to the boat here")
        for _ in range(3):  # the order is not always taken
            for button in ("circle", "right", "cross"):
                psp.press(button, 6, 800_000)
            for _ in range(4):
                psp.run_for(5_000_000)
                mission.heal()
                if value(BOAT):
                    break
            if value(BOAT):
                break
            mission.stand_by(boat, (18,))
            psp.write(mission.object_at(1) + 0x18, struct.pack("<3f", boat[0] + 20, boat[1], boat[2] + 10))
            psp.run_for(800_000)
        claims.check(value(BOAT) == 1, "an order to the teammate beside it does it")

        number = task_list[TASK_VILLA][2][0]
        upper = mission.region_middle(number, 50.0)
        mission.go(*upper, 50.0)
        psp.run_for(2_500_000)
        claims.check(value(VILLA) == 0, "in the villa's region, but one floor up, it is not done")
        mission.go(*mission.region_middle(number, 3.0), 3.0)
        psp.run_for(2_500_000)
        claims.check(value(VILLA) == 1, "on the ground floor of it, it is")
        mission.heal()

        # Seen one floor up, he runs for the boat, or gives up where he is. He is followed.
        mission.parked = start
        man = index("Hangman1_Dyn_0")
        claims.check(value(CAPTURE) == 0, "the capture is not done")
        # What he does differs from run to run. A try that misses him, or ends the mission, is taken back and counted.
        before = state.with_name("mission4-capture.ppst")
        psp.save(before)
        done = False
        for number_of_try in range(1, TRIES + 1):
            try:
                mission.set_param(man, ENGAGE, 0)
                done = any(mission.restrain(man) for _ in range(3))
            except HarnessError:  # no script waits any more: the mission has failed
                done = False
            if done:
                break
            psp.load(before)
            stick(psp)
            psp.run_for(300_000)
        print(f"  reported: tries needed for the capture: {number_of_try if done else f'more than {TRIES}'}")
        psp.run_for(2_000_000)
        claims.check(done and value(CAPTURE) == 1, "kind 2: restraining the man does it")
        for _ in range(8):  # both are healed on the way: either death ends the mission
            psp.run_for(2_000_000)
            mission.heal()
        claims.check(active(STASH) == 1 and value(STASH) == 0, "then the stash is active, as both variables are 2")
        psp.run_for(1_000_000)
        mission.stand_by(named_node(mission, zlib.crc32(b"gn_C4_A")), (14, 18, 20))
        mission.tap(square=True)
        psp.run_for(3_000_000)
        away = mission.region_middle(task_list[TASK_EXTRACTION][2][0])
        mission.go(*away)
        psp.run_for(3_000_000)
        claims.check(value(STASH) == 0 and value(EXTRACTION) == 0, "in the extraction region before the charge has gone off, nothing is done")
        psp.run_for(14_000_000)
        claims.check(value(STASH) == 1, "the charge has gone off")
        for _ in range(4):
            if value(EXTRACTION) == 1:
                break
            psp.run_for(4_000_000)
        claims.check(value(EXTRACTION) == 1 and mission.level_there(), "the extraction is done with the level still there")
        psp.run_for(30_000_000)
        claims.check(not mission.level_there(), "30 s later the level is gone: the mission has ended")
        if next_state and not mission.level_there():
            psp.run_for(15_000_000)
            deploy_next(psp, next_state)
    return claims.done()


if __name__ == "__main__":
    if len(sys.argv) not in (4, 5):
        sys.exit("usage: watch_gameplay_mission4.py ISO DIRECTORY STATE [STATE to save at the start of the next mission]")
    sys.exit(main(*(pathlib.Path(a) for a in sys.argv[1:])))
