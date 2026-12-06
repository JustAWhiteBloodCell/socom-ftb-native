#pragma once

#include <expected>
#include <span>
#include <string_view>

#include "formats/characters.h"
#include "formats/effects.h"
#include "formats/weapon.h"

// How a game lays out its WEAP entry (docs/design/games.md). Both games list their weapons and the rest at the same places of
// the entry's head, but a record of FTB1's has its fields at its start, where FTB2's has them at its end
// (docs/re/missions-ftb1.md). The profile hands over the reader of its game.
namespace socom::formats {

class WeaponsReader {
public:
	virtual ~WeaponsReader() = default;
	// What is drawn: the weapons with where their attachments go, the attachments, and the other things carried.
	[[nodiscard]] virtual std::expected<Weapons, Error> models(std::span<const std::byte> entry) const = 0;
	// What shooting needs. Bytes that are not of this layout are an error that names it.
	[[nodiscard]] virtual std::expected<Firearms, Error> firearms(std::span<const std::byte> entry) const = 0;
	// What weapons show when they fire and strike, and which attachments go to the end of a barrel.
	[[nodiscard]] virtual std::expected<WeaponEffects, Error> effects(std::span<const std::byte> entry) const = 0;
	// Such as "weapons-190", for messages.
	[[nodiscard]] virtual std::string_view layout() const = 0;
};

// FTB2's: names at 190 of a record, as parseWeapons and parseFirearms read them.
class Weapons190 final : public WeaponsReader {
public:
	[[nodiscard]] std::expected<Weapons, Error> models(std::span<const std::byte> entry) const override;
	[[nodiscard]] std::expected<Firearms, Error> firearms(std::span<const std::byte> entry) const override;
	[[nodiscard]] std::expected<WeaponEffects, Error> effects(std::span<const std::byte> entry) const override { return parseWeaponEffects(entry, kEffects190); }
	[[nodiscard]] std::string_view layout() const override { return "weapons-190"; }
};

// FTB1's: names near a record's start and written out beside it, so no line of the table of texts (text is 0).
class Weapons004 final : public WeaponsReader {
public:
	[[nodiscard]] std::expected<Weapons, Error> models(std::span<const std::byte> entry) const override;
	// With FTB1's cones and accuracy, for sim::AccuracyScatter; no scopes, no costs, and nothing dazzles (not known).
	[[nodiscard]] std::expected<Firearms, Error> firearms(std::span<const std::byte> entry) const override;
	[[nodiscard]] std::expected<WeaponEffects, Error> effects(std::span<const std::byte> entry) const override { return parseWeaponEffects(entry, kEffects004); }
	[[nodiscard]] std::string_view layout() const override { return "weapons-004"; }
};

}  // namespace socom::formats
