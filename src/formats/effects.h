#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include "formats/program.h"

namespace socom::formats {

// docs/re/effects.md. Names are the CRC-32 of a text.

// What a weapon shows, by a script of that name.
struct WeaponEffect {
	float nearest = 0, farthest = 0;  // how far from the viewer
	std::uint32_t sort = 0;           // bits; which are known is below
	std::uint32_t script = 0;
	std::uint32_t material = 0;  // of what is struck, or 0
};
inline constexpr std::uint32_t kEffectFlash = 0x18, kEffectSmoke = 0x14, kEffectImpact = 0x80, kEffectBlast = 0xC0;

struct WeaponEffects {
	struct Weapon {
		std::uint32_t name = 0;
		std::vector<std::size_t> effects;  // places in effects
	};
	std::vector<WeaponEffect> effects;
	std::vector<Weapon> weapons;
	std::vector<std::uint32_t> barrels;  // attachments that go to the end of a barrel
	bool quietSmokes = false;            // whether a shot through one still smokes
	bool ownFlash = true;                // whether the player's own shots show a flash
};
// Where a game's WEAP records keep what the effects need: both games list the effects alike, but keep a weapon's and an
// attachment's fields at their own places (docs/re/effects.md, "Fireteam Bravo 1").
struct EffectsLayout {
	std::size_t weapon = 0;      // bytes of a weapon's record that are read
	std::size_t name = 0;        // of a weapon, in its record
	std::size_t parameters = 0;  // where the offset of its parameters is
	std::size_t list = 0;        // of the numbers of its effects, in its parameters
	std::size_t attachment = 0;  // bytes of an attachment's record that are read
	std::size_t attachmentName = 0, attachmentSort = 0;
	// Not in the entry: FTB1's suppressed shots were seen to smoke, FTB2's not, and the player's shots of FTB1 to show no flash,
	// suppressed or not (docs/re/effects.md).
	bool quietSmokes = false, ownFlash = true;
};
inline constexpr EffectsLayout kEffects190{.weapon = 0x1A0, .name = 0x190, .parameters = 0x19C, .list = 0x40, .attachment = 0x1A4, .attachmentName = 0x190, .attachmentSort = 0x1A0};
inline constexpr EffectsLayout kEffects004{.weapon = 0x1C, .name = 4, .parameters = 0x18, .list = 0x38, .attachment = 0x168, .attachmentName = 8, .attachmentSort = 0x164, .quietSmokes = true, .ownFlash = false};
// Of a WEAP entry of that layout, and of Fireteam Bravo 2's.
[[nodiscard]] std::expected<WeaponEffects, Error> parseWeaponEffects(std::span<const std::byte> entry, const EffectsLayout &layout);
[[nodiscard]] std::expected<WeaponEffects, Error> parseFtb2WeaponEffects(std::span<const std::byte> entry);

// Of a MATL entry: the names of the materials by their numbers, which polygons that are collided with have.
[[nodiscard]] std::expected<std::vector<std::uint32_t>, Error> parseMaterials(std::span<const std::byte> entry);

// What a command of a script sets loose. x is to the front: along a barrel, or away from what was struck.
struct Emitter {
	enum class Shape : std::uint8_t { Facing = 1, Flat = 2, Streak = 3, Round = 5 };
	using Range = std::array<float, 2>;
	struct Color {
		float at = 0;  // of its life, 0 to 1
		std::array<float, 4> rgba{};
	};
	struct Scale {
		float at = 0;
		float of = 1;
	};
	std::uint32_t texture = 0;
	Shape shape = Shape::Facing;
	std::uint32_t count = 0;
	std::array<float, 3> offset{}, velocity{}, rising{};  // the last in the world
	std::array<Range, 3> spread{}, around{};              // of its velocity, and of where it starts
	std::array<Range, 3> box{};  // in the world, around where it is set loose
	std::array<float, 3> pull{};
	float interval = 0, drag = 0;
	Range size{}, life{}, seen{}, spin{};  // seen: how far away it begins to fade, and is gone
	float longest = 0;                     // of a streak
	std::vector<Color> colors;
	std::vector<Scale> scales;
};
[[nodiscard]] bool emits(const Command &command);
[[nodiscard]] std::expected<Emitter, Error> parseEmitter(const Script &script, const Command &command);

}  // namespace socom::formats
