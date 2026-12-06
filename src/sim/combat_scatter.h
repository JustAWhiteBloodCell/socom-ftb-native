#pragma once

#include "sim/combat.h"

// The games' models of how shots scatter, which their profiles hand over (docs/design/games.md).
namespace socom::sim {

// FTB2's: the cone is the scatter. It opens while the player moves or turns, waits the weapon's settle, then closes; a shot
// opens it by its kick squared. docs/re/weapons.md
class ConeScatter final : public Scatter {
public:
	[[nodiscard]] float rest(const formats::Firearm &weapon, Stance stance) const override;
	void follow(const formats::Firearm &weapon, Stance stance, const Unsteady &how, Gun &gun) const override;
	void kick(const formats::Firearm &weapon, Stance stance, Gun &gun) const override;
	[[nodiscard]] std::array<float, 2> aside(const formats::Firearm &weapon, Stance stance, const Gun &gun, std::uint64_t &random) const override;
};

// FTB1's: a shot scatters by the weapon's accuracy, and the cone only adds to that. The cone goes towards a point set by
// moving and turning, with no wait. docs/re/missions-ftb1.md, "How FTB1's shots scatter"
class AccuracyScatter final : public Scatter {
public:
	[[nodiscard]] float rest(const formats::Firearm &weapon, Stance stance) const override;
	void follow(const formats::Firearm &weapon, Stance stance, const Unsteady &how, Gun &gun) const override;
	void kick(const formats::Firearm &weapon, Stance stance, Gun &gun) const override;
	[[nodiscard]] std::array<float, 2> aside(const formats::Firearm &weapon, Stance stance, const Gun &gun, std::uint64_t &random) const override;
};

}  // namespace socom::sim
