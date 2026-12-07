#include "ftb1_hud.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "formats/names.h"
#include "hud.h"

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
	out.pieces.push_back({std::move(path), across, color, {}, 0, std::nullopt, 0});
}

// The waypoints' chevron, its color, and where its two lines are from it, in pixels: measured in one frame (docs/re/ui-hud-ftb1.md).
constexpr std::uint32_t kChevron = 0xD165391C;  // indicator1
constexpr std::array<std::uint8_t, 4> kChevronColor{0xB2, 0x9B, 0x02, 255}, kMarkWords{255, 255, 255, 187};
constexpr float kDistanceAbove = 24, kNameBelow = 11, kUnitsAMetre = 10;
// The dial's group, and the player's sign on it (docs/re/ui-hud.md, FTB2's names); the teammate's is drawn from objective_1's mesh with
// the texture objective_bravo.tif, as FTB2's.
constexpr std::uint32_t kDial = 0xE521309C;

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

int ftb1Magazines(int rounds, int spare, int takes) {
	if (takes <= 0) {
		return 0;
	}
	return (spare + takes - 1) / takes + (rounds > 0 ? 1 : 0);
}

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
		out.lines.push_back({{weapons, bullets, nameHash("text_bullet_count")}, std::to_string(facts.ammo->rounds) + "/" + std::to_string(facts.ammo->takes), kWhite, std::nullopt, false});
		out.lines.push_back({{weapons, magazine, nameHash("text_mag_count")}, std::to_string(facts.ammo->magazines), kWhite, std::nullopt, false});
		const std::uint32_t reticle = nameHash("reticule"), rifle = nameHash("XM8_auto_burst");
		add(out, {reticle, rifle, kDot}, 1, kDotColor);
		for (const char *ray : {"ray_north", "ray_south", "ray_west", "ray_east"}) {
			add(out, {reticle, rifle, nameHash(ray)}, 1, kRay);
		}
	}
	const std::uint32_t compass = nameHash("compass");
	add(out, {compass, nameHash("player")});
	out.pieces.push_back({{compass, kDial, nameHash("plate")}, 1, std::nullopt, {}, std::numbers::pi_v<float> - facts.yaw, std::nullopt, 0});
	add(out, {compass, kDial, nameHash("SEAL_1")});
	if (facts.toMate) {
		out.pieces.push_back({{compass, kDial, nameHash("objective_1")}, 1, kWhite, dialPlace(*facts.toMate, facts.yaw), 0, std::nullopt, nameHash("objective_bravo.tif")});
	}
	for (const Ftb1Facts::Mark &mark : facts.marks) {
		out.pieces.push_back({{kChevron}, 1, kChevronColor, {}, 0, mark.at, 0});
		const long metres = std::lround(mark.away / kUnitsAMetre);
		out.lines.push_back({{}, std::to_string(metres) + " m", kMarkWords, std::array{mark.at[0], mark.at[1] - kDistanceAbove}, true});
		out.lines.push_back({{}, mark.name, kMarkWords, std::array{mark.at[0], mark.at[1] + kNameBelow}, true});
	}
	return out;
}

}  // namespace socom::hud
