#pragma once

#include "formats/map_lines.h"
#include "ui/still.h"

// Drawing the tactical map, in the units of movies: 1/20 pixel of the PSP's screen.
namespace socom::hud {

struct MapView {
	std::array<float, 2> centre{};  // x and z of the level
	float scale = 0.2f;             // pixels for a unit
	bool operator==(const MapView &) const = default;
};
inline constexpr float kSmallest = 0.08f, kLargest = 0.64f;

// Where the map is on the screen, in pixels: left, top, right, bottom; and the middle, where the view's centre is.
struct MapWindow {
	std::array<float, 4> box{};
	std::array<float, 2> middle{};
};
inline constexpr std::array<float, 4> kMapWindow{191, 74, 480, 232};
inline constexpr std::array<float, 2> kMapMiddle{350, 152};
inline constexpr MapWindow kFtb2Map{kMapWindow, kMapMiddle};

// Of a place in the level, in pixels.
[[nodiscard]] std::array<float, 2> onMap(const MapView &view, const std::array<float, 2> &place, const MapWindow &window = kFtb2Map);

// Areas and then lines, cut at the window. chosen: the numbers of areas of objectives that are shown.
[[nodiscard]] std::vector<ui::Draw> drawMap(const std::vector<formats::MapLine> &lines, const MapView &view, std::span<const std::uint32_t> chosen = {}, const MapWindow &window = kFtb2Map);

// A line of text. x and y: of its baseline's left end. Nothing if there is no such font.
[[nodiscard]] ui::Draw drawText(const formats::MovieLibrary &library, std::uint16_t font, float x, float y, std::string_view text, formats::Color color);

}  // namespace socom::hud
