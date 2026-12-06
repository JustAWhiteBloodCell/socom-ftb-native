#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>

#include "convert/lighting.h"
#include "platform/window.h"
#include "render/frustum.h"

using namespace socom;
using render::Picture;
using render::Vertex;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

using Color = std::array<std::uint8_t, 4>;
constexpr Color kRed{255, 0, 0, 255}, kGreen{0, 255, 0, 255}, kBlack{0, 0, 0, 255};
constexpr render::Matrix kIdentity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

// At a place given in clip coordinates, -1 to 1.
Color at(const Picture &p, float x, float y) {
	const auto px = static_cast<std::size_t>((x + 1) / 2 * static_cast<float>(p.extent.width));
	const auto py = static_cast<std::size_t>((y + 1) / 2 * static_cast<float>(p.extent.height));
	const std::size_t i = 4 * (py * p.extent.width + px);
	return {p.rgba[i], p.rgba[i + 1], p.rgba[i + 2], p.rgba[i + 3]};
}

void quad(std::vector<Vertex> &vertices, std::vector<std::uint32_t> &indices, float x0, float y0, float x1, float y1, float z, Color c) {
	const auto base = static_cast<std::uint32_t>(vertices.size());
	vertices.insert(vertices.end(), {{{x0, y0, z}, c}, {{x1, y0, z}, c}, {{x1, y1, z}, c}, {{x0, y1, z}, c}});
	for (const std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) {
		indices.push_back(base + i);
	}
}

// One batch of everything.
std::expected<Picture, render::Error> draw(render::Renderer &renderer, const std::vector<Vertex> &vertices,
										   const std::vector<std::uint32_t> &indices, const render::Material &material = {},
										   const render::Matrix &transform = kIdentity, std::array<float, 4> clear = {0, 0, 0, 1}) {
	const render::Batch batch{0, static_cast<std::uint32_t>(indices.size()), material};
	return renderer.render({vertices, indices, transform, clear, {&batch, 1}, {}});
}

std::size_t colors(const Picture &p) {
	std::set<Color> seen;
	for (std::size_t i = 0; i < p.rgba.size(); i += 4) {
		seen.insert({p.rgba[i], p.rgba[i + 1], p.rgba[i + 2], p.rgba[i + 3]});
	}
	return seen.size();
}

// A quad over the whole picture, with uv from 0 to the given value.
void testTextures(render::Renderer &renderer, const std::string &name) {
	constexpr Color kBlue{0, 0, 255, 255}, kWhite{255, 255, 255, 255};
	const auto full = [](float u, float v, Color c) {
		return std::vector<Vertex>{{{-1, -1, 0.5f}, c, {0, 0}}, {{1, -1, 0.5f}, c, {u, 0}}, {{1, 1, 0.5f}, c, {u, v}}, {{-1, 1, 0.5f}, c, {0, v}}};
	};
	const std::vector<std::uint32_t> indices{0, 1, 2, 0, 2, 3};
	// Red, green over blue, white.
	const Picture four{{2, 2}, {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255}};
	auto nearest = renderer.makeTexture(four, {render::Filter::Nearest});
	auto linear = renderer.makeTexture(four, {render::Filter::Linear});
	check(nearest && linear, name + " textures");
	if (!nearest || !linear) {
		return;
	}
	const auto one = full(1, 1, kWhite);
	const auto p = draw(renderer, one, indices, {.texture = &*nearest});
	check(p && at(*p, -0.5f, -0.5f) == kRed && at(*p, 0.5f, -0.5f) == kGreen && at(*p, -0.5f, 0.5f) == kBlue &&
			  at(*p, 0.5f, 0.5f) == kWhite, name + " texture placement");
	const auto twice = full(2, 1, kWhite);
	const auto r = draw(renderer, twice, indices, {.texture = &*nearest});
	check(r && at(*r, -0.75f, -0.5f) == kRed && at(*r, -0.25f, -0.5f) == kGreen && at(*r, 0.25f, -0.5f) == kRed, name + " texture repeats");
	const auto tinted = full(1, 1, {255, 0, 255, 255});
	const auto t = draw(renderer, tinted, indices, {.texture = &*nearest});
	check(t && at(*t, 0.5f, 0.5f) == Color{255, 0, 255, 255} && at(*t, 0.5f, -0.5f) == kBlack, name + " texture times color");
	const auto l = draw(renderer, one, indices, {.texture = &*linear});
	check(l && colors(*l) > 100 && p && colors(*p) == (renderer.samples() > 1 ? colors(*p) : 4), name + " texture filter");
	const auto plain = draw(renderer, one, indices);
	check(plain && colors(*plain) == 1 && at(*plain, 0, 0) == kWhite, name + " no texture after a texture");
	// Half a texture to the side and down: red changes places with white.
	const auto shifted = draw(renderer, one, indices, {.texture = &*nearest, .uvShift = {0.5f, 0.5f}});
	const auto side = draw(renderer, one, indices, {.texture = &*nearest, .uvShift = {0.5f, 0}});
	check(shifted && at(*shifted, -0.5f, -0.5f) == kWhite && at(*shifted, 0.5f, 0.5f) == kRed && side && at(*side, -0.5f, -0.5f) == kGreen && at(*side, -0.5f, 0.5f) == kWhite, name + " texture shift");
	check(!renderer.makeTexture({{2, 2}, std::vector<std::uint8_t>(15)}, {render::Filter::Nearest}) &&
			  !renderer.makeTexture({{0, 2}, {}}, {render::Filter::Nearest}) &&
			  !renderer.makeTexture({{5000, 1}, std::vector<std::uint8_t>(20000)}, {render::Filter::Nearest}), name + " bad textures");
	// Not square, and more than one row: rows must not be mixed up.
	Picture wide{{4, 2}, {}};
	for (std::uint8_t i = 0; i < 8; ++i) {
		wide.rgba.insert(wide.rgba.end(), {static_cast<std::uint8_t>(i * 30), 0, 0, 255});
	}
	auto strip = renderer.makeTexture(wide, {render::Filter::Nearest});
	const auto w = draw(renderer, one, indices, {.texture = strip ? &*strip : nullptr});
	check(strip && w && at(*w, -0.25f, -0.5f) == Color{30, 0, 0, 255} && at(*w, 0.75f, 0.5f) == Color{210, 0, 0, 255}, name + " wide texture");
}

