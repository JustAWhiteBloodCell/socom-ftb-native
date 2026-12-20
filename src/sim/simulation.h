#pragma once

#include <algorithm>
#include <array>
#include <optional>

#include "script/runner.h"
#include "sim/clips.h"
#include "sim/ground.h"
#include "sim/rules.h"

namespace socom::sim {

enum class Stance : std::uint8_t { Standing, Crouching, Prone };

// What a player does in one step: the stick as the PSP reads it, and buttons that are down.
struct Input {
	std::uint8_t stickX = 128, stickY = 128;  // 0 is left and up
	bool strafe = false;    // L: the stick's x steps aside
	bool lock = false;      // R
	bool stance = false;    // triangle
	bool freeLook = false;  // right on the pad
	bool fire = false;      // cross
	bool reload = false;    // square, held for a moment
	bool mode = false;      // left on the pad, for a moment; longer, it opens the wheel of what is carried
	bool circle = false;
	// Not of the PSP's: the stick's x always steps aside, and where the player looks is turned by look. docs/architecture.md, D53
	bool twoSticks = false;
	std::int16_t lookX = 0, lookY = 0;  // to the right and up in this step, in hundredths of a degree
	bool zoomIn = false, zoomOut = false;  // of the binoculars and scopes: up and down on the pad
	bool operator==(const Input &) const = default;
};

inline constexpr std::uint32_t kNobody = 0xFFFFFFFF, kThePlayer = 0xFFFFFFFE;

// The weapon in the player's hands. docs/re/weapons.md
struct Gun {
	std::uint16_t rounds = 0, reserve = 0;  // in the magazine, and besides
	float cone = 0;       // how far shots scatter, in degrees across
	float settle = 0;     // how long until that gets less
	float wait = 0;       // until the next shot
	float ready = 0;      // until it is lowered: 0 is lowered
	float reload = 0;     // until it can be fired again
	float reloadHeld = 0; // how long the button has been down
	float modeHeld = 0;   // the same of the one for the mode
	std::uint8_t mode = 0;   // of firing, as in formats::Firearm
	std::uint8_t burst = 0;  // shots still to come
	bool heldFire = false;   // in the step before
	bool operator==(const Gun &) const = default;
};
inline constexpr std::uint8_t kEndless = 255;  // of a burst

// Something that is done by hand and takes a while.
enum class Act : std::uint8_t { None, Restrain, Charge, Intel, Photo, Use, Heal, Strike, Stab, Mine };

// What is in the hands.
enum class Hands : std::uint8_t { First, Second, Grenade, OtherGrenade, Launcher, Mine };

// How well someone is hidden, as shown, and the last place on the AI's map, which counts where they stand on none. docs/re/ui-hud.md
struct Concealment {
	float shown = 1;
	std::array<float, 2> mapped{};  // x and z
	float feet = 0;                 // and how high
	bool known = false;
	bool operator==(const Concealment &) const = default;
};

struct Player {
	Vector position{};          // of the feet
	std::array<float, 2> velocity{};  // to the right and back, in the player's own frame
	float fall = 0;             // upwards
	float yaw = 0;              // of where they look, from +z to +x
	float pitch = 0;            // of the camera, up
	Stance stance = Stance::Standing;
	Stance next = Stance::Standing;  // what it is changed to
	float change = 0;           // how long that still takes
	bool grounded = false;
	float slide = 0;            // down what is too steep, along it
	Vector tilt{0, 1, 0};       // the direction up from the slope that counts for their speed
	bool backing = false;       // rather than stepping aside, when going both ways
	bool across = false;        // crawling aside rather than ahead or back
	bool freeLook = false;      // the pitch is theirs. With two sticks it always is
	bool heldStance = false, heldFreeLook = false;  // in the step before
	float health = 1;                               // 0: dead
	bool notedDead = false;  // the scripts have been told so, and the teams recounted
	Gun gun, other;   // the weapon in the hands, or that was before a grenade, and the one that is not
	bool second = false;  // gun is the second one
	Hands hands = Hands::First;
	float swap = 0;       // how long changing what is in the hands still takes
	float throwing = 0;   // how long the button has been held to throw
	float threw = 0;      // how long the body is still at it, for who looks
	bool chosen = false;  // something, since the wheel was opened
	std::array<std::uint8_t, 2> grenades{};
	std::uint8_t medkits = 0;
	std::uint8_t rockets = 0;    // of a launcher that is carried as equipment
	std::uint8_t mines = 0;      // Claymores, still to lay
	Act acting = Act::None;
	std::uint32_t actingOn = 0;  // a place in the people or a number of a task
	float actingLeft = 0;
	float tapHeld = 0;           // how long the button for it has been down
	bool heldCircle = false;     // in the step before
	bool binoculars = false;
	bool satchel = true;         // has one to plant
	float dazzle = 0;            // how white it is before their eyes, from 1 on all of it
	std::uint8_t zoom = 0;       // of the binoculars, a place among the steps
	bool heldZoom = false;       // in the step before
	Clip death = Clip::None;     // as of others
	float dying = 0;
	Clip flinch = Clip::None;    // knocked down, as of others
	float flinched = 0, reels = 0;
	std::array<float, 6> parts{}, armour{};  // as a person's
	std::uint32_t lockedOn = kNobody;  // whose place in the people it is, with target lock
	float lockTurn = 0;                // how long turning to them still takes
	float lockRate = 0;                // how fast the lock turned the player in the last step, in radians a second
	std::uint8_t scope = 0;            // a step of what the weapon is looked through, from 1 on. The first is only the view from the head
	std::uint8_t heldScope = 0;        // in the step before: a bit for in and one for out
	float nearer = 0;                  // how many times the step brings things nearer
	float climb = 0, climbing = 0;     // how far shots have turned the view up, and what is still to come
	Concealment concealment{};
	Vector home{};              // where the mission began them, and their way then: where a fall into nothing takes them back to
	float homeYaw = 0;
	float burden = 1;           // what their top speed is times, for what they carry
	bool operator==(const Player &) const = default;
};

// The parts of a body that are hurt apart.
inline constexpr std::size_t kParts = 6, kHead = 0, kTorso = 3;
inline constexpr std::array<std::size_t, 4> kLimbs{1, 2, 4, 5};

// How it stands with going somewhere for a script, which sees to it when it is over.
enum class Bid : std::uint8_t { None, Going, Arrived, NoWay };

// What someone who is against the player makes of things.
struct Mind {
	float watched = 0;   // how long the player has been in view, to a second
	float unseen = 0;    // how long not, for who is alarmed
	float wait = 0;      // until the next shot
	float heading = 0;   // what is turned to
	float startled = 0;  // how long until they turn round, or 0
	float plan = 0;      // until the way is looked for again
	std::array<float, 2> goal{};  // where they are going now, along x and z
	bool going = false;
	bool turning = false;
	bool alarmed = false;
	bool fell = false;       // dead, and others have had the chance to see it
	std::uint8_t burst = 0;  // shots still to come
	std::uint32_t route = kNobody;  // that they patrol, a place in the mission's routes
	std::uint32_t point = 0;        // of it, that they go to
	float stop = 0;                 // how long they still stand there
	bool back = false;              // towards the beginning of it
	bool placed = false;            // on the way to a place to shoot from
	std::array<float, 2> place{};   // which is there
	float stay = 0;                 // how long they still stand where they shoot from, or are still on the way
	float speed = 0;                // that they go at, if they do
	float ask = 0;                  // until it is asked again whether they rather stand
	bool counted = false;           // has had points to be awake
	bool stays = false;             // the teammate: was told to hold position
	bool freely = false;            // and to fire at will
	bool sent = false;              // and to go to a place, which is on its way there
	float up = 0;                   // how high that is
	std::uint32_t plants = 0;       // and to plant a satchel there, at the node of this hash
	float planting = 0;             // how long until it is, once there
	bool fled = false;              // has run from one
	std::uint16_t fired = 0;        // rounds of their magazine
	std::uint32_t opens = 0;        // the node of a door that they are opening, or 0
	float opening = 0;              // and for how long still
	bool roused = false;            // has been alarmed, ever
	Bid bid = Bid::None;            // where a script has them go, and how fast
	std::array<float, 2> bidTo{};   // along x and z
	float bidSpeed = 0;
	std::uint32_t bidBy = 0;        // which run of a script that was
	bool held = false;              // by SIGNAL 2 until SIGNAL 3: they do nothing of their own, but what they are ordered to
	bool operator==(const Mind &) const = default;
	float aside = 0;     // the side they go along a wall met head on, -1 or 1, until nothing pushes them; or 0
	std::array<float, 2> walked{};  // x, z of the last walked grid cell they stood on
	bool hasWalked = false;
	float stuck = 0;            // how long a wall has held them on their way; less than 0, how long nothing has
	float sidestep = 0;         // left of a step aside out of where a wall held them
	std::int8_t sideways = -1;  // the last of 8 ways they stepped aside, or -1
	std::uint8_t tries = 0;     // steps aside and fresh ways since nothing held them
	float fire = 0;                  // the teammate: how much shots of the other side have come near it
	float pinned = 0;                // left of its move out from under fire, or 0
	std::array<float, 2> refuge{};  // where that goes, along x and z
};

// Bits of whose side someone is on. Those that stand for neither have both.
inline constexpr std::uint32_t kFriend = 0x80000000, kEnemy = 0x40000000;
inline constexpr std::uint32_t kPlayerSide = 0x84100006, kMateSide = 0x84200006;
// What a friend's side has besides what their record says: the game counts them in team 26 (missions-ftb1.md, Team counts, and who lives).
inline constexpr std::uint32_t kWithFriends = 0x04000000;

inline constexpr float kOnAndOn = 1e6f;

// Someone else in the mission.
struct Person {
	std::uint32_t name = 0;  // CRC-32 of it
	std::uint32_t type = 0;  // which of the mission's characters they are, by its name
	Vector position{};       // of the feet
	float yaw = 0;           // as a player's
	std::uint32_t group = 0xFFFFFFFF;  // of the mission, or none
	float health = 1;        // 0: dead
	bool asleep = true;
	bool woke = false;  // has been awake since the mission began; who has not is shown crouching (docs/re/animsets.md)
	bool restrained = false;
	bool surrendered = false;
	std::uint32_t side = kEnemy;
	Stance stance = Stance::Standing;
	std::array<float, kParts> parts{}, armour{};  // points left; those of the torso are in health
	Clip death = Clip::None;  // which fall it is of who is dead
	float dying = 0;          // and for how long
	Clip flinch = Clip::None;  // what a hit has them do, or only stand still
	float flinched = 0;        // for how long
	float reels = 0;           // and how long they still do
	std::uint16_t act = 0;     // what a script has them do, by the number of a clip
	float acted = 0;           // for how long
	float acts = 0;            // and how long they still do; kOnAndOn until something else
	std::uint8_t blows = 0;    // that have struck them down
	Vector blown{};            // dead, and through the air, by what went off: how fast
	Mind mind{};
	std::uint8_t noted = 0;    // what of them scripts have been told of: that they are dead, restrained, alarmed
	Concealment concealment{};
	std::uint8_t deployed = 0;  // what of their body's throws they have thrown, a bit each
	float slide = 0;            // down what is too steep, along it, as the player's
	float fall = 0;             // how fast they fall, up as positive; 0 on the ground
	bool operator==(const Person &) const = default;
};
inline constexpr std::size_t kMostPeople = 256;
inline constexpr std::uint32_t kNoGroup = 0xFFFFFFFF;
inline constexpr int kMostOfGroup = 64;
inline constexpr float kMostHealth = 1000;
// A charge that will go off.
struct Charge {
	std::uint32_t task = 0;  // the number of the one that it is for
	float left = 0;
	bool operator==(const Charge &) const = default;
};
// What a script tells: a text by its hash, the numbers that go into it, how long it is seen, and whether at the top.
struct Told {
	std::uint32_t text = 0;
	std::array<std::uint32_t, 4> numbers{};
	float seconds = 0;
	bool top = false;
	bool operator==(const Told &) const = default;
};

// What is said, by its sound, its words and how long those are seen; how long it goes on, and where it is said, if somewhere.
struct Saying {
	std::uint32_t sound = 0, text = 0;
	float shown = 0, left = 0;
	bool there = false;
	Vector at{};
	bool operator==(const Saying &) const = default;
};

// A satchel that will go off, at a node by its hash.
struct Satchel {
	std::uint32_t node = 0;
	Vector at{};
	float left = 0;
	bool operator==(const Satchel &) const = default;
};
inline constexpr std::size_t kMostSatchels = 16, kMostTold = 16, kMostSaid = 16;
// A Claymore that was laid: at the player's feet, facing where they looked. Nothing sets it off yet (docs/open-items.md, O29).
struct Mine {
	Vector at{};
	float yaw = 0;
	bool operator==(const Mine &) const = default;
};
inline constexpr std::size_t kMostMines = 16;
// Gas or smoke that hangs in the air.
struct Cloud {
	Vector at{};
	float radius = 0;
	float since = 0, left = 0;
	bool smoke = false;  // what nobody sees through, else gas
	bool operator==(const Cloud &) const = default;
};
inline constexpr std::size_t kMostClouds = 8;
inline constexpr std::size_t kMostMarks = 64, kMostCharges = 64, kMostHandled = 1024, kMostSwitched = 1024, kMostTurned = 256, kMostPainted = 65536;

// A grenade on its way.
struct Thrown {
	std::uint8_t sort = 0;  // which of the two that the player has
	Vector position{}, velocity{};
	float left = 0;         // until it goes off
	std::uint32_t item = 0;  // thrown by someone else: the name of what it is, in place of the sort
	bool operator==(const Thrown &) const = default;
};
inline constexpr std::size_t kMostThrown = 16;
// The sort of something thrown: one of the two grenades, then what the two weapons fire, then what a launcher of equipment does.
inline constexpr std::uint8_t kFired = 2, kRocket = 4;

// A shot of the step that was. It is also what can be heard.
struct Shot {
	Vector from{}, to{};
	std::uint32_t who = kNobody;  // the place in the people of whom it hit, or the player
	std::uint32_t by = kNobody;   // and of who shot
	bool operator==(const Shot &) const = default;
};
inline constexpr std::size_t kMostShots = 16;

// Why a mission has failed.
enum class Failure : std::uint8_t { None, Player, Teammate, Objective };
// How much target lock helps: the player's setting. Game is as the game does (docs/re/weapons.md); Light is ours, for who finds that too much.
enum class Assist : std::uint8_t { Off, Light, Game };

// Everything the simulation reads besides the ground and the input. A new field needs its line in save.cpp.
// A node of the level that a script has shown or hidden.
struct Switched {
	std::uint32_t node = 0;  // by the hash of its name
	bool shown = false;
	bool operator==(const Switched &) const = default;
};

// A cell of the path grid whose kind a script has painted (gameplay-script.md, "PAINT").
struct Painted {
	std::uint8_t map = 0;
	std::uint16_t z = 0, x = 0;
	std::uint8_t kind = 0;
	bool operator==(const Painted &) const = default;
};

// A node of the level that a script has turned about its own y.
struct Turned {
	std::uint32_t node = 0;
	float angle = 0;  // before what it does now
	float by = 0;     // and how far that goes,
	float time = 0;   // in how long
	float left = 0;   // of which is left
	bool operator==(const Turned &) const = default;
};

// A node of the level that a script has put elsewhere on what it hangs from, or that went along a track.
struct Placed {
	std::uint32_t node = 0;
	Vector at{};
	std::array<float, 4> turn{0, 0, 0, 1};  // a rotation: x, y, z, w
	bool operator==(const Placed &) const = default;
};
inline constexpr std::size_t kMostPlaced = 64;

// What is called in through the binoculars. docs/re/gameplay-missions.md
struct Called {
	std::uint8_t strikes = 1;  // that are left; one is there with nothing bought
	float held = 0;            // for how long the button has been; below 0 until it can be again
	Vector place{};            // of the last one
	// Supply drops, the same way with their own button: how many, how long it is held, and since when one comes, below 0 while none does.
	std::uint8_t drops = 1;
	float dropHeld = 0;
	float dropping = -1;
	Vector dropAt{};
	bool supplying = false;  // its armory is open, and the mission stands still until it is left
	bool operator==(const Called &) const = default;
};

// What a mission counts for its results, 16-bit as the game keeps them. docs/re/gameplay-stats.md
struct Tally {
	std::uint16_t shots = 0, hits = 0;           // of the player's
	std::uint16_t kills = 0, headShots = 0;      // by the player's shots, and of those by the head
	std::uint16_t stealthKills = 0;              // of who had not noticed
	std::uint16_t commands = 0;                  // orders to the team
	std::uint16_t cqbKills = 0, stealthCqbKills = 0;  // in close quarters, and of those of who had not noticed
	std::uint16_t mateShots = 0, mateHeadShots = 0;   // the teammate's shots, and its kills through the head
	std::uint16_t innocentHits = 0;                   // of the player's shots, those that hit someone who is no enemy
	std::uint16_t captured = 0;                       // enemies the player restrained
	std::uint16_t noticed = 0;                        // enemies who have been alarmed
	std::uint16_t blastKills = 0;                     // by the player's grenades and rockets
	std::uint16_t torsoKills = 0, mateTorsoKills = 0;  // the player's and the teammate's shots that killed through the torso
	bool operator==(const Tally &) const = default;
};

// Of the HUD, which scripts set. docs/re/gameplay-script.md
struct Timer {
	float left = 0, whole = 0;  // seconds
	std::uint8_t sort = 0;      // of the three
	bool operator==(const Timer &) const = default;
};

// What goes along a motion track. docs/re/scenes.md
struct Moving {
	std::uint32_t run = 0;     // of a script, which has it do so
	std::uint32_t owner = 0;   // the script's name: whose parts they are
	std::uint32_t object = 0;  // by its name
	std::uint32_t motion = 0;  // of the program
	std::uint32_t steps = 0;   // until now
	std::uint32_t node = 0;    // of the level, if it is one
	bool operator==(const Moving &) const = default;
};
inline constexpr std::size_t kMostMoving = 512;

// A scene that is shown, in which nobody else does anything.
struct Scene {
	std::uint32_t script = 0;  // by its name, or 0
	std::uint32_t steps = 0;   // until now
	bool ends = false;         // its last part runs
	bool operator==(const Scene &) const = default;
};

// A colour over the picture, which scripts have come or go. docs/re/gameplay-script.md
struct Fade {
	std::uint32_t color = 0;     // alpha, red, green, blue; 0: none
	float left = 0, whole = 0;   // seconds
	bool comes = false;          // rather than goes
	bool clears = false;         // is gone when it has come
	bool operator==(const Fade &) const = default;
};
// How much of it there is, from 0 to 1.
[[nodiscard]] inline float shareOf(const Fade &fade) {
	const float left = fade.whole > 0 ? std::clamp(fade.left / fade.whole, 0.0f, 1.0f) : 0;
	return fade.color == 0 ? 0 : fade.comes ? 1 - left : left;
}

// What scripts fire, in the step after.
struct Fired {
	std::uint32_t weapon = 0;  // by its name
	Vector place{};
	bool operator==(const Fired &) const = default;
};
inline constexpr std::size_t kMostFired = 64;

struct State {
	std::uint64_t tick = 0;
	std::uint64_t firstComm = 0;  // the tick the first team command ran in, every AI's first update; 0: none yet
	Assist assist = Assist::Game;
	Player player;
	std::vector<Person> people;
	script::State scripts;  // of the story, with its variables
	float done = 0;                                    // how long all objectives have been done
	Failure failure = Failure::None;                   // once it is sure, even before it is told
	float lost = 0;                                    // how long until the failed mission is over
	float mateDown = 0;                                // how long the teammate has been struck down
	std::uint64_t random = 0;                          // of shots
	std::vector<Shot> shots;                           // of the last step
	std::vector<Thrown> thrown;
	std::vector<Vector> blasts;                        // of the last step
	std::vector<Charge> charges;
	std::vector<Satchel> satchels;
	std::vector<Mine> mines;
	std::vector<Cloud> clouds;
	std::vector<Told> told;                            // what scripts told in the last step
	std::vector<Saying> saying;                        // the first is said now, and then the others
	std::vector<std::uint32_t> hidden;                 // marks of places that are not shown, by the CRC-32 of their names
	std::vector<Turned> turned;                        // by node
	std::vector<Placed> placed;                        // by node
	Fade fade;
	std::vector<Switched> switched;                    // by node
	Called called;
	Tally tally;
	Timer timer;
	Scene scene;
	std::vector<Moving> moving;
	std::vector<Fired> fired;
	std::vector<std::uint32_t> handled;                // numbers of tasks that were done by hand
	std::vector<Painted> painted;                      // by map, z and x
	bool operator==(const State &) const = default;
};

// Where one who is not the player, put at a place, stands: on the face right under it within a step, as everyone but the player
// walks (Ground::stand); where there is nothing, at the place.
[[nodiscard]] Vector standingAt(const Ground &ground, const Vector &place);
// One step of 1/60 s on a face too steep to stand on (normal y under rules::kGround): the step along x and z to take for one
// meant to be `way`. Its part up the face is cut, the more the faster `slide`, the speed down the face, which grows to
// rules::kSlide. Off such faces the caller sets slide to 0 (gameplay-collision.md). Faces less up than `frictionless` have no
// friction: the player's; Fireteam Bravo 2's teammate has it on all, 0 (gameplay-collision.md, "The teammate on steep ground").
[[nodiscard]] std::array<float, 2> slideDown(float &slide, const Vector &normal, const std::array<float, 2> &way, float frictionless = rules::kFrictionless);
// Where a body at feet that moves by way along x and z ends: out of the walls to `wall` from them, along them with what they leave
// of the step if that is over 0.1, and shorter where another wall is ahead along them (gameplay-collision.md, "Along a wall").
[[nodiscard]] Vector slideAlong(const Ground &ground, const Vector &feet, const std::array<float, 2> &way, float wall);
// The game's teammate's step along x and z, without its part into a wall that a probe `reach` past it along its way meets, by the
// wall's level normal (gameplay-collision.md, "The teammate at walls").
[[nodiscard]] std::array<float, 2> probeWall(const Ground &ground, const Vector &feet, const std::array<float, 2> &step, float reach = rules::kProbeReach);

// A player who stands at a place, or on what is below it.
[[nodiscard]] State start(const Ground &ground, const Vector &position, float yaw, Stance stance = Stance::Standing);

// A player at the start of a mission: crouched, as both games begin one (re/gameplay-state.md, re/missions-ftb1.md).
[[nodiscard]] State beginMission(const Ground &ground, const Vector &position, float yaw);

// Goes on by one step.
void step(const Ground &ground, const Rules &rules, State &state, const Input &input);
// Notes who is awake now as having been, after everything of a step that wakes people. Where the game's AIs skip frames by
// distance (Rules::skipsFrom), not before their second update.
void noteAwake(const Rules &rules, State &state);

// The part of it that goes somewhere: without what the stick looks around with.
[[nodiscard]] Input going(const Player &player, Input input);
// Whether the stick's x steps aside.
[[nodiscard]] bool sideways(const Input &input);
// How far look turns in one step, in radians.
[[nodiscard]] float lookOf(std::int16_t value);

// Without the buttons that choose something while the wheel is open.
[[nodiscard]] Input beside(const Player &player, Input input);

// What a stick byte means: -1 to 1, 0 in the dead zone.
[[nodiscard]] float deflection(std::uint8_t byte);

// How fast the player wants to go, to the right and back.
[[nodiscard]] std::array<float, 2> wanted(const Rules &rules, const Player &player, const Input &input);

// How high over the feet the camera wants to be.
[[nodiscard]] float eyeHeight(Stance stance);
[[nodiscard]] float eyeHeight(const Player &player);
// That of the camera that follows them, which rises as they move crouched. docs/re/gameplay-camera.md
[[nodiscard]] float cameraHeight(const Rules &rules, const Player &player);
// Where it wants to be, with that height, by Fireteam Bravo 2's points: where sight and shots start, for every game until
// another's are measured (docs/open-items.md O42). docs/re/gameplay-camera.md
[[nodiscard]] Vector eyeOf(const Player &player, float height);
// Where the camera's view is, by the game's own points.
[[nodiscard]] Vector viewOf(const Rules &rules, const Player &player, float height);
// Through a scope that brings things nearer one only looks.
inline constexpr std::size_t kMostScope = 17;  // steps
[[nodiscard]] inline bool zoomed(const Player &player) { return player.scope > 1; }
// Where the view looks, up.
[[nodiscard]] inline float pitchOf(const Player &player) { return player.pitch + player.climb; }
// How far ahead of the eye the player is, along the view.
[[nodiscard]] float eyeBack(const Player &player);

// What is first along the crosshair, up to so far from beside the player's head.
struct Aimed {
	Vector at{};
	std::uint32_t node = 0;  // of those apart, or 0
};
[[nodiscard]] std::optional<Aimed> aimedAt(const Ground &ground, const Player &player, float farthest);

// Radians a second to the left. deflection: of the stick's x, right is positive. forward: of its y, up is positive.
[[nodiscard]] float turnRate(const Rules &rules, Stance stance, float deflection, float forward);

}  // namespace socom::sim
