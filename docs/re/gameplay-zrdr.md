# ZRDR entries: structured data

FTB2. Static: `tools/re/check_gameplay_zrdr.py`, all 176 entries, no exceptions. Live:
`tools/harness/watch_gameplay_zrdr.py`, 30 of 30 claims. Little-endian, offsets from the start of the entry. The container is
in [zdb.md](zdb.md). One format of data files (settings, mission definitions); not code. FTB1 not looked at.

## Layout

An entry is one tree of 8-byte nodes; the first node, at 0, is a list, the top.

| Offset | Meaning | Confidence |
|---|---|---|
| 00 | Type, 16 bits, below: 1 integer, 2 float, 3 string, 4 list; bit 7 (80) on the top of half the entries, meaning unknown | confirmed |
| 02 | Number of children of a list, else 0 | confirmed |
| 04 | Integer, float, offset of the string, or offset of the first child | confirmed; floats `likely` |

| Offset of the entry | Meaning | Confidence |
|---|---|---|
| 08 | The same value in all, probably an address of the build tool | guess |
| 0C | 40 | confirmed |
| 10, 14 | Offset of the first string; equal | confirmed |
| 18 | Zero | confirmed |
| 1C | Unknown, differs | unknown |
| 40 | One offset per string, ascending, up to the strings | confirmed |

Strings end in zero and follow each other. Zeros fill up to the first list. From there to the end every byte is in
exactly one node (confirmed). 2,453 of 37,038 strings are named by no node. Controls: 12-byte nodes, the count in byte 3
and strings one byte further match no entry.

Lists that are records alternate a string key and a list with its value or values. Some keys are written as comments.
A whole number can be stored as an integer where the game uses a float (gravity), so a reader must accept both.

## All of an entry

What a writer must keep to give back the same bytes. Static: `tools/re/check_dsl_zrdr.py` writes every entry anew from its
strings and its tree with every place worked out again, and all 176 come out byte for byte (R1); with the first string made
longer, all 176 read back the same but for it (the move test). `disc_dsl` does the same through the mission language's
source. Confirmed, by those runs.

- The zeros after the strings fill up to a multiple of 16; the top's children start there.
- A list's children are placed when the list is reached, going node by node and depth first, each list's children as one
  run of nodes. So the runs come in the order of a walk of the tree that visits a node before what is below it.
- A list with no children points where the next run would go: the end of what is placed so far (3,005 of 3,005).
- The strings are each once in the table (no two the same text), and in 175 of 176 entries in the order their nodes first
  name them on that walk, with the strings no node names among them where they stand; one entry has an order of its own.
- The words from 20 to 3C of the head are zero in all; 1C is 1 in some and 2A2A2A01 in others, meaning unknown.

## The dynamics entry

In `AUX_ZRDR.ZDB`. The game keeps a table at 08D60020 with converted values. 18 fields equal the entry's (confirmed); that
the table is read from the entry was not watched. Changing a value in the table changes only what it says (confirmed for
those marked):

| Field | Effect | Stored as | Confidence |
|---|---|---|---|
| `gravity` 235 | fall acceleration | as is | confirmed |
| `max_slope` 40 | slope limit, see [collision](gameplay-collision.md): raised to 0.95 in the table, a stander on 0.79 slid | cosine | one-off poke |
| `turn_maxrate` 1.5, `stand_turn_factor` 1.2, crouch 0.9, prone 0.6 | scale the turn rate | as is | confirmed, prone by value only |
| `rotation_throttle_scalar` 0.2, `_exponent` 5 | shape the turn rate | as is | confirmed |
| `max_aim_pitch` 60, `min_aim_pitch` -70, `init_aim_pitch` -1.167 | limits and rest of the look pitch | radians | max confirmed |
| `cam_offset_stand_x`, `_y`, `_z` 2, 8, 18 | eye right, up, back: **twice** x, and y and z once | as is | confirmed |
| `cam_lookatoffset` 0, -10, -1000 | tilts the eye by atan(10/1000) = 0.57 degrees, which is why the pitch limits measure 59.4 and -70.6 and rest -1.7 | as is | likely, one-off |
| `step_height` 6.5 | none found | as is | guess, from its name |

Turn law, t the stick deflection from [player](gameplay-player.md), u = 0.92082 t:

    rate = 2.5798 * turn_maxrate * stance_factor * (scalar u + u^exponent)      radians/s

It predicts six changed cases within 0.2% (confirmed). The constants 2.5798 and 0.92082 come from no entry found; a sensitivity
setting is a `guess`. Moving forward, u shrinks (by 0.80 at t = 0.69, 0.78 at full stick): one factor fits both terms
(`likely`, one point). What the factor is computed from is unknown.

**Names are not evidence.** `movement_sphere_radius` is 5.0 and `altitude_sphere_radius` 4.0, but the body rests as a
sphere of 6. No float of the table, made 1.5 times, changed the radius, the start-up or the moving speeds. Those come from
elsewhere, the speeds perhaps from animation data (`guess`). `lower_x_accel` and the like did not change them either.

## The controller entry

Pairs a control, sometimes a modifier (`L1`, or `!` for not held) and a state (rising, falling, held), with an action.
Read off it, not all tried: stick x rotates, with L strafes; R holds target lock; cross fires; right toggles free look
(tried); up and down zoom; triangle changes stance (tried); square acts; circle gives team commands; select opens the map.
That the game uses it was not tested.

## Mission entries

137 entries named `mission.rdr` describe one mission each: what to load, AI parameters, weapon lists, help texts by key and
named variables. In the mission looked at the lists of actions are empty. The logic is in ZANM entries: see
[gameplay-script.md](gameplay-script.md).