bool near(Color a, Color b) {
	for (std::size_t i = 0; i < 4; ++i) {
		if (std::abs(a[i] - b[i]) > 1) {
			return false;
		}
	}
	return true;
}

void testMaterials(render::Renderer &renderer, const std::string &name) {
	using render::Blend;
	// A gray behind, then a half transparent color on the right half in front of it.
	std::vector<Vertex> vertices;
	std::vector<std::uint32_t> indices;
	quad(vertices, indices, -1, -1, 1, 1, 0.8f, {100, 100, 100, 90});
	quad(vertices, indices, 0, -1, 1, 1, 0.5f, {200, 20, 0, 128});
	const auto blended = [&](Blend blend) {
		const std::array<render::Batch, 2> batches{{{0, 6, {}}, {6, 6, {.blend = blend}}}};
		return renderer.render({vertices, indices, kIdentity, {0, 0, 0, 1}, batches, {}});
	};
	const struct {
		Blend blend;
		Color color;
	} cases[] = {{Blend::None, {200, 20, 0, 128}}, {Blend::Mix, {150, 60, 50, 90}}, {Blend::Add, {200, 110, 100, 90}},
				 {Blend::Subtract, {0, 90, 100, 90}}, {Blend::AddPlain, {255, 120, 100, 90}}};
	for (const auto &c : cases) {
		const auto p = blended(c.blend);
		check(p && near(at(*p, 0.5f, 0), c.color) && near(at(*p, -0.5f, 0), {100, 100, 100, 90}),
			  name + " blend " + std::to_string(static_cast<int>(c.blend)));
	}

	// Two triangles, counterclockwise on the left and clockwise on the right, y down.
	const std::vector<Vertex> pair{{{-0.9f, -0.9f, 0.5f}, kRed}, {{-0.9f, 0.9f, 0.5f}, kRed}, {{-0.1f, 0.9f, 0.5f}, kRed},
								   {{0.1f, -0.9f, 0.5f}, kRed}, {{0.9f, 0.9f, 0.5f}, kRed}, {{0.1f, 0.9f, 0.5f}, kRed}};
	const std::vector<std::uint32_t> six{0, 1, 2, 3, 4, 5};
	const auto both = draw(renderer, pair, six);
	const auto front = draw(renderer, pair, six, {.hideClockwise = true});
	check(both && at(*both, -0.7f, 0.5f) == kRed && at(*both, 0.3f, 0.5f) == kRed, name + " no culling");
	check(front && at(*front, -0.7f, 0.5f) == kRed && at(*front, 0.3f, 0.5f) == kBlack, name + " culling");

	// The near quad is drawn first. Without depth writes, the far one covers it.
	std::vector<Vertex> depth;
	std::vector<std::uint32_t> depthIndices;
	quad(depth, depthIndices, -1, -1, 1, 1, 0.2f, kRed);
	quad(depth, depthIndices, -1, -1, 1, 1, 0.7f, kGreen);
	for (const bool write : {true, false}) {
		const std::array<render::Batch, 2> batches{{{0, 6, {.writeDepth = write}}, {6, 6, {}}}};
		const auto p = renderer.render({depth, depthIndices, kIdentity, {0, 0, 0, 1}, batches, {}});
		check(p && at(*p, 0, 0) == (write ? kRed : kGreen), name + " depth writes");
	}
	// A discarded pixel must not hide what is behind it, either.
	depth[0].color = depth[1].color = depth[2].color = depth[3].color = {255, 0, 0, 0};
	for (const auto &[discard, most] : {std::pair{render::Discard::Nothing, -1}, {render::Discard::Clear, 0}, {render::Discard::Faint, 196}}) {
		for (const std::uint8_t alpha : std::array<std::uint8_t, 6>{0, 1, 6, 196, 197, 255}) {
			for (std::size_t i = 0; i < 4; ++i) {
				depth[i].color[3] = alpha;
			}
			const std::array<render::Batch, 2> batches{{{0, 6, {.discard = discard}}, {6, 6, {}}}};
			const auto p = renderer.render({depth, depthIndices, kIdentity, {0, 0, 0, 1}, batches, {}});
			check(p && at(*p, 0, 0)[0] == (alpha <= most ? 0 : 255), name + " discard" + std::to_string(most) + " of alpha " + std::to_string(alpha));
		}
	}

	// Red then green, from u 0 to 2 and v 0 to 2: repeated, or held at the edge.
	const Picture two{{2, 2}, {255, 0, 0, 255, 0, 255, 0, 255, 255, 255, 255, 255, 0, 0, 0, 255}};
	const std::vector<Vertex> wide{{{-1, -1, 0.5f}, {255, 255, 255, 255}, {0, 0}}, {{1, -1, 0.5f}, {255, 255, 255, 255}, {2, 0}},
								   {{1, 1, 0.5f}, {255, 255, 255, 255}, {2, 2}}, {{-1, 1, 0.5f}, {255, 255, 255, 255}, {0, 2}}};
	const std::vector<std::uint32_t> square{0, 1, 2, 0, 2, 3};
	const auto repeat = renderer.makeTexture(two, {});
	const auto clampU = renderer.makeTexture(two, {.clampU = true});
	const auto clampV = renderer.makeTexture(two, {.clampV = true});
	check(repeat && clampU && clampV, name + " sampling");
	if (repeat && clampU && clampV) {
		const auto a = draw(renderer, wide, square, {.texture = &*repeat});
		const auto b = draw(renderer, wide, square, {.texture = &*clampU});
		const auto c = draw(renderer, wide, square, {.texture = &*clampV});
		check(a && at(*a, 0.25f, -0.75f) == kRed && at(*a, -0.75f, 0.25f) == kRed, name + " repeat");
		check(b && at(*b, 0.25f, -0.75f) == kGreen && at(*b, -0.75f, 0.25f) == kRed, name + " clamp u");
		check(c && at(*c, 0.25f, -0.75f) == kRed && at(*c, -0.75f, 0.25f) == Color{255, 255, 255, 255}, name + " clamp v");
	}

	const std::array<render::Batch, 1> past{{{6, 9, {}}}}, odd{{{0, 4, {}}}}, far{{{13, 0xFFFFFFFF, {}}}};
	for (const auto &bad : {past, odd, far}) {
		check(!renderer.render({vertices, indices, kIdentity, {0, 0, 0, 1}, bad, {}}), name + " bad batch");
	}
	const auto none = renderer.render({vertices, indices, kIdentity, {0, 1, 0, 1}, {}, {}});
	check(none && at(*none, 0, 0) == kGreen, name + " no batches");
}

