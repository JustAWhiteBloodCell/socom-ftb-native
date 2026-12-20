#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

// Numbers of the game, from docs/re/. Distances in level units, times in seconds, angles in radians. Those marked as ours
// are not known from the game.
namespace socom::sim::rules {

inline constexpr float kStep = 1.0f / 60;  // ours: the game has no fixed step
inline constexpr float kHalfTurn = 3.14159265f;
inline constexpr float kEnding = 10;    // seconds after the last objective that a mission ends
inline constexpr float kLost = 7.6f;       // after it has failed
inline constexpr float kObjectiveLost = 6;  // from the failure of an objective that counts to that of the mission
// Of who is dazzled: how white it is right by it and how much less for each unit away, how fast that goes, and what is left of it for who looks away. Cowering, and how many who were in a fight give up. Within what was seen.
inline constexpr float kDazzle = 1.9f, kDazzleLess = 0.007f, kDazzleGoes = 0.4f, kDazzleAway = 0.5f, kCowering = 4.86f, kGivesUp = 0.5f, kMostDazzle = 4;
// Gas: until it reaches people, how long it hangs, which is ours, and how long they cough.
inline constexpr float kGasSpreads = 1.6f, kGasHangs = 12, kSmokeHangs = 14.6f, kSmokeRadius = 100, kCoughing = 4.4f;
inline constexpr float kReels = 0.55f;       // after a hit on the torso
inline constexpr float kOwnFall = 0.8f;      // ours, within what was seen: how often who is shot in the head or a limb has a fall of that
inline constexpr float kResultLost = 1.5f;   // from when scripts say so to its end
inline constexpr float kMateDown = 19;      // for which someone struck down can wait
// The state INSTATE asks of one who is restrained: Fireteam Bravo 2's (missions-ftb1.md, Scripts).
inline constexpr std::uint32_t kRestrainedState = 0x16;
inline constexpr std::uint8_t kLoadout = 1;
inline constexpr float kMapEdge = 10;   // ours: how far above or below a map's box still counts

// gameplay-collision.md
inline constexpr float kBody = 6;           // radius of the sphere that stands
inline constexpr float kWall = 6.3f;        // radius of the two spheres that keep away from walls
inline constexpr std::array<float, 2> kWallHeights{8.6f, 13.6f};  // of their middles over the feet
inline constexpr float kHolds = 0.6428f;    // what is less up than this holds nobody, it is a wall
inline constexpr float kOver = 0.486f;       // edges more up than this are not walls: what is low is gone over
inline constexpr float kUnder = -0.165f;    // nor edges that are more down than this
inline constexpr float kCeiling = -0.85f;   // ours: faces that are more down than this are not walls
inline constexpr float kGround = 0.7660f;   // what is less up than this is too steep to stand on
inline constexpr std::uint32_t kWater = 15, kSoft = 21;  // materials
inline constexpr float kSink = 0.8f;        // into the soft one
inline constexpr float kTilt = 1.5707963f;  // how quickly the slope that counts for speed becomes the one that is there, per second
inline constexpr float kClimb = 6.5f;       // how high a step is: the game's teammate goes up 6.5 and not 6.6 (re/gameplay-ai.md, "On edges, steps and walls")
// Along a wall the game looks ahead by the step and this, and keeps its skin from what it sees (re/gameplay-collision.md, "Along a wall").
inline constexpr float kLookAhead = 10, kSkin = 0.1f;
// The teammate's probe ahead: from its feet raised 6.5, 1.4 times 3.5 past its step; what it meets less up than cos 40 is a wall
// (gameplay-collision.md, "The teammate at walls").
inline constexpr float kProbeHeight = 6.5f, kProbeReach = 1.4f * 3.5f, kProbeWall = 0.766f;
inline constexpr float kLeastAlong = 0.1f;  // shortest step a wall leaves the player that is taken (re/gameplay-collision.md, "Along a wall")
inline constexpr float kFriction = 0.8f, kFrictionless = 0.695f;  // what is less up than that has none
inline constexpr float kSlide = 170;        // ours: the fastest down what is too steep
inline constexpr float kRunUp = 50;         // the fastest that is run up it, and less the faster it slides

// gameplay-player.md
inline constexpr float kGravity = 235;
inline constexpr float kFastest = 10000, kLowest = 100000;  // ours: of falling
// What landing takes of health: so much for each unit a second of falling above the first, docs/re/gameplay-player.md.
inline constexpr float kHurtsFrom = 170, kHurtPerSpeed = 0.01475f;
inline constexpr int kDeadZone = 25;
inline constexpr float kStickRange = 103;
inline constexpr float kLeastStick = 0.001f;  // squared
struct Speeds {
	float forward, back, side;
	bool operator==(const Speeds &) const = default;
};
inline constexpr std::array<Speeds, 3> kSpeeds{{{65, 37, 65}, {65, 37, 65}, {11, 11, 5.5f}}};  // standing, crouching, prone
inline constexpr std::array<float, 3> kTurn{4.0f / 3, 1, 2.0f / 3}, kTurnMoving{1, 1, 0.5f};
// Turning in place, crouched: linear t + fifth t^5 for t the stick's counts past the dead zone over kStickRange, at most
// `most`; kTurn scales it by stance. This game's never reaches a cap.
inline constexpr float kStillLinear = 0.64138f, kStillFifth = 2.30563f, kStillMost = std::numeric_limits<float>::infinity();
// Turning while going forward, by how far the stick is past its dead zone. Between them it is ours. Measured standing:
// at full speed every stance but prone turns so (kTurnMoving), at half speed each by its kTurn over standing's.
struct TurnPoint {
	float counts, full, half;
	bool operator==(const TurnPoint &) const = default;
};
inline constexpr std::array<TurnPoint, 12> kTurnPoints{{{0, 0, 0}, {7, 0.0578f, 0.0562f}, {13, 0.1061f, 0.0981f}, {20, 0.1604f, 0.1405f},
	{32, 0.2492f, 0.2120f}, {45, 0.3481f, 0.3078f}, {58, 0.4671f, 0.4477f}, {71, 0.6322f, 0.6842f}, {83, 0.8614f, 1.0759f}, {90, 1.0493f, 1.4320f},
	{96, 1.2550f, 1.8435f}, {102, 1.5137f, 2.3804f}}};
// How long a change of stance takes: standing to crouching, crouching to prone, prone to standing.
inline constexpr std::array<float, 3> kStanceChange{0.797f, 0.820f, 0.918f};

// speeding-up.md
inline constexpr float kGain = 5, kGainNear = 1000;
inline constexpr float kLocked = 0.6f;  // with target lock held
// Going back and aside, in degrees from aside: where it starts to count as backing, and where it ends.
inline constexpr float kBacking = 35, kNotBacking = 10;
inline constexpr float kWading = 0.05f;        // slower by that for each unit that the feet are under water
inline constexpr float kSlowestWading = 0.3f;  // ours: no deeper water was seen
inline constexpr float kAcross = 1.25f;  // crawling: how much more the other way it takes to change the way

// gameplay-camera.md
inline constexpr float kPitchRate = 60 * 0.0174533f;
inline constexpr float kEyeRight = 3.99f, kEyeBack = 17.75f;
inline constexpr std::array<float, 3> kEyeHeights{19.7f, 13.25f, 9.0f};
inline constexpr float kPitchRest = -1.7f * 0.0174533f, kPitchLow = -70.6f * 0.0174533f, kPitchHigh = 59.4f * 0.0174533f;
// Crouching, the camera rises as the player moves, to the standing height as they run: its height by their speed (units a second), measured
// going forward; between them it is in proportion (ours).
struct CrouchedEye {
	float speed, height;
	bool operator==(const CrouchedEye &) const = default;
};
inline constexpr std::array<CrouchedEye, 5> kCrouchedMoving{{{0, 13.25f}, {8.2f, 16.77f}, {24.6f, 17.48f}, {40.4f, 18.79f}, {52.4f, 18.95f}}};

// Where the eye is when it looks up or down, standing: the pitch, up from the feet, back. Measured once.
struct EyePoint {
	float pitch, up, back;
	bool operator==(const EyePoint &) const = default;
};
// How much nearer than standing the eye is, by its height over the feet, in proportion between: a game whose eye comes in when
// crouching or lying (gameplay-camera.md). Keyed by the height so that it follows the eye's own move on a change of stance (ours).
struct EyeNearer {
	float height, nearer;
	bool operator==(const EyeNearer &) const = default;
};

inline constexpr std::array<EyePoint, 5> kEyePoints{{{kPitchLow, 32.7f, -2.6f}, {-24 * 0.0174533f, 26.0f, 11.8f}, {kPitchRest, kEyeHeights[0], kEyeBack},
													 {20 * 0.0174533f, 13.5f, 16.5f}, {kPitchHigh, 6.9f, 9.8f}}};
// Where the player's shot starts, by stance (standing, crouching, prone): up from the feet and ahead of them, in the middle of the
// body. It aims at where the camera's line of sight meets the world (gameplay-camera.md, "Sight and shots, both games").
struct ShotStart {
	float up, ahead;
	bool operator==(const ShotStart &) const = default;
};
inline constexpr std::array<ShotStart, 3> kShotStarts{{{15.90f, 3.50f}, {9.20f, 3.50f}, {4.00f, 4.54f}}};

// The top speed by the weight carried: whole up to `lightest`, less by up to `slowest` at `heaviest` and over, an empty first or
// second weapon's place counting as `noFirst` or `noSecond` (gameplay-player.md, "Top speed").
struct Load {
	float lightest = 0, heaviest = 0, slowest = 0;
	float noFirst = 0, noSecond = 0;
	bool operator==(const Load &) const = default;
};

// gameplay-ai.md
inline constexpr float kAwake = 600;  // ours, for those who are not against the player
inline constexpr std::size_t kMostAwake = 8;
// Who wakes otherwise than by points. heard: whoever hears a shot wakes, as far as its ammunition says (Arsenal). points: whether the
// points of gameplay-ai.md choose who else is awake, and may put them to sleep again. Fireteam Bravo 2's are not and so: a shot heard
// as far as 9000 woke nobody beyond its points (one-off); Fireteam Bravo 1's so and not, so nobody sleeps again (gameplay-ai.md,
// "Who is awake").
struct Waking {
	bool heard = false;
	bool points = true;
	// Who acts is set by the scripts' team commands (COMM) alone, who sleeps being who is dormant: FTB1's (animsets.md, Kinds of
	// character). Everyone starts awake, as nobody is dormant before the opening script.
	bool teams = false;
	bool operator==(const Waking &) const = default;
};
inline constexpr Waking kWaking{};
// Whom the teammate sees to fight, of its own accord (gameplay-ai.md, "Shooting"): within half this angle of where it faces, its cone
// 25 wide at the eye, or in front and going faster than 50 a second, or behind and within `behind`. Fireteam Bravo 2's teammate's
// profile angle of 90 is 117, kept to 90; it has no behind.
struct MateSight {
	float cone = 90 * 0.0174533f;
	float behind = 0;
	bool operator==(const MateSight &) const = default;
};
inline constexpr MateSight kMateSight{};
inline constexpr float kConeEye = 25, kSeenGoing = 50;
// What a kind of character (its hash, animsets.md) plays standing still where it is another action (its hash) than the one of
// the named clips. Fireteam Bravo 2 has none (likely, one guard watched); Fireteam Bravo 1's GUARD plays 43b9fe3c (open-items O52).
struct StillOf {
	std::uint32_t kind, action;
	bool operator==(const StillOf &) const = default;
};
struct Nearness {
	float radius, height;  // along the ground, and either way
	int points;
};
inline constexpr std::array<Nearness, 5> kNearness{{{20, 5, 100}, {60, 10, 50}, {100, 50, 14}, {150, 100, 5}, {300, 100, 3}}};
inline constexpr int kInViewPoints = 10, kAwakePoints = 2, kFirstPoints = 10, kLeastPoints = 3;
inline constexpr float kFarthest = 795, kFarthestUp = 100;  // ours for other missions than one: the first is 650, 795 or 890
inline constexpr float kViewAngle = 40.5f * 0.0174533f, kViewBack = 45;
inline constexpr float kTheirWalk = 9.7f, kStops = 2, kStopsMore = 1;
inline constexpr float kLooks = 4;  // ours: how long one who patrols stands to look at what they heard
inline constexpr float kSight = 170, kSightAngle = 60 * 0.0174533f;
inline constexpr float kShotsHeard = 230, kBlastsHeard = 70, kStepsHeard = 17, kLoudSpeed = 5, kTold = 250;
inline constexpr float kStartled = 3;  // that and as much again at most, from seeing someone fall to turning round
inline constexpr float kTheirTurn = 6;  // radians a second; half a turn is made in less than 0.6 s
inline constexpr float kTheirInterval = 0.1f, kBetweenBursts = 1.4f, kBetweenBurstsMore = 3.2f;
// Ours: heights over the feet of what they look at by the player's stance, from and shoot from, how long they go on looking for the player,
// how far they fight, how well they have to face the player, the shots of a burst, and how many hit.
inline constexpr std::array<float, 3> kMiddles{13.5f, 9, 4};
inline constexpr float kTheirEyes = 18.5f, kTheirMuzzle = 16;
inline constexpr float kForgets = 20, kFight = 300, kAims = 10 * 0.0174533f;
inline constexpr float kTheirReload = 1.6f;
// Doors in their way: from how far, for how long they stand there, and when it begins to turn.
inline constexpr float kOpensFrom = 14, kTheirOpening = 1.1f, kTheirOpeningBegins = 0.6f;
inline constexpr int kTheirBurst = 3, kTheirBurstMore = 3;
inline constexpr float kTheirRun = 69;
// Whom a script sends: how fast at a speed of 1, and how near is there.
inline constexpr float kBidRun = 65, kBidThere = 5;
inline constexpr std::int32_t kFightNearest = 5, kFightFarthest = 10;  // cells
inline constexpr float kFightAhead = 53, kFightOtherwise = 38, kFightStand = 0.75f, kFightShoots = 2.5f, kFightAsks = 10, kFightStands = 0.25f;
inline constexpr float kFightGivesUp = 4;  // ours: seconds on the way to a place
// The teammate: how far from the player they follow, first and then; where to; when they are there; and how they go.
inline constexpr float kMateBegins = 57, kMateFollows = 30, kMateBehind = 20, kMateAside = 20, kMateAhead = 0.65f, kMateThere = 18.75f, kMateWalks = 67.5f, kMateFaster = 1.2f, kMateRuns = 67;
inline constexpr float kMateStance = 2.25f, kAnswers = 1.35f;
// Further than this from the player, following, the teammate is put where the player was a moment before, 20 to 35 behind one who
// walks (gameplay-ai.md, "Following"). How long before is ours, from those 20 to 35 at a walk.
inline constexpr float kLeash = 800, kLeashBack = 0.4f;
inline constexpr float kMateAims = 0.15f;
inline constexpr float kSentThere = 10, kSentNear = 20, kSentRuns = 55;  // ours, within what was seen
// Until the script of a place begins, whose own countdown it then is; until a place without a script goes off; and until who planted it runs.
inline constexpr float kMatePlants = 0.6f, kSatchel = 11.6f, kSatchelRuns = 1.1f;
inline constexpr float kMatePlantsFrom = 75, kFlees = 165;  // ours, within what was seen
inline constexpr float kSentFarthest = 1000, kSentBefore = 3;  // ours
inline constexpr float kHitBetweenOthers = 0.5f;
inline constexpr float kMateHits = 1.5f;  // ours: times as many of their shots as of an enemy's
// Their blows: from how near, how long one takes, how long from one to the next, and what it takes.
inline constexpr float kTheirReach = 21, kTheirBlow = 1.65f, kTheirBlows = 3.3f, kBlowTakes = 0.3f, kBlowTakesMore = 0.08f;
// The teammate's way out of where a wall holds it: a step aside for 0.75 s toward a point 5 away in one of 8 ways, then a fresh
// way; it gives up after 15 (gameplay-ai.md, "Finding the way"). Ours: tries are forgotten after 2 s with no stall.
inline constexpr float kSidestep = 0.75f, kSidestepTo = 5, kStuckForgets = 2;
inline constexpr std::uint8_t kMostTries = 15;
// Under fire (gameplay-ai.md, "Under fire"): a shot of the other side passing within 70 adds 2 (1 - d / 70); what is so added falls
// to 0.86 of itself a second. Over 1.5 the teammate goes up to 3 cells the way most toward the shooter, at 15 a second, for 3.5 s or
// until it falls to 0.75, and it is 0 again after. The 15 and the 3.5 are of one run.
inline constexpr float kNearShot = 70, kNearShotAdds = 2, kFireFades = 0.86f, kUnderFire = 1.5f, kUnderFireEnds = 0.75f;
inline constexpr float kPinnedFor = 3.5f, kPinnedSpeed = 15;
inline constexpr int kRefugeCells = 3;
inline constexpr float kNearEnough = 30, kPlans = 0.5f, kThere = 2;  // ours but for the first: where one stops who runs
inline constexpr float kBeside = 8;  // ours: how near they come to one another
inline constexpr std::int32_t kOffWay = 3;  // ours: cells
inline constexpr std::size_t kMostLooked = 20000;  // ours: cells, then there is no way
inline constexpr float kHitsNear = 0.6f, kHitsFar = 0.2f, kHitsGoing = 0.6f, kMisses = 6, kMissesBy = 200;

// weapons.md
inline constexpr float kDamage = 35;    // points, times the weapon's and the ammunition's
inline constexpr float kArmour = 0.99f;  // of what armour has left can be used up by a shot
inline constexpr std::uint8_t kBurst = 3;
inline constexpr float kReady = 5.5f;   // how long a weapon stays up after it was used
inline constexpr float kReloadHeld = 0.32f;
// By stance, and of the second weapon: as long as the animation.
inline constexpr std::array<float, 3> kReload{1.6f, 1.9f, 1.7f};
inline constexpr float kReloadSecond = 1.6f;
inline constexpr std::array<float, 3> kThrowing{1.6f, 0.4f, 0.93f};
inline constexpr float kModeHeld = 0.35f;  // held for longer, it is not for the mode
inline constexpr float kSwap = 1;  // to what is chosen on the wheel
// From the press until a Claymore lies and one fewer is left: the player kneels meanwhile. docs/re/weapons.md, from a write watch
inline constexpr float kLaying = 1.78f;
inline constexpr float kLeastHarm = 1;  // ours: a shot of fewer points is one that does not kill
// Walls that stop only who walks: shots go through. docs/re/effects.md
inline constexpr std::uint32_t kFirstThrough = 2, kLastThrough = 7;
inline constexpr float kPump = 1.9f;    // between two shots of the one such weapon, which its own number does not say
inline constexpr float kToPlayer = 0.55f;  // of what others would lose
// What a hit does through armour: the points are first times `before`; the armour stops so much of itself, at most all of
// them; the body takes `after` of the rest; and the armour loses `wears` of what the body did not take.
struct Armour {
	float before, stops, after, wears;
	bool operator==(const Armour &) const = default;
};
inline constexpr Armour kTheirArmour{1, kArmour, 1, 1}, kPlayerArmour{kToPlayer, kArmour, 1, 1};
inline constexpr float kRestingCone = 1.1f;  // times the weapon's
inline constexpr float kConeGrowth = 10;     // degrees a second, going as fast as one can
inline constexpr float kSteadyTurn = 0.55f;  // the stick can be so far aside without it
// By Assist: Off never locks; Light, ours, turns half as far aside, three times as slowly.
inline constexpr std::array<float, 3> kLockAngle{0, 21.75f * 0.0174533f, 43.5f * 0.0174533f}, kLockTurn{0, 0.6f, 0.2f};
inline constexpr float kChest = 13.5f;  // ours: what is aimed at with target lock
// gameplay-missions.md
inline constexpr float kStabReach = 18, kStabbing = 3.4f, kStabbed = 0.25f, kStrikeReach = 22, kStriking = 1.7f, kStrikes = 0.05f, kStruck = 1.6f;  // the reaches are ours, within what was seen
inline constexpr std::uint8_t kBlowsToGiveUp = 4;  // ours: what makes them is not known
inline constexpr float kHealReach = 25, kHealed = 0.75f, kHealing = 4, kRisen = 6.2f;  // docs/re/gameplay-missions.md
inline constexpr float kRestrainReach = 25, kRestrainAngle = 75 * 0.0174533f, kRestraining = 2.8f;
inline constexpr float kPickReach = 28, kPickRight = 3, kPickAside = 6.5f, kPicking = 1;  // the time is ours
inline constexpr float kChargeReach = 26, kChargeAside = 8, kPlanting = 1, kCharge = 9.62f - kPlanting;  // ours but for how long from the press it goes off
inline constexpr float kReachUp = 20;  // ours
// kOpening: from the button to the door's script, Fireteam Bravo 2's (Rules::opening).
inline constexpr float kDoorReach = 40.5f, kOpening = 0.7f;
// A strike: how long the button is held, how long until it can be again, how far one looks, and how far those land round the place whose way the engine does not have.
inline constexpr float kCalling = 3, kCallsAgain = 17, kCallReach = 4000, kScattered = 80;  // the last two are ours
// A drop's crate: when it is shown and when it lands after the call, and where it is on the way, as far aside (to -x and +z) and above
// where it lands, at some times since the call. Between those it goes straight, which is ours.
inline constexpr float kCrateShown = 9, kCrateLands = 17;
inline constexpr std::array<std::array<float, 3>, 6> kCrateWay{{{9, 335, 803}, {10.5f, 248, 598}, {12, 153, 525}, {14, 72, 306}, {16, 21, 95}, {17, 0, 0}}};
inline constexpr float kTap = 0.17f;   // a longer press is none
// Of the binoculars: how much wider things look than a screen, across, at 1, 4, 6 and 8 times, and upright; and where one looks from, over the feet by stance.
inline constexpr std::array<std::array<float, 2>, 4> kZooms{{{1.5881f, 2.8025f}, {6.5314f, 11.5259f}, {9.8105f, 17.3125f}, {13.0872f, 23.0947f}}};
inline constexpr std::array<float, 3> kLookedFrom{15.6f, 8.95f, 6};
// Of scopes: how much nearer all weapons bring things by their first step, half of the usual view's height, and from where one looks, over the feet by stance.
inline constexpr float kFirstStep = 1.01f, kHalfView = 0.34617f;
inline constexpr std::array<float, 3> kScopeFrom{15.4f, 9.36f, 6.43f};
// With a stick: how much slower than usual one turns, besides by the times; how fast one looks up; with the button to aim steadily; and from how much of the stick on it opens the cone.
inline constexpr float kScopeTurn = 0.434f, kScopePitch = 27.1f * 0.0174533f, kSteadyAim = 0.2f, kScopeSteady = 0.5f;
inline constexpr float kPhotoRange = 120, kPhotoAside = 7 * 0.0174533f, kPhotoUp = 10 * 0.0174533f, kPhotoDepth = 12;  // the range and depth are ours

// Grenades.
// A stinger: from how near, and how fast away.
inline constexpr float kStings = 32, kStungAway = 33;
inline constexpr float kFastestRound = 5000, kRoundFlies = 10;  // ours: what is faster is a bullet, and how long one flies
inline constexpr float kBlownAway = 95, kBlownUp = 46;
// Those struck: how long they lie, how long getting up takes, and how fast they turn in the air.
inline constexpr float kThrownLies = 0.36f, kGettingUp = 1.8f, kThrownTurns = 2;
inline constexpr float kDrop = 98, kFuse = 2.55f, kFuseMore = 0.05f, kLeastBlast = 0.01f;
struct Throw {
	float held, speed;
};
inline constexpr std::array<Throw, 11> kThrows{{{0, 115}, {0.15f, 120.7f}, {0.25f, 127.5f}, {0.35f, 133.3f}, {0.5f, 142.9f}, {0.7f, 156}, {0.9f, 169.4f}, {1.1f, 184.4f},
												{1.3f, 199.9f}, {1.6f, 224}, {1.76f, 238.7f}}};
inline constexpr float kThrowOverChest = 6;  // where others throw from, ours
inline constexpr float kThrowUp = 10.8f * 0.0174533f, kThrowRight = 5.9f, kThrowOverEye = 2.65f, kThrowInward = 7.5f;
inline constexpr float kBounceOff = 0.25f, kBounceOn = 0.28f;  // of the speed towards what is hit, and along it
inline constexpr float kRests = 12;                             // ours: slower than that it lies
inline constexpr float kFragment = 4;         // times the blast, as a shot's damage
// How many reach someone, by how far away they are.
struct Reach {
	float away, fragments;
};
inline constexpr std::array<Reach, 5> kReach{{{25, 12}, {32.5f, 4}, {35, 3}, {45, 2}, {60, 1}}};
inline constexpr float kTorsoShare = 7.0f / 12;  // ours: of those that hit, so many hit the torso
// Ours, fitted to where shots hit someone who stands: which part is how high, and how thick.
struct Shape {
	std::size_t part;
	float low, high, radius;
	float ahead = 0;  // of the feet, as they face
};
// By stance; those of who crouches or lies are ours, after the heights of eyes and middles.
inline constexpr std::array<std::array<Shape, 3>, 3> kShapes{{{{{0, 17, 20.5f, 1.6f}, {3, 10.5f, 17, 3}, {4, 0, 10.5f, 2.5f}}},
															  {{{0, 11, 14, 1.6f}, {3, 6, 11, 3}, {4, 0, 6, 3.5f}}},
															  {{{0, 0, 5, 1.8f, 9}, {3, 0, 4.5f, 3.5f, 3}, {4, 0, 4, 3.5f, -6}}}}};

}  // namespace socom::sim::rules

