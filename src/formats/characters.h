#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "formats/node.h"
#include "formats/parts.h"

namespace socom::formats {

// docs/re/characters.md. Names are the CRC-32 of a text.
struct Characters {
	// Where something can be worn: on a bone, by its name.
	struct Mount {
		std::uint32_t name = 0;
		std::uint32_t bone = 0;
		node::Matrix place{};  // relative to the bone
	};
	struct Gear {
		std::uint32_t name = 0;
		std::uint32_t model = 0;  // an object of the models' file
		std::uint32_t mount = 0;
	};
	struct Type {
		std::uint32_t name = 0;
		std::uint32_t model = 0;  // 0: none
		std::vector<std::pair<std::uint32_t, std::uint32_t>> textures;  // the second in place of the first
		std::vector<std::uint32_t> items;  // weapons and attachments
		std::vector<std::size_t> gear;     // places in gear
		std::array<float, 6> whole{}, armour{};  // points of the parts of the body: head, two limbs, torso, two limbs
		float concealment = 0;  // its own part of how well it is hidden, docs/re/ui-hud.md
		std::uint32_t kind = 0;  // the one name of its kind of character in the ANMS entry, or 0 for none. docs/re/animsets.md
	};
	std::vector<Type> types;
	std::vector<Gear> gear;
	std::vector<Mount> mounts;
};

// Parses a CHAR entry.
[[nodiscard]] std::expected<Characters, Error> parseCharacters(std::span<const std::byte> entry);

// How a game keeps its characters (docs/design/games.md): FTB2 in a CHAR of each mission, records of 4D4 bytes; FTB1 in
// one CHAR of GLOBAL.ZDB, records of 3C0 (docs/re/missions-ftb1.md). The profile hands over the reader of its game.
class CharactersReader {
public:
	virtual ~CharactersReader() = default;
	// Bytes that are not of this layout are an error that names it.
	[[nodiscard]] virtual std::expected<Characters, Error> read(std::span<const std::byte> entry) const = 0;
	// Such as "characters-4d4", for messages.
	[[nodiscard]] virtual std::string_view layout() const = 0;
};

// FTB2's, as parseCharacters reads it.
class Characters4d4 final : public CharactersReader {
public:
	[[nodiscard]] std::expected<Characters, Error> read(std::span<const std::byte> entry) const override;
	[[nodiscard]] std::string_view layout() const override { return "characters-4d4"; }
};

// FTB1's: no swapped textures, and each piece of gear with its own place on a bone, which becomes a mount of its name.
class Characters3c0 final : public CharactersReader {
public:
	[[nodiscard]] std::expected<Characters, Error> read(std::span<const std::byte> entry) const override;
	[[nodiscard]] std::string_view layout() const override { return "characters-3c0"; }
};

struct Weapons {
	// Where an attachment goes, by its place in attachments.
	struct Point {
		std::size_t attachment = 0;
		node::Matrix place{};  // relative to the weapon
	};
	struct Weapon {
		std::uint32_t name = 0;
		std::uint32_t model = 0;  // 0: none
		std::uint32_t sort = 0;   // as PRIMARY
		std::vector<Point> points;
		std::uint32_t text = 0;  // what it is called, in the disc's table
	};
	struct Attachment {
		std::uint32_t name = 0;
		std::uint32_t model = 0;
		std::uint32_t text = 0;
	};
	std::vector<Weapon> weapons;
	std::vector<Attachment> attachments;
	std::vector<Attachment> others;  // that are carried, as the binoculars
};

// Parses a WEAP entry.
[[nodiscard]] std::expected<Weapons, Error> parseWeapons(std::span<const std::byte> entry);

// A mesh of a model, given by its offset, and where it is in it.
struct ModelMesh {
	std::size_t mesh = 0;
	node::Matrix place{};
};
// The meshes of the shown nodes of a second-table object, which is found by its hash. Nothing if there is no such object. parts
// must be the result of parsing entry.
[[nodiscard]] std::expected<std::optional<std::vector<ModelMesh>>, Error> findModel(std::span<const std::byte> entry, const std::vector<Part> &parts, std::uint32_t hash);

// Turns about x, then y, then z, then a move.
[[nodiscard]] node::Matrix placeOf(const std::array<float, 3> &position, const std::array<float, 3> &angles);

}  // namespace socom::formats
