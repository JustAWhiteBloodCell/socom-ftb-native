#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include "formats/node.h"
#include "formats/parts.h"

namespace socom::formats {

// What a WEAP entry says about shooting. docs/re/weapons.md. Names are the CRC-32 of a text.
struct Firearm {
	// How far shots scatter in a stance: FTB2's cone in degrees across, FTB1's in a measure of its own (sim::Scatter).
	struct Cone {
		float base = 0, most = 0;
		float recovery = 0;  // per second
		float kick = 0;      // of a shot: FTB2 squares it, FTB1 adds it as it is
		// What a shot does to the view through a scope, in degrees, and how fast that comes and goes, by the second.
		float climb = 0, climbMore = 0, falls = 0, rises = 0;
		float opens = 0;  // per second, towards where moving and turning take it: FTB1's only
		bool operator==(const Cone &) const = default;
	};
	std::uint32_t name = 0;
	std::uint32_t sort = 0;      // as PRIMARY
	std::size_t ammunition = 0;  // its place in the list
	float damage = 0;            // times that of the ammunition
	std::uint16_t magazines = 0, rounds = 0;  // and how many rounds one takes
	std::uint8_t modes = 0;      // kSingle and so on
	float interval = 0;          // seconds between shots
	float farthest = 0, effective = 0, lock = 0;  // ranges
	float settle = 0;            // seconds before the cone gets smaller
	// FTB1's: how true a shot goes, from 0 to 1, lowest and highest (a shot's is between), and how much more an open cone
	// scatters. docs/re/missions-ftb1.md
	std::array<float, 2> accuracy{};
	float wander = 0;
	std::array<Cone, 3> cones{};  // standing, crouching, prone
	std::uint32_t text = 0;       // what it is called, of the table of texts
	std::uint32_t title = 0, about = 0;  // what the armory's more info says of it, of the table: its sort and name, and a description; or 0
	std::uint32_t cost = 0;       // in command equity
	std::uint32_t influence = 0;  // that is needed for it
	float weight = 0;             // carried: FTB1's, 0 where the game has none (gameplay-player.md, Top speed)
};
inline constexpr std::uint32_t kGrenade = 0x55A51DAB, kEquipment = 0x97FACB6C;  // sorts, CRC-32 of texts that are not known
inline constexpr std::uint8_t kSingle = 1, kBurst = 4, kAutomatic = 8;

struct Ammunition {
	std::uint32_t name = 0;
	float damage = 0;
	float blast = 0, radius = 0;  // of what goes off
	float fuse = 0;               // and after how long
	bool dazzles = false;         // whoever is near
	float speed = 0;              // that it leaves with, or 0
	std::uint32_t model = 0;      // of what flies, a node's hash
	float heard = 0;              // how far a shot of it is heard
	float struck = 0;             // and where it strikes
};

// An attachment that is looked through.
struct Scope {
	std::uint32_t name = 0;
	std::vector<float> times{};  // that things look nearer, by its steps
};

// What can be put on a weapon.
struct Attachment {
	std::uint32_t name = 0;
	std::uint32_t sort = 0;  // kLauncher and so on, or 0 for one that stands for none
	std::uint32_t cost = 0, influence = 0;
	std::uint32_t text = 0;
};
inline constexpr std::uint32_t kLauncher = 0xBDAFA959, kBarrel = 0x6B0C6607, kScope = 0xF7FB9763, kLaser = 0x1E18667C;  // sorts of them

struct Firearms {
	std::vector<Firearm> weapons;
	std::vector<Ammunition> ammunition;
	std::vector<Scope> scopes{};
	std::vector<Attachment> attachments{};  // as weapons number them
};

// Parses a WEAP entry. Grenades and the like are in it too; what their numbers mean is not known.
[[nodiscard]] std::expected<Firearms, Error> parseFirearms(std::span<const std::byte> entry);

}  // namespace socom::formats
