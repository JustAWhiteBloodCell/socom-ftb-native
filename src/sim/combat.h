#pragma once

#include <array>
#include <map>
#include <optional>
#include <span>
#include <vector>

#include "formats/characters.h"
#include "formats/mission.h"
#include "formats/weapon.h"
#include "sim/clips.h"
#include "sim/rules.h"
#include "sim/simulation.h"

namespace socom::sim {

// What a mission's files say about who can be hurt and by what. Does not change, so it is not part of a state. docs/re/weapons.md
struct Arsenal {
	// What others shoot with.
	struct Gun {
		float points = 0;  // of a shot near by
		float effective = 0, farthest = 0;
		float interval = 0;
		std::uint16_t rounds = 0;  // that a magazine takes, or 0 if it is never empty
		float heard = 0, struck = 0;  // how far a shot is heard, and where it strikes
		[[nodiscard]] float pointsAt(float distance) const;
		bool operator==(const Gun &) const = default;
	};
	// Points of the six parts of a body, and of the armour on each.
	struct Body {
		std::array<float, kParts> whole{}, armour{};
		bool hostile = false;  // if their side is
		std::optional<Gun> gun{};
		std::vector<std::uint32_t> throws{};  // grenades among their items, by name, at most eight
		// What a hit does through their armour; none is the second game's, for the player or for anybody else.
		std::optional<rules::Armour> hits{};
		bool operator==(const Body &) const = default;
	};
	struct Grenade {
		std::uint32_t name = 0;
		float points = 0;  // of one fragment
		float radius = 0;
		std::uint8_t count = 0;
		std::uint32_t text = 0;  // what it is called
		float fuse = 0;          // how long until it goes off
		bool dazzles = false;    // instead
		bool gas = false;        // or leaves a cloud of it
		bool smoke = false;      // or of smoke
		bool knocks = false;     // or knocks people down, and hurts nobody
		float speed = 0;         // of a round that goes off at what it meets
		float drop = rules::kDrop;  // how fast it falls
	};
	// One way to fall down dead: the clip, and where it takes them, at even times, to the right and back.
	struct Fall {
		Clip clip = Clip::None;
		float seconds = 0;
		std::vector<std::array<float, 2>> path;
	};
	std::vector<Fall> falls{};  // and what hits have people do
	std::uint32_t mate = 0;     // the teammate, by name, who falls dead by kMateKilled where the disc has it; 0 for none
	std::optional<formats::Firearm> weapon, second;  // the player's
	float damage = 0, secondDamage = 0;              // of a shot of them, in points, near by
	float heard = 0, secondHeard = 0;                // how far a shot of them is heard
	float struck = 0, secondStruck = 0;              // and where it strikes
	std::array<Grenade, 2> grenades{};               // those that go off with fragments; the others are not carried here
	std::array<Grenade, 3> rounds{};                 // of the two weapons, where they fire what goes off, and of a launcher among the equipment
	std::map<std::uint32_t, Grenade> carried{};      // all that can be thrown, by name, for who else throws
	std::map<std::uint32_t, Grenade> bombs{};        // what scripts can fire, by name
	std::uint8_t medkits = 0;
	std::uint32_t medkitText = 0;
	float burden = 1;  // the player's top speed is times, for what they carry (Rules::load)
	std::uint8_t mines = 0;                   // Claymores
	std::uint32_t mineName = 0, mineText = 0;
	Body player;
	std::vector<float> scope{}, secondScope{};       // what their scopes bring things nearer by, step by step
	std::map<std::uint32_t, Body> bodies;    // by type of character
};

// From 0 to 1, without 1.
[[nodiscard]] float chance(std::uint64_t &random);

// What opens the player's cone in a step, each from 0 to 1: how fast they move, how far the stick turns them (or a turn
// as fast, of the other stick or the lock), and through a scope a measure of FTB2's own.
struct Unsteady {
	float moving = 0, turning = 0;
	std::optional<float> scoped{};
};

// How a game's shots scatter, and how what the player does opens and closes the cone that is a gun's (Gun::cone, which
// is all the state it keeps). Each game has its own (sim/combat_scatter.h), which its profile hands over beside its Rules.
class Scatter {
public:
	virtual ~Scatter() = default;
	// The cone of a weapon at rest in a stance.
	[[nodiscard]] virtual float rest(const formats::Firearm &weapon, Stance stance) const = 0;
	// One step of the cone.
	virtual void follow(const formats::Firearm &weapon, Stance stance, const Unsteady &how, Gun &gun) const = 0;
	// What a shot does to it, after the shot.
	virtual void kick(const formats::Firearm &weapon, Stance stance, Gun &gun) const = 0;
	// How far from where it is aimed a shot goes: tangents of the angles to the right and up.
	[[nodiscard]] virtual std::array<float, 2> aside(const formats::Firearm &weapon, Stance stance, const Gun &gun, std::uint64_t &random) const = 0;
};

// What one thing of the player's is to a mission. What is nothing is carried for no use yet: what is fired at a distance and goes off.
enum class Use : std::uint8_t { None, Gun, Grenade, Medkit, Launcher, Mine };
[[nodiscard]] Use useOf(const formats::Firearm &thing, const formats::Ammunition &ammunition);

// The types of character of the player's side in a mission: of the player first, then of the rest of the named people
// of its teams (formats::Mission::Team). A game lists them where it will in its table of characters.
[[nodiscard]] std::vector<std::uint32_t> sideOf(const formats::Mission &mission);

// Of a mission's characters and all weapons. `side` is as sideOf gives it, or empty, for the first character as the player's
// and nobody else; those of the side are no targets and have no weapon of the table's.
[[nodiscard]] Arsenal arsenal(const formats::Characters &characters, const formats::Firearms &firearms, std::span<const std::uint32_t> side, const Rules &rules = rules::all());

// The clips that people fall down dead with, by what killed them.
inline constexpr std::array<Clip, 4> kFallsOfHead{Clip::FallOfHead1, Clip::FallOfHead2, Clip::FallOfHead3, Clip::FallOfHead4};
inline constexpr std::array<Clip, 1> kFallsOfLimb{Clip::FallOfLimb};
// Of those who crouch, whatever killed them.
inline constexpr std::array<Clip, 4> kFallsCrouching{Clip::FallCrouched1, Clip::FallCrouched2, Clip::FallCrouched3, Clip::FallCrouched4};
inline constexpr std::array<Clip, 6> kFalls{Clip::Fall1, Clip::Fall2, Clip::Fall3, Clip::Fall4, Clip::Fall5, Clip::Fall6};
// Of the teammate, whatever killed them and however they stood: Fireteam Bravo 1's (docs/re/weapons.md, "How the dead fall").
inline constexpr Clip kMateKilled = Clip::MateKilled;

// Blown through the air by what went off, the way they face or not, and then on the ground.
inline constexpr std::array<Clip, 2> kBlown{Clip::BlownAhead, Clip::BlownBack}, kBlownDown{Clip::BlownDownAhead, Clip::BlownDownBack};
// Who is stabbed, and who is helped up.
inline constexpr Clip kStabbedDown = Clip::StabbedDown, kRises = Clip::Rises;
// And up again, for those who live.
inline constexpr std::array<Clip, 2> kGetsUp{Clip::GetsUpAhead, Clip::GetsUpBack};

// Those that hits on heads and limbs have people do who stand.
inline constexpr std::array<Clip, 3> kFlinches{Clip::Flinch1, Clip::Flinch2, Clip::Flinch3};
// Filling a magazine, standing and crouching.
inline constexpr std::array<Clip, 2> kTheirReloads{Clip::Reload, Clip::CrouchedReload};
// Of whom a grenade dazzles.
inline constexpr Clip kCowers = Clip::Cowers;
// Someone who lives is struck from there: through the air and backwards, and up again. docs/re/animations.md
void throwBack(Person &person, const Vector &from, float speed = rules::kBlownAway);

// Someone other than the player throws a grenade of the arsenal's, by its name, from their chest towards a place, as far as a throw goes.
// What it threw, or nothing where the arsenal has no such grenade or there is no room for more.
std::optional<Thrown> throwFrom(const Arsenal &arsenal, State &state, const Person &person, std::uint32_t item, const Vector &to);

// Whether smoke hangs between two places.
[[nodiscard]] bool throughSmoke(const State &state, const Vector &from, const Vector &to);

// Of whom gas reaches, before they give up.
inline constexpr Clip kCoughs = Clip::Coughs;

// What a hit that has not killed has someone do, but the teammate.
void flinch(const Arsenal &arsenal, Person &person, std::size_t part, std::uint64_t &random);

// Whether someone is against the player.
[[nodiscard]] bool hostile(const Arsenal &arsenal, const Person &person);

// Gives the player of a state that begins full magazines, and everyone there their parts and armour.
void arm(const Scatter &scatter, const Arsenal &arsenal, State &state);
// Gives the player what a new arsenal has, with full loads, from a supply drop: the body stays as it is, and the first weapon is in the hands.
// docs/re/ui-missions.md
void rearm(const Scatter &scatter, const Arsenal &arsenal, State &state);

// Goes on by one step: the player's weapon, and what it hits. After the step that moves the player.
void step(const Ground &ground, const Rules &rules, const Scatter &scatter, const Arsenal &arsenal, State &state, const Input &input);

// Takes points off one part of someone.
void hurt(const Arsenal::Body &body, Person &person, std::size_t part, float points);
// The player, by their own armour rule (Arsenal::Body::hits), which takes less of it.
void hurt(const Arsenal::Body &body, Player &player, std::size_t part, float points);

// Whom the reticle is on, of those who can be hit: their place in the people.
[[nodiscard]] std::optional<std::uint32_t> aimedAtWhom(const Ground &ground, const Rules &rules, const Arsenal &arsenal, const State &state);

// The weapon in the player's hands, or that was before a grenade.
[[nodiscard]] const std::optional<formats::Firearm> &weaponOf(const Arsenal &arsenal, const Player &player);

// What a shot of it does at a distance, in points.
[[nodiscard]] float pointsAt(const Arsenal &arsenal, const Player &player, float distance);

// Where a grenade would go that is let go of now, at even times, to what it first meets. None while none is held.
[[nodiscard]] std::vector<Vector> throwPath(const Ground &ground, const Player &player);

// How many fragments of a grenade reach someone, if any do.
[[nodiscard]] float fragmentsAt(float away);

// The speed of a throw, by how long the button was held.
[[nodiscard]] float throwSpeed(float held);

}  // namespace socom::sim
