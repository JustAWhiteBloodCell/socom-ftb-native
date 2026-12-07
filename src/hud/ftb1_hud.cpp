#include "ftb1_hud.h"

#include <algorithm>

#include "formats/names.h"

namespace socom::hud {

namespace {

using formats::nameHash;

constexpr std::array<const char *, 3> kStances{"stand", "crouch", "prone"};
// Nodes whose names are not known (docs/re/ui-hud-ftb1.md): drawn in every state, and the reticle's dot.
constexpr std::uint32_t kEveryState = 0x737F0D43, kDot = 0xCA825A56;
// The colors the game draws these with, not the meshes' own (docs/re/ui-hud-ftb1.md).
constexpr std::array<std::uint8_t, 4> kMeter{0, 255, 0, 255}, kDotColor{255, 216, 0, 255}, kRay{224, 224, 224, 255};
constexpr std::array<std::uint8_t, 4> kWhite{255, 255, 255, 255};  // the counts

void add(Ftb1Shown &out, std::vector<std::uint32_t> path, float across = 1, std::optional<std::array<std::uint8_t, 4>> color = std::nullopt) {
	out.pieces.push_back({std::move(path), across, color});
}

// A teammate's box: back, meter, concealment, and the sign of their stance (the player) or of what they do (the teammate).
void box(Ftb1Shown &out, const char *which, const Ftb1Facts::Who &who, bool player) {
	const std::uint32_t boxes = nameHash("teammateInfoBox"), one = nameHash(which);
	add(out, {boxes, one});
	add(out, {boxes, one, nameHash("healthmeter")}, std::clamp(who.health, 0.0f, 1.0f), kMeter);
	add(out, {boxes, one, nameHash("conceal")});
	if (player) {
		add(out, {boxes, one, nameHash("stance"), nameHash(kStances[static_cast<std::size_t>(std::clamp(who.stance, 0, 2))])});
	} else {
		add(out, {boxes, one, nameHash("AI_icons"), nameHash(who.goes ? "icon_moving" : "icon_holding")});
	}
}

}  // namespace

Ftb1Shown ftb1Playing(const Ftb1Facts &facts) {
	Ftb1Shown out;
	// Drawn in every state the game was seen in, first.
	add(out, {kEveryState});
	box(out, "teammate1", facts.player, true);
	if (facts.mate) {
		box(out, "teammate2", *facts.mate, false);
	}
	const std::uint32_t weapons = nameHash("weaponInfoBox"), bullets = nameHash("bullets"), magazine = nameHash("magazine");
	add(out, {weapons});
	if (facts.ammo) {
		add(out, {weapons, bullets});
		add(out, {weapons, magazine});
		add(out, {weapons, nameHash("weapon")});
		out.lines.push_back({{weapons, bullets, nameHash("text_bullet_count")}, std::to_string(facts.ammo->rounds) + "/" + std::to_string(facts.ammo->takes), kWhite});
		out.lines.push_back({{weapons, magazine, nameHash("text_mag_count")}, std::to_string(facts.ammo->magazines), kWhite});
		const std::uint32_t reticle = nameHash("reticule"), rifle = nameHash("XM8_auto_burst");
		add(out, {reticle, rifle, kDot}, 1, kDotColor);
		for (const char *ray : {"ray_north", "ray_south", "ray_west", "ray_east"}) {
			add(out, {reticle, rifle, nameHash(ray)}, 1, kRay);
		}
	}
	return out;
}

}  // namespace socom::hud