void testFog(render::Renderer &renderer, const std::string &name) {
	// Fog: w is made to be 10 + 10 x, so 0 on the left and 20 on the right. From 5 to 15 it goes from none to all.
	render::Matrix deep = kIdentity;
	deep[3] = 10;
	deep[15] = 10;
	std::vector<Vertex> sheet;
	std::vector<std::uint32_t> sheetIndices;
	// Clip space is divided by w, so that this fills the picture from x -0.5 to 1.
	for (const auto &[x, y] : {std::pair{-0.5f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {-0.5f, 1.0f}}) {
		const float w = 10 + 10 * x;
		sheet.push_back({{x, y * w, 0}, {200, 0, 0, 255}});
	}
	sheetIndices = {0, 1, 2, 0, 2, 3};
	const auto foggy = [&](bool fogged, render::Fog fog) {
		const render::Batch batch{0, 6, {.fogged = fogged}};
		return renderer.render({sheet, sheetIndices, deep, {0, 0, 0, 1}, {&batch, 1}, fog});
	};
	// The left edge is at w 5 and the right one at w 20, on the picture at -0.1 and 0.05.
	const render::Fog fog{{0, 0, 1}, 5, 15};
	const auto seen = foggy(true, fog), off = foggy(false, fog), none = foggy(true, {}), odd = foggy(true, {{0, 0, 1}, 15, 5});
	check(seen && at(*seen, -0.098f, 0)[0] > 190 && at(*seen, 0.048f, 0)[0] < 30 && at(*seen, 0.048f, 0)[2] > 220, name + " fog grows with distance");
	// It is worked out at the corners, where it is none and all, and runs evenly between them. Worked out for each pixel, w 10
	// would be half in fog instead of a third.
	check(seen && std::abs(at(*seen, 0, 0)[0] - 133) < 8, name + " fog of corners");
	check(off && at(*off, 0.048f, 0) == Color{200, 0, 0, 255} && none && at(*none, 0.048f, 0) == Color{200, 0, 0, 255} && odd &&
			  at(*odd, 0.048f, 0) == Color{200, 0, 0, 255}, name + " no fog");
}

void testFlat(render::Renderer &renderer, const std::string &name) {
	// The scene's transform shifts everything to the right by a whole picture, and what is drawn first is as near as can be.
	render::Matrix shifted = kIdentity;
	shifted[12] = 1;
	std::vector<Vertex> vertices;
	std::vector<std::uint32_t> indices;
	quad(vertices, indices, -1, -1, 1, 1, 0, kRed);
	quad(vertices, indices, -0.5f, -0.5f, 0.5f, 0.5f, 0, kGreen);
	const auto drawn = [&](bool flat) {
		const std::array<render::Batch, 3> batches{{{0, 6, {}}, {6, 6, {.writeDepth = false, .flat = flat}}, {0, 0, {}}}};
		return renderer.render({vertices, indices, shifted, {0, 0, 0, 1}, batches, {{0, 0, 1}, 1, 2}});
	};
	const auto flat = drawn(true), moved = drawn(false);
	check(flat && at(*flat, -0.25f, 0) == kGreen && at(*flat, 0.25f, 0) == kGreen && at(*flat, 0.75f, 0) == kRed && at(*flat, -0.75f, 0) == kBlack, name + " flat");
	check(moved && at(*moved, -0.25f, 0) == kBlack && at(*moved, 0.75f, 0) == kGreen, name + " not flat");
	// One after the other, so that a flat batch leaves the transform to the next.
	const std::array<render::Batch, 2> after{{{6, 6, {.flat = true}}, {0, 6, {}}}};
	const auto next = renderer.render({vertices, indices, shifted, {0, 0, 0, 1}, after, {}});
	check(next && at(*next, -0.75f, 0) == kBlack && at(*next, 0.75f, 0) == kRed, name + " flat only where it says so");
}

void testGeometry(render::Renderer &renderer, const std::string &name) {
	// Two squares that stay, and between their batches one that is sent.
	std::vector<Vertex> vertices, sent;
	std::vector<std::uint32_t> indices, order;
	quad(vertices, indices, -1, -1, 0, 1, 0.5f, kRed);
	quad(vertices, indices, 0, -1, 1, 1, 0.5f, kGreen);
	quad(sent, order, -0.5f, -0.5f, 0.5f, 0.5f, 0.4f, {0, 0, 255, 255});
	const auto still = renderer.makeGeometry(vertices, indices);
	check(still && still->indices() == 12, name + " geometry");
	if (!still) {
		return;
	}
	const auto drawn = [&](std::span<const render::Batch> batches) { return renderer.render({sent, order, kIdentity, {0, 0, 0, 1}, batches, {}}); };
	const std::array<render::Batch, 3> batches{{{6, 6, {}, &*still}, {0, 6, {}}, {0, 6, {}, &*still}}};
	for (int k = 0; k < 3; ++k) {
		const auto p = drawn(batches);
		check(p && at(*p, -0.75f, 0) == kRed && at(*p, 0.75f, 0) == kGreen && at(*p, 0, 0) == Color{0, 0, 255, 255}, name + " geometry that stays");
	}
	const auto alone = renderer.render({{}, {}, kIdentity, {0, 0, 0, 1}, std::span(batches).first(1), {}});
	check(alone && at(*alone, 0.75f, 0) == kGreen && at(*alone, -0.75f, 0) == kBlack, name + " nothing sent");
	const std::array<render::Batch, 1> past{{{6, 9, {}, &*still}}}, sentPast{{{6, 6, {}}}};
	check(!drawn(past) && !drawn(sentPast), name + " batch past its triangles");
	const std::vector<std::uint32_t> bad{0, 1, 8}, partial{0, 1};
	check(!renderer.makeGeometry(vertices, bad) && !renderer.makeGeometry(vertices, partial) && !renderer.makeGeometry(vertices, {}), name + " bad geometry");
	// Destroyed between pictures.
	{
		const auto brief = renderer.makeGeometry(sent, order);
		const render::Batch one{0, 6, {}, brief ? &*brief : nullptr};
		check(brief && drawn({&one, 1}).has_value(), name + " geometry for a while");
	}
	check(drawn(batches).has_value(), name + " after it has gone");
}

// Squares of one normal each are lit as the CPU would, and bodies stand where their rows say.
void testBodies(render::Renderer &renderer, const std::string &name) {
	const formats::Universe universe{{{{{0.3f, 0.8f, -0.2f}, {1, 0.7f, 0.31f}}, {{-2, 0.1f, 0.4f}, {0.2f, 0.4f, 0.9f}}}}, {0.2f, 0.13f, 0.4f}, {}};
	const convert::LightTerms terms = convert::lightTerms(universe, {255, 255, 255, 255}, 1);
	constexpr int kAcross = 12, kDown = 10;
	std::vector<render::BodyVertex> vertices;
	std::vector<std::uint32_t> indices;
	std::vector<std::array<float, 3>> normals;
	const auto square = [&](float x0, float y0, float x1, float y1, const std::array<float, 3> &normal, float lit, std::array<float, 8> weights, std::array<std::uint16_t, 8> bones) {
		const auto base = static_cast<std::uint32_t>(vertices.size());
		for (const auto &[x, y] : {std::pair{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}) {
			vertices.push_back({{x, y, 0.5f}, {10, 20, 30, 255}, {}, normal, lit, weights, bones});
		}
		for (const std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) {
			indices.push_back(base + i);
		}
	};
	for (int i = 0; i < kAcross * kDown; ++i) {
		const float x = -1 + 2 * static_cast<float>(i % kAcross) / kAcross, y = -1 + 2 * static_cast<float>(i / kAcross) / kDown;
		const float a = static_cast<float>(i) * 0.7f, b = static_cast<float>(i) * 0.23f;
		normals.push_back(i == 0 ? std::array{0.0f, 0.0f, 0.0f} : std::array{std::cos(a) * std::cos(b), std::sin(b) * 3, std::sin(a) * std::cos(b)});
		square(x, y, x + 2.0f / kAcross, y + 2.0f / kDown, normals.back(), 1, {1}, {1});
	}
	std::vector<render::Row> rows{{9, 9, 9, 9}};  // not of it
	const auto row = [](const auto &v, float w) { return render::Row{static_cast<float>(v[0]), static_cast<float>(v[1]), static_cast<float>(v[2]), w}; };
	const auto body = [&](std::array<float, 3> where, const std::vector<std::array<render::Row, 3>> &matrices) {
		const auto first = static_cast<std::uint32_t>(rows.size());
		rows.insert(rows.end(), {row(where, 0), row(terms.ambient, 0), row(terms.lights[0].direction, 0), row(terms.lights[0].color, 0), row(terms.lights[1].direction, 0), row(terms.lights[1].color, 0)});
		for (const auto &matrix : matrices) {
			rows.insert(rows.end(), matrix.begin(), matrix.end());
		}
		return first;
	};
	constexpr std::array<render::Row, 3> kStay{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}}, kGone{{{1, 0, 0, 50}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
	const auto shape = renderer.makeGeometry(vertices, indices);
	check(shape && shape->rows() == render::kBodyRows + 2 * render::kMatrixRows, name + " body");
	if (!shape) {
		return;
	}
	const std::uint32_t first = body({}, {kGone, kStay});
	const auto drawn = [&](std::span<const render::Batch> batches) { return renderer.render({{}, {}, kIdentity, {0, 0, 0, 1}, batches, {}, rows}); };
	const render::Batch all{0, static_cast<std::uint32_t>(indices.size()), {}, &*shape, first};
	const auto p = drawn({&all, 1});
	check(p.has_value(), name + " bodies");
	int off = 0;
	for (int i = 0; p && i < kAcross * kDown; ++i) {
		const auto lit = convert::light(universe, normals[static_cast<std::size_t>(i)], {255, 255, 255, 255}, 1);
		const Color got = at(*p, -1 + (2 * static_cast<float>(i % kAcross) + 1) / kAcross, -1 + (2 * static_cast<float>(i / kAcross) + 1) / kDown);
		off = std::max({off, std::abs(got[0] - lit[0]), std::abs(got[1] - lit[1]), std::abs(got[2] - lit[2])});
	}
	check(off <= 1, name + " bodies are lit as the CPU would, but for " + std::to_string(off));

	// Two bones whose weights do not add up, and where the body is, which no weight makes less. Then a second body of the same shape.
	vertices.clear();
	indices.clear();
	square(-0.2f, -0.4f, 0.2f, 0.4f, {}, 0, {0.5f, 0.0f, 0.0f, 0.0f, 0.25f, 0.0f, 0.0f, 0.0f}, {0, 9, 0, 0, 1, 0, 0, 0});
	const auto half = renderer.makeGeometry(vertices, indices);
	check(half && half->rows() == render::kBodyRows + 10 * render::kMatrixRows, name + " as many rows as its bones need");
	if (!half) {
		return;
	}
	constexpr std::array<render::Row, 3> kAside{{{1, 0, 0, 1}, {0, 1, 0, 0}, {0, 0, 1, 0}}}, kFar{{{1, 0, 0, 0}, {0, 1, 0, 2}, {0, 0, 1, 0}}};
	std::vector<std::array<render::Row, 3>> matrices(10, kGone);
	matrices[0] = kAside;
	matrices[1] = kFar;
	const std::array<render::Batch, 2> two{{{0, 6, {}, &*half, body({-1, -0.5f, 0}, matrices)}, {0, 6, {}, &*half, body({0, -0.75f, 0.1f}, matrices)}}};
	const auto q = drawn(two);
	// In the middle of the first: -1 + 0.5 and -0.5 + 0.25 * 2, 0.15 wide to each side and 0.3 high.
	const Color plain{10, 20, 30, 255};
	check(q && at(*q, -0.5f, 0) == plain && at(*q, -0.62f, 0.28f) == plain && at(*q, -0.38f, -0.28f) == plain && at(*q, -0.68f, 0) == kBlack && at(*q, -0.5f, 0.33f) == kBlack, name + " weights");
	check(q && at(*q, 0.5f, -0.25f) == plain && at(*q, 0.5f, 0.1f) == kBlack, name + " a second body");
	render::Batch bad = two[1];
	bad.body += 1;
	check(!drawn({&bad, 1}), name + " a body without its rows");
	bad.body = 0xFFFFFFFF;
	check(!drawn({&bad, 1}), name + " a body far from its rows");
	// Between what is sent and what stays, and many of them.
	rows.clear();
	std::vector<render::Batch> many;
	std::vector<Vertex> sent;
	std::vector<std::uint32_t> order;
	quad(sent, order, -1, -1, 1, 1, 0.9f, kRed);
	for (int i = 0; i < 200; ++i) {
		many.push_back({0, 6, {.discard = static_cast<render::Discard>(i % 3)}, &*half, body({-1.4f + 0.008f * static_cast<float>(i), -0.5f, 0}, matrices)});
		many.push_back({0, 6, {}});
	}
	const auto r = renderer.render({sent, order, kIdentity, {0, 0, 0, 1}, many, {}, rows});
	check(r && at(*r, 0, 0) == plain && at(*r, 0.9f, 0) == kRed && at(*r, 0, 0.9f) == kRed, name + " many bodies");
}

void testFrustum() {
	// Seen from 0, along z, a quarter of a circle wide, from 1 to 100.
	render::Matrix m{};
	m[0] = m[5] = m[11] = 1;
	m[10] = 100.0f / 99;
	m[14] = -100.0f / 99;
	const render::Frustum frustum(m);
	const auto sees = [&](std::array<float, 3> low, std::array<float, 3> high) { return frustum.sees({low, high}); };
	check(sees({-1, -1, 9}, {1, 1, 11}) && sees({-500, -500, -500}, {500, 500, 500}), "in sight");
	check(sees({9, 0, 9}, {12, 1, 11}) && sees({0, 0, 99}, {1, 1, 120}) && sees({0, 0, 0.5f}, {0.1f, 0.1f, 1.5f}), "partly in sight");
	check(!sees({12, 0, 9}, {13, 1, 11}) && !sees({-13, 0, 9}, {-12, 1, 11}) && !sees({0, 12, 9}, {1, 13, 11}) && !sees({0, -13, 9}, {1, -12, 11}), "beside it");
	check(!sees({-1, -1, -11}, {1, 1, -9}) && !sees({-1, -1, 0.1f}, {1, 1, 0.9f}) && !sees({0, 0, 102}, {1, 1, 120}), "behind, too near and too far");
	check(sees({10.0005f, 0, 9}, {11, 1, 10}), "room for rounding");
	render::Box box;
	box.add({1, -2, 3});
	box.add({-1, 2, 4});
	check(box.low == std::array{-1.0f, -2.0f, 3.0f} && box.high == std::array{1.0f, 2.0f, 4.0f}, "a box of points");
}

// The PSP's colors of 16 bits: a flat gray, dithered by where each pixel is and cut to 5, 6 and 5 bits, shown with their top bits again below.
void testSixteenBit(const render::Device &device, const std::string &name) {
	auto renderer = render::Renderer::create(device, render::Settings::accurate());
	check(renderer.has_value(), name + " sixteen bits" + (renderer ? "" : ": " + renderer.error().message));
	if (!renderer) {
		return;
	}
	constexpr std::uint8_t kGray = 102;
	std::vector<Vertex> vertices;
	std::vector<std::uint32_t> indices;
	quad(vertices, indices, -1, -1, 1, 1, 0.5f, Color{kGray, kGray, kGray, 255});
	const auto p = draw(*renderer, vertices, indices);
	check(p.has_value(), name + " sixteen bits drawn");
	if (!p) {
		return;
	}
	constexpr std::array<int, 16> kDither{-4, 0, -3, 1, 2, -2, 3, -1, -3, 1, -4, 0, 3, -1, 2, -2};
	bool all = true;
	for (std::size_t y = 0; y < 8; ++y) {
		for (std::size_t x = 0; x < 8; ++x) {
			const int shade = std::clamp(kGray + kDither[(y % 4) * 4 + x % 4], 0, 255);
			const int red = shade / 8, green = shade / 4;
			const std::size_t i = 4 * ((100 + y) * p->extent.width + 200 + x);
			all = all && p->rgba[i] == red * 8 + red / 4 && p->rgba[i + 1] == green * 4 + green / 16 && p->rgba[i + 2] == p->rgba[i];
		}
	}
	check(all, name + " sixteen bits, dithered as the PSP does");
}

void testMode(const render::Device &device, const render::Settings &settings, const std::string &name) {
	auto renderer = render::Renderer::create(device, settings);
	check(renderer.has_value(), name + (renderer ? "" : ": " + renderer.error().message));
	if (!renderer) {
		return;
	}
	check(renderer->extent() == render::Extent{480 * settings.scale, 272 * settings.scale}, name + " size");
	check(renderer->samples() == settings.samples, name + " samples");

	std::vector<Vertex> vertices;
	std::vector<std::uint32_t> indices;
	// The far quad is drawn last: only the depth test keeps it behind.
	quad(vertices, indices, -0.5f, -0.5f, 0.1f, 0.1f, 0.2f, kGreen);
	quad(vertices, indices, -0.3f, -0.3f, 0.5f, 0.75f, 0.6f, kRed);
	const auto p = draw(*renderer, vertices, indices);
	check(p.has_value(), name + " renders");
	if (!p) {
		return;
	}
	check(at(*p, -0.4f, -0.4f) == kGreen && at(*p, -0.2f, -0.2f) == kGreen, name + " near quad hides the far one");
	check(at(*p, 0.3f, 0.3f) == kRed, name + " far quad");
	check(at(*p, 0.3f, 0.7f) == kRed && at(*p, 0.3f, -0.7f) == kBlack, name + " y points down");
	check(at(*p, 0.9f, 0.9f) == kBlack && at(*p, -0.9f, 0.0f) == kBlack, name + " clear");
	const auto again = draw(*renderer, vertices, indices);
	check(again && again->rgba == p->rgba, name + " draws the same twice");

	// A move to the right by 0.4, in the last column.
	render::Matrix moved = kIdentity;
	moved[12] = 0.4f;
	const auto m = draw(*renderer, vertices, indices, {}, moved);
	check(m && at(*m, 0.0f, -0.4f) == kGreen && at(*m, -0.4f, -0.4f) == kBlack, name + " transform");

	// A slanted edge: blended colors only with antialiasing.
	const std::vector<Vertex> slanted{{{-0.9f, -0.8f, 0.5f}, kRed}, {{0.9f, -0.3f, 0.5f}, kRed}, {{-0.5f, 0.9f, 0.5f}, kRed}};
	const std::vector<std::uint32_t> triangle{0, 1, 2};
	const auto s = draw(*renderer, slanted, triangle);
	check(s && (settings.samples > 1 ? colors(*s) > 2 : colors(*s) == 2), name + " edges");

	// Nearly as near: only fine depth tells them apart, and without it the last one drawn is seen.
	std::vector<Vertex> close;
	std::vector<std::uint32_t> closeIndices;
	quad(close, closeIndices, -0.5f, -0.5f, 0.5f, 0.5f, 0.2f, kGreen);
	quad(close, closeIndices, -0.5f, -0.5f, 0.5f, 0.5f, 0.200002f, kRed);
	const auto c = draw(*renderer, close, closeIndices);
	check(c && at(*c, 0, 0) == (settings.fineDepth ? kGreen : kRed), name + " depth");
	// A picture that ends without writing depths, and then one of something far.
	std::vector<Vertex> far;
	std::vector<std::uint32_t> farIndices;
	quad(far, farIndices, -0.5f, -0.5f, 0.5f, 0.5f, 0.9f, kRed);
	const std::array<render::Batch, 2> ending{{{0, 6, {}}, {6, 6, {.writeDepth = false}}}};
	const auto ended = renderer->render({close, closeIndices, kIdentity, {0, 0, 0, 1}, ending, {}});
	const auto behind = draw(*renderer, far, farIndices);
	check(ended && behind && at(*behind, 0, 0) == kRed, name + " depths are cleared");

	testTextures(*renderer, name);
	testMaterials(*renderer, name);
	testFog(*renderer, name);
	testFlat(*renderer, name);
	testGeometry(*renderer, name);
	testBodies(*renderer, name);

	// Far more than the small scenes before it needed: the buffers have to grow.
	std::vector<Vertex> many;
	std::vector<std::uint32_t> manyIndices;
	for (int i = 0; i < 20000; ++i) {
		quad(many, manyIndices, -0.9f, -0.9f, -0.8f, -0.8f, 0.5f, kRed);
	}
	quad(many, manyIndices, 0.6f, 0.6f, 0.9f, 0.9f, 0.5f, kGreen);
	const auto grown = draw(*renderer, many, manyIndices);
	check(grown && at(*grown, 0.75f, 0.75f) == kGreen && at(*grown, -0.85f, -0.85f) == kRed, name + " larger scene");
	// The same scene but for a little of it, at its start, inside and at its end.
	for (std::size_t i = 0; i < 4; ++i) {
		many[many.size() - 4 + i].color = kRed;
		many[40000 + i].position[0] += 0.9f;
		many[i].position[1] += 1.6f;
	}
	const auto changed = draw(*renderer, many, manyIndices);
	check(changed && at(*changed, 0.75f, 0.75f) == kRed && at(*changed, 0.05f, -0.85f) == kRed && at(*changed, -0.85f, 0.75f) == kRed && at(*changed, -0.85f, -0.85f) == kRed, name + " a little changed");
	std::vector<std::uint32_t> other = manyIndices;
	for (std::size_t i = other.size() - 6; i < other.size(); ++i) {
		other[i] = other[0];
	}
	const auto fewer = draw(*renderer, many, other);
	check(fewer && at(*fewer, 0.75f, 0.75f) == kBlack && at(*fewer, 0.05f, -0.85f) == kRed, name + " other indices");

	const auto empty = renderer->render({{}, {}, kIdentity, {0, 1, 0, 1}, {}, {}});
	check(empty && colors(*empty) == 1 && at(*empty, 0, 0) == kGreen, name + " empty scene");
	const std::vector<std::uint32_t> bad{0, 1, 3}, partial{0, 1};
	check(!draw(*renderer, slanted, bad), name + " index out of range");
	check(!draw(*renderer, slanted, partial), name + " part of a triangle");
	const auto after = draw(*renderer, vertices, indices);
	check(after && after->rgba == p->rgba, name + " works after a refused scene");
}

void testLetterbox() {
	using platform::letterbox;
	using platform::Rect;
	check(letterbox({960, 544}) == Rect{0, 0, 960, 544}, "letterbox exact");
	check(letterbox({1920, 544}) == Rect{480, 0, 960, 544}, "letterbox wide");
	check(letterbox({960, 1000}) == Rect{0, 228, 960, 544}, "letterbox tall");
	check(letterbox({0, 0}) == Rect{0, 0, 0, 0}, "letterbox empty");
	for (std::uint32_t w = 1; w < 700; w += 7) {
		for (std::uint32_t h = 1; h < 700; h += 11) {
			const Rect r = letterbox({w, h});
			check(r.x >= 0 && r.y >= 0 && r.x + r.width <= static_cast<std::int32_t>(w) && r.y + r.height <= static_cast<std::int32_t>(h),
				  "letterbox inside");
		}
	}
}

}  // namespace

// Nothing if it is empty.
void say(const char *text) {
#ifdef _WIN32
	_putenv_s("SOCOM_RENDERER", text);
#else
	if (*text == '\0') {
		unsetenv("SOCOM_RENDERER");
	} else {
		setenv("SOCOM_RENDERER", text, 1);
	}
#endif
}

void testChoice() {
	const auto says = [](const char *text) {
		say(text);
		return render::apiOfEnvironment();
	};
	check(says("vulkan") == render::Api::Vulkan && says("opengl") == render::Api::OpenGl && says("auto") == render::Api::Automatic && says("") == render::Api::Automatic, "what the environment says");
	check(!says("directx") && !render::choose() && !render::Device::create({}), "what is not there");
	for (const auto &[text, api] : {std::pair{"vulkan", render::Api::Vulkan}, std::pair{"opengl", render::Api::OpenGl}}) {
		say(text);
		const auto device = render::Device::create({});
		check(device && (*device)->api() == api, std::string("a device as asked: ") + text);
	}
	say("");
	// Neither has a graphics card here, as the test asks for none.
	check(says("auto") && render::choose().has_value(), "a choice");
	say("");
	check(render::apiOfEnvironment() == render::Api::Automatic, "nothing said");
}

int main() {
	testLetterbox();
	testFrustum();
	testChoice();
	for (const auto &[api, name] : {std::pair{render::Api::Vulkan, std::string("vulkan ")}, std::pair{render::Api::OpenGl, std::string("opengl ")}}) {
		auto device = render::Device::create({.api = api, .software = true});
		if (!device) {
			std::fprintf(stderr, "%s\n", device.error().message.c_str());
			return 1;
		}
		std::printf("device: %s\n", (*device)->name().c_str());
		check((*device)->api() == api && !(*device)->hardware(), name + "device");
		// The rest of what is drawn is told apart in colors of 8 bits.
		render::Settings accurate = render::Settings::accurate();
		accurate.sixteenBit = false;
		testMode(**device, accurate, name + "accurate");
		testSixteenBit(**device, name + "accurate");
		testMode(**device, render::Settings::enhanced(), name + "enhanced");
		check(!render::Renderer::create(**device, {.scale = 0}) && !render::Renderer::create(**device, {.scale = 9}), name + "scale limits");
	}
	return failures == 0 ? 0 : 1;
}
