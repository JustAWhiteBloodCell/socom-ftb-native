#include "hud/map.h"

#include <algorithm>
#include <cmath>

#include "ui/text.h"

namespace socom::hud {

namespace {

using Point = std::array<float, 2>;

constexpr float kUnits = 20;  // of a pixel

struct Look {
	formats::Color line, area;
};
// Of the types, as the disc's hud_tacmap says, with alpha cut to 4 bits as the game has it. 0 alpha is not drawn.
constexpr Look look(std::uint8_t r, std::uint8_t g, std::uint8_t b, int line, int area) {
	const auto with = [&](int alpha) { return formats::Color{r, g, b, static_cast<std::uint8_t>(alpha * 17)}; };
	return {with(line), with(area)};
}
constexpr std::array<Look, 9> kLooks{look(255, 255, 255, 15, 6), look(0, 240, 0, 0, 0), look(148, 126, 91, 6, 3), look(81, 176, 110, 7, 7), look(87, 112, 176, 7, 7), look(255, 139, 40, 7, 7),
									 look(176, 60, 161, 0, 0), look(130, 130, 20, 4, 3), look(176, 60, 161, 7, 4)};

// The type of the areas of objectives. The game has their alpha go up and down, from about 4 to 13 of 15.
constexpr std::uint8_t kObjective = 6;
constexpr formats::Color kChosen{176, 60, 161, 8 * 17};

// How far a point is inside an edge of the window.
float inside(const Point &p, std::size_t edge, const std::array<float, 4> &box) {
	const float v = p[edge % 2];
	return edge < 2 ? v - box[edge] : box[edge] - v;
}

Point between(const Point &a, const Point &b, float t) { return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t}; }

std::vector<Point> cut(std::vector<Point> polygon, const std::array<float, 4> &box) {
	for (std::size_t edge = 0; edge < 4 && !polygon.empty(); ++edge) {
		std::vector<Point> out;
		for (std::size_t i = 0; i < polygon.size(); ++i) {
			const Point &a = polygon[i], &b = polygon[(i + 1) % polygon.size()];
			const float da = inside(a, edge, box), db = inside(b, edge, box);
			if (da >= 0) {
				out.push_back(a);
			}
			if ((da >= 0) != (db >= 0)) {
				out.push_back(between(a, b, da / (da - db)));
			}
		}
		polygon = std::move(out);
	}
	return polygon;
}

bool cut(Point &a, Point &b, const std::array<float, 4> &box) {
	for (std::size_t edge = 0; edge < 4; ++edge) {
		const float da = inside(a, edge, box), db = inside(b, edge, box);
		if (da < 0 && db < 0) {
			return false;
		}
		if (da < 0) {
			a = between(a, b, da / (da - db));
		} else if (db < 0) {
			b = between(a, b, da / (da - db));
		}
	}
	return true;
}

ui::Vertex vertex(float x, float y) { return {x * kUnits, y * kUnits, 0, 0}; }

}  // namespace

Point onMap(const MapView &view, const Point &place, const MapWindow &window) {
	return {window.middle[0] + (place[0] - view.centre[0]) * view.scale, window.middle[1] + (place[1] - view.centre[1]) * view.scale};
}

std::vector<ui::Draw> drawMap(const std::vector<formats::MapLine> &lines, const MapView &view, std::span<const std::uint32_t> chosen, const MapWindow &window) {
	std::vector<ui::Draw> out;
	for (const bool areas : {true, false}) {
		for (const formats::MapLine &line : lines) {
			const bool objective = line.type == kObjective && std::ranges::contains(chosen, line.number);
			if (line.type >= kLooks.size() || (areas && !line.filled && !objective)) {
				continue;
			}
			const formats::Color color = objective ? kChosen : areas ? kLooks[line.type].area : kLooks[line.type].line;
			std::vector<Point> points;
			for (const Point &p : line.points) {
				points.push_back(onMap(view, p, window));
			}
			if (color[3] == 0 || points.size() < 2) {
				continue;
			}
			ui::Draw draw{std::nullopt, color, {}};
			if (areas) {
				// As the game has it, a fan from the first.
				for (std::size_t i = 2; i < points.size(); ++i) {
					const auto part = cut(std::vector<Point>{points[0], points[i - 1], points[i]}, window.box);
					for (std::size_t k = 2; k < part.size(); ++k) {
						for (const Point &p : {part[0], part[k - 1], part[k]}) {
							draw.vertices.push_back(vertex(p[0], p[1]));
						}
					}
				}
			} else {
				for (std::size_t i = 1; i < points.size(); ++i) {
					Point a = points[i - 1], b = points[i];
					const float length = std::hypot(b[0] - a[0], b[1] - a[1]);
					if (!(length > 0) || !cut(a, b, window.box)) {
						continue;
					}
					// A pixel wide.
					const float x = -(points[i][1] - points[i - 1][1]) / length / 2, y = (points[i][0] - points[i - 1][0]) / length / 2;
					const ui::Vertex one = vertex(a[0] + x, a[1] + y), two = vertex(a[0] - x, a[1] - y), three = vertex(b[0] + x, b[1] + y), four = vertex(b[0] - x, b[1] - y);
					draw.vertices.insert(draw.vertices.end(), {one, two, three, two, four, three});
				}
			}
			if (!draw.vertices.empty()) {
				out.push_back(std::move(draw));
			}
		}
	}
	return out;
}

ui::Draw drawText(const formats::MovieLibrary &library, std::uint16_t number, float x, float y, std::string_view text, formats::Color color) {
	ui::Draw out{std::nullopt, color, {}};
	if (number >= library.fonts.size()) {
		return out;
	}
	const formats::MovieFont &font = library.fonts[number];
	out.texture = font.texture;
	formats::TextField field;
	field.font = number;
	field.size = font.size;
	// So that the text begins at 0, and is not broken.
	field.box = {0, 0, 30000, 1000};
	const ui::Laid laid = ui::layOut(font, field, text, [](std::string_view) { return std::nullopt; });
	for (const ui::PlacedGlyph &placed : laid.glyphs) {
		const auto &[low, high] = font.glyphs[placed.glyph].corners;
		const float left = x * kUnits + placed.x + low.x, right = x * kUnits + placed.x + high.x, top = y * kUnits + placed.y + low.y, bottom = y * kUnits + placed.y + high.y;
		for (const ui::Vertex &v : {ui::Vertex{left, top, low.u, low.v}, {right, top, high.u, low.v}, {right, bottom, high.u, high.v}, {left, top, low.u, low.v}, {right, bottom, high.u, high.v}, {left, bottom, low.u, high.v}}) {
			out.vertices.push_back(v);
		}
	}
	return out;
}

}  // namespace socom::hud
