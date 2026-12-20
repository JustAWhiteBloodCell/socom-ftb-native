# ACTN entries: which level nodes a mission starts without

FTB2, and FTB1's records in the section of that name. Evidence: `tools/re/check_actions.py` on all 55 ACTN entries
(1,608 records); live, `tools/harness/watch_actions.py` in one mission. Little-endian.

| Offset | Meaning | Confidence |
|---|---|---|
| 00, 04, 08 | 14, and twice the end of the list that starts there | confirmed |
| 0C | Zero | confirmed |
| 14 | Offsets of the records, which follow the list and fill the entry | confirmed |

A record is 100 bytes:

| Offset | Meaning | Confidence |
|---|---|---|
| 00, 04 | A class marker, and zero | likely, confirmed |
| 08 | Hash of the node it is about, or 0 | confirmed |
| 0C | Hash of a node, the first one again in 143 of 144: the one that one sees of it. The other is the bridge of VILLAGE_SP1, whose own node is not where the crosshair is when it is offered | likely |
| 10 | Hash of another node, in 144: the one that takes its place later (guess) | unknown |
| 14 | Name of a variable | confirmed in one place ([gameplay-missions.md](gameplay-missions.md)) |
| 24 | Name of a script, in those that are used in way 0 or 2 (3C, low four bits), and none in ways 10, 11 and 13. Using one starts the script with the variable as its own: in 1,003 of the 1,071 of missions for one player the script sets that to 1 itself, those of way 0 to 0 too, as a door would be | confirmed static; that it is started likely: the script of one sets off what its mission waits for, and nothing calls it |
| 58 | Bit 27: the node starts hidden. The low bits are the record's number in most | confirmed |
| 5C | Hash of the text that says what is done, or 0 | confirmed static: 1,381 of the 1,411 that are not 0 are of the table of texts (`watch_ui_prompts.py`) |
| 4C | Who can use it: a mask of sides, as in word D8 of a character ([people.md](people.md)). 100000 is the player's (84100006), 200000 the teammate's (84200006), FFFFFFFF anyone. Of way 2, 430 have the first, 426 the second; those of way 0, 9 and 11 all the last | confirmed: those of 100000 and 200000 that were tried, 1 and 4, were used by that one only, the 4 not by the player (missions 4, 9, 12, 13 of [gameplay-missions.md](gameplay-missions.md)) |
| others | Unknown | unknown |

1,338 of the 1,896 hashes name a node of the same directory's level; the rest probably name nodes of other variants.

## FTB1's records

FTB1's 61 ACTN entries (440 records) have the same list at 14, but their records are 116 bytes, so an entry's size
tells which layout it has (`tools/re/check_actions.py` on all of them: confirmed static).

| Offset | Meaning | Confidence |
|---|---|---|
| 00, 04 | A class marker, the same in all, and zero | confirmed static |
| 08 | Hash of the node it is about: 435 of the 440 are in the bytes of the directory's ISLE | likely |
| 0C, 10, 14, 28, 38, 4C | Zero: no node seen of it and no other node | confirmed static |
| 1C | One of a few hashes, none of them a script's; what it is was not found | unknown |
| 20 | Name of a variable: 342 of the 440 are in the bytes of the directory's ZANM | likely |
| 24 | Name of a script, or 0: 410 of the 424 that are not 0 are in the directory's ZANM | likely |
| 34 | Low half BEEF. Bits 16 to 19: the way of use, as FTB2's 3C; the doors' records have 0, as FTB2's, and those without a script A | likely, by the texts at 54 |
| 3C, 40 | How near, along the ground and up (-1: as may be), as FTB2's 44 and 48 | likely |
| 44, 48 | FFFFFFFF in all, so who uses it is not said here; the way says it (below) | confirmed static |
| 50 | Flags as FTB2's 58: bit 27, starts hidden, is in none | likely |
| 54 | The text that says what is done, itself, to the record's end, where FTB2 has a hash | confirmed static |
| 18, 2C, 30 | Values that look like what was in memory when the file was written: addresses and pieces of text | guess |

Whether a satchel is taken is not in word 34 as on FTB2: its bit 18 is part of the way, so the engine says no.
One door was watched in PPSSPP (one-off): the door of CHILE_VILLAGE whose node's translation is about (2617, 0, 2322), used from 18
in front of it with square held 0.15 s, from the state `ftb1-play.ppst`. The player's position that moves them is at 9B72FC8 in
that state; the record's word 20 holds the address of the variable's slot in RAM, whose top byte is its value. The variable
became 1 between 0.85 and 0.95 s after the press, and the door turned 90 degrees, away from the player, at a steady rate
in 1.0 s, as its script's turn (command 19) says. The script first plays (command 90, whose fourth operand is 0.65 s) and
then sets the variable, so the game starts the script some 0.05 to 0.15 s after the button is let go, where FTB2's
starts after 0.7 s (likely). Our engine waits each game's (`Rules::opening`): 0.7 s for FTB2, 0.1 s for FTB1.