namespace socom::sim {

// What a game may have otherwise of how the player moves and looks (docs/design/games.md, section 4). Not state: the
// profile of the disc makes it, and whoever runs the simulation hands it over. Its tables are measured points.
struct Rules {
	std::array<rules::Speeds, 3> speeds;  // standing, crouching, prone
	std::array<float, 3> turn, turnMoving;
	float stillLinear, stillFifth, stillMost;
	std::vector<rules::TurnPoint> turnPoints;
	std::array<float, 3> stanceChange;
	float gain, gainNear, locked, backing, notBacking, wading, slowestWading, across;
	float pitchRate, pitchLow, pitchHigh;
	std::vector<rules::CrouchedEye> crouchedMoving;
	// Where the camera's eye is by pitch, which is where the player sees from.
	std::vector<rules::EyePoint> eyePoints;
	// By the eye's height, rising; none is nowhere nearer, as Fireteam Bravo 2's.
	std::vector<rules::EyeNearer> eyeNearer;
	std::array<rules::ShotStart, 3> shotStarts;
	// How long after the button a door's script starts, in seconds (actions.md).
	float opening;
	// What hits do through armour, of everybody but the player and of the player (weapons.md).
	rules::Armour theirArmour, playerArmour;
	// How long a teammate at health 0 waits to be helped up before the mission is lost; at 0 they are killed at once and cannot
	// be helped, as in Fireteam Bravo 1 (animations.md).
	float mateWaits;
	// Who is awake, besides the points of gameplay-ai.md.
	rules::Waking waking;
	// The state that INSTATE asks of one who is restrained, which games number otherwise (missions-ftb1.md, Scripts).
	std::uint32_t restrainedState;
	// The task INSTATE asks of the teammate while it does what it was ordered to use, until that use's script ends; none where
	// it is not known (missions-ftb1.md, Scripts).
	std::optional<std::uint32_t> usingState;
	// Whether who is asleep and has never woken crouches where they stand. Ours until the game's reason is known (open-items O52):
	// Fireteam Bravo 2's all did, most of Fireteam Bravo 1's stood.
	bool asleepCrouch;
	// Distances from the camera each of which an AI reaches skips one more frame between its updates, so its second update comes
	// that many frames late: Fireteam Bravo 1's (animsets.md, Kinds of character). None: everyone is updated every frame.
	std::vector<float> skipsFrom;
	// What kinds of the other people play otherwise standing still.
	std::vector<rules::StillOf> stills;
	// How many times its record's magazines each of the player's two weapons begins with, the loaded one among them: Fireteam
	// Bravo 1 gives its SEALs twice as many (missions-ftb1.md, Magazines).
	std::uint8_t loadout;
	// How far the player is kept from a wall: Fireteam Bravo 1's stops 6.2 from one (gameplay-collision.md, "Along a wall").
	float wall;
	// How what the player carries slows them; none for a game where it does not.
	std::optional<rules::Load> load;
	// Faces less up than this have no friction for the player's slide: 0 for a game where all have it (gameplay-collision.md, Rules).
	float frictionless;
	// Whether who slides down a face too steep to stand on keeps the feet on its plane, however steep, as Fireteam Bravo 1 does;
	// otherwise the sphere rests on it, and under rules::kHolds they fall (gameplay-collision.md, Rules).
	bool feetOnFace;
	// Whether shots of the other side near the teammate drive it out from under them, ending what it was ordered to use: Fireteam
	// Bravo 1's (gameplay-ai.md, "Under fire").
	bool underFire;
	rules::MateSight mateSight;
	bool operator==(const Rules &) const = default;
};

namespace rules {
// The numbers of this file that are in Rules, as one value.
[[nodiscard]] inline Rules all() {
	return {kSpeeds, kTurn, kTurnMoving, kStillLinear, kStillFifth, kStillMost, {kTurnPoints.begin(), kTurnPoints.end()}, kStanceChange, kGain, kGainNear, kLocked, kBacking, kNotBacking,
			kWading, kSlowestWading, kAcross, kPitchRate, kPitchLow, kPitchHigh, {kCrouchedMoving.begin(), kCrouchedMoving.end()},
			{kEyePoints.begin(), kEyePoints.end()}, {}, kShotStarts, kOpening, kTheirArmour, kPlayerArmour, kMateDown, kWaking, kRestrainedState, std::nullopt, true, {}, {}, kLoadout, kWall, {}, kFrictionless, false, false, kMateSight};
}
// Whether a step at the fastest, sliding too, is shorter than the body, so that nothing is passed through.
[[nodiscard]] inline bool fits(const Rules &r) {
	float fastest = 0;
	for (const Speeds &speeds : r.speeds) {
		fastest = std::max({fastest, speeds.forward, speeds.back, speeds.side});
	}
	return (kSlide + fastest) * kStep < kBody;
}
}  // namespace rules

}  // namespace socom::sim
