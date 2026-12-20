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
constexpr std::array<std::uint8_t, 4> kWhite{255, 255, 255, 255};  // the counts, and the map's list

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

std::vector<Ftb1Slot> ftb1Slots(const std::vector<std::array<float, 3>> &marks, const std::array<float, 3> &from, float facing) {
	constexpr std::size_t kSlots = 2;
	constexpr float kReach = 10000, kInView = 0.69f, kNearest = 150, kWhole = 200;
	std::vector<std::pair<float, std::size_t>> near;
	for (std::size_t i = 0; i < marks.size(); ++i) {
		const float away = std::hypot(marks[i][0] - from[0], marks[i][1] - from[1], marks[i][2] - from[2]);
		if (away <= kReach) {
			near.emplace_back(away, i);
		}
	}
	// Ties go by list order, so the choice does not depend on the sort.
	std::ranges::sort(near);
	std::vector<Ftb1Slot> out;
	for (std::size_t slot = 0; slot < std::min(kSlots, near.size()); ++slot) {
		const auto [away, i] = near[slot];
		const float dx = marks[i][0] - from[0], dz = marks[i][2] - from[2], across = std::hypot(dx, dz);
		const float ahead = across > 0 ? (dx * std::sin(facing) + dz * std::cos(facing)) / across : 1;
		if (ahead < kInView || away < kNearest) {
			continue;
		}
		out.push_back({i, std::min(1.0f, (away - kNearest) / (kWhole - kNearest))});
	}
	return out;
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
		const auto faded = [&](std::array<std::uint8_t, 4> color) {
			color[3] = static_cast<std::uint8_t>(std::lround(color[3] * std::clamp(mark.shown, 0.0f, 1.0f)));
			return color;
		};
		out.pieces.push_back({{kChevron}, 1, faded(kChevronColor), {}, 0, mark.at, 0});
		const long metres = std::lround(mark.away / kUnitsAMetre);
		out.lines.push_back({{}, std::to_string(metres) + " m", faded(kMarkWords), std::array{mark.at[0], mark.at[1] - kDistanceAbove}, true});
		out.lines.push_back({{}, mark.name, faded(kMarkWords), std::array{mark.at[0], mark.at[1] + kNameBelow}, true});
	}
	return out;
}

MapView ftb1MoveMap(MapView view, const Buttons &buttons, const std::array<float, 2> &player, const std::optional<std::array<float, 2>> &objective) {
	// Measured in PPSSPP at 0.2: pixels a second at a full stick, scale a second, and its bounds; the wheel's click is ours.
	constexpr float kPan = 195, kZoom = 0.1f, kFarthest = 0.15f, kNearest = 0.4f, kRate = 60, kClick = 0.25f;
	view.scale = std::clamp(view.scale + (static_cast<float>(buttons.zoomIn) - static_cast<float>(buttons.zoomOut)) * kZoom / kRate + buttons.wheel * kZoom * kClick, kFarthest, kNearest);
	view.centre[0] += (buttons.right * kPan / kRate - buttons.dragged[0]) / view.scale;
	view.centre[1] += (buttons.down * kPan / kRate - buttons.dragged[1]) / view.scale;
	if ((buttons.pressed & ui::kSquare) != 0) {
		view.centre = player;
	}
	if ((buttons.pressed & ui::kCircle) != 0 && objective) {
		view.centre = *objective;
	}
	return view;
}

Ftb1Shown ftb1Map(const Ftb1Facts &facts, const MapView &view) {
	// Unnamed nodes of tacmap: the window's frame and the view's cone (docs/re/ui-hud-ftb1.md).
	constexpr std::uint32_t kFrame = 0x2414ED60, kCone = 0x7340144E;
	constexpr std::array<std::uint8_t, 4> kPlayerSign{0xF0, 0xAA, 0x2F, 255};
	const std::uint32_t tacmap = nameHash("tacmap");
	Ftb1Shown out;
	add(out, {kEveryState});
	add(out, {tacmap});
	add(out, {tacmap, kFrame});
	const std::array<float, 2> self = onMap(view, facts.at, kFtb1Map);
	out.pieces.push_back({{tacmap, nameHash("SEAL_1")}, 1, kPlayerSign, {}, 0, self, 0});
	// The teammate's: the compass's sign for them, drawn at their place on the map.
	if (facts.toMate) {
		const std::array<float, 2> mate = onMap(view, {facts.at[0] + (*facts.toMate)[0], facts.at[1] + (*facts.toMate)[1]}, kFtb1Map);
		out.pieces.push_back({{nameHash("compass"), kDial, nameHash("objective_1")}, 1, kWhite, {}, 0, mate, nameHash("objective_bravo.tif")});
	}
	out.underMap = out.pieces.size();
	out.pieces.push_back({{tacmap, kCone}, 1, std::nullopt, {}, std::numbers::pi_v<float> + facts.yaw, self, 0});
	// The list's rows, measured in one frame: tops 12 apart from 48, a sub-objective 10 further right.
	constexpr float kLeft = 14, kSubLeft = 24, kTop = 48, kRow = 12;
	constexpr std::array<std::uint8_t, 4> kCurrent{0x44, 0xBB, 0x44, 255};
	float top = kTop;
	for (const Ftb1Facts::Listed &objective : facts.objectives) {
		out.lines.push_back({{}, objective.name, objective.current ? kCurrent : kWhite, std::array{objective.sub ? kSubLeft : kLeft, top}, false});
		top += kRow;
	}
	return out;
}

}  // namespace socom::hud