In CHILE_VILLAGE the record that disables a generator names script 27c5f287, the only one that sets the variable 4e3791c4 to 1,
which seven guards' starting scripts wait for before they set off. So those guards move once the player disables a generator, not
before. In the game that script is one that waits to be called, and it had not started 5 to 30 s after the mission's restart (state
`o52-restart0`, its state word read every 5 s, one run, the player not moving); the engine keeps the record, as its script sets a
variable another script looks at (`sim::meaningful`), and starts the script when it is used.

FTB1's ways by the texts at 54, over the 439 records of the disc's 116-byte entries: 0, USE DOOR (96); 2, the player's (PLACE SATCHEL,
TRIGGER ALARM, OBTAIN ..., 41); 3, what the teammate does on an order (SABOTAGE 252, DEFUSE BOMB 14, DISABLE GENERATOR, TRUCK, RADIO or
EQUIPMENT 7); 4, PLANT BOMB (14); 10, photographs (15). That way 3 is the teammate's is confirmed for CHILE_VILLAGE's generator: in
PPSSPP (one run) its hint says to order the teammate; held circle with the crosshair on it gave the order DISABLE GENERATOR, and its script
27c5f287 started 70 s later (the teammate's walk), after which five more guards moved; the player's square did nothing. The rest of way 3
is likely, by the hint ("explosives, or equipment like this generator") and the texts. The engine reads way 3 as FTB2's way 2 with only
the teammate's side (`parseUsables`). Where the crosshair cannot be on its node, as at the generator, which is the level's own polygons with no node of
its own, the engine offers the order by the node's place: ahead, within the record's radius and 8 aside of the crosshair, as for a
satchel (`plantable`; ours, how near the game wants it was not measured). The order then starts its script when the teammate gets there.

## The rule

A mission starts without the first node of every record with bit 27, and without the other node of every record that
has one different from the first. In the one mission watched the game hid exactly 64 nodes, all 64 of them by this rule (61 by
the bit and 3 as other nodes), and showed none that the file hides (confirmed for that mission). The rule names 67: 3 more were
shown all the same. Their records belong to groups of which the mission seems to pick one (guess), so this is not in
the ACTN entry. In a state from just before, with the level loaded, nothing was hidden yet.

Read from the code in RAM (likely): the game goes through the records and shows or hides up to three nodes by a
record's state. When a mission has begun, of the records with bit 27 those whose variable (14) is 0 had their node shown, and those with 2 not: 2 and 61, and 4 and 59, in the
first and the fourth mission, but for one of way 13 that was not shown with 0 (one-off). They are what tasks to pick up and photograph are about: the ones that are in this
run have 0. That is why 3 were shown above. Setting those variables to 0, 1 or 2 later shows and hides nothing within half a second (one-off, 94 and 98 of them
together), so it is scripts that do it, by OBJECT_ACTIVE_STATE ([gameplay-script.md](gameplay-script.md)). A multiplayer level has one ACTN entry for each kind of game.

## Doors

Way 0 of use: 138 in the missions for one player. Their scripts ([gameplay-script.md](gameplay-script.md)) turn what they run for by OBJECT_MOTION_FROM_TO (19):

| Word of the command | Meaning | Confidence |
|---|---|---|
| 1 | FA in the high half, what the script runs for; 61 in the low half: relative to how it is. 60 and 0A are other ways | 61 confirmed for three doors; the others not looked into |
| 4 to 7 | A quaternion it turns from, none in these | layout likely |
| 8 to B | One it turns to: about its own y | confirmed for three doors |
| D | In how many seconds, at a steady rate | confirmed for three doors, within 0.03 |

With the variable at 0 the script sets it to 1 and turns it one way; with 1 it sets 0 and turns it back, in other times (confirmed for three doors).
Either is offered when the crosshair is on the door as it is turned, its point up to 40 or 41 from the player along the ground (confirmed: 38 and not 43, opening three doors; one-off:
40 and not 41 at one door from either side, some 42 shutting it). The edges of the door are seen from 4 to the right of the player (one-off). The 30 at 44 of the record of that door is no limit (one-off).
In our engine the scripts of all 89 doors that have polygons in the 14 missions open and shut them. Other objects of way 0 have none; most of those are not in their level. The variable is 1 some 0.7 s after the button,
when the door begins to turn (one-off, three doors). Commands 8C, 80 and 90 before that were not looked into.
