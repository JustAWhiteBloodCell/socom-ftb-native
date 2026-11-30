// Libraries of movies, the table of texts, and drawing a movie at one moment. All data is made here.
#include <cmath>
#include <cstdio>
#include <functional>
#include <random>
#include <string>

#include "formats/texts.h"
#include "movie_builder.h"
#include "ui/still.h"

using namespace socom;
using formats::ErrorCode;
using namespace built;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

// A shape in a clip in the main timeline, a button, and texts.
MovieDef sample() {
	MovieDef m;
	m.strings = std::string("var\0start\0icon\0label\0", 21);
	m.dictionary = {{0, 0}, {1, 0}, {7, 0}, {5, 0}, {6, 0}, {3, 0}, {1, 1}, {5, 1}};
	m.dictionary.erase(m.dictionary.begin() + 5);  // no font of the movie's own
	m.shapes = {{triangle(0x80102030)}, {triangle(0xFFFFFFFF, 0)}};
	m.texts = {{.variable = 0}, {.firstHash = 2}};
	m.matrices = {{65536, 0, 0, 65536, 0, 0}, {131072, 0, 0, 65536, 10, 20}, {0, 65536, -65536, 0, 1000, 2000}};
	m.colors = {{256, 256, 256, 256}, {256, 128, 256, 128}, {0, 0, 0, 0}};
	m.clips = {{.frames = 3, .layers = {{1, {{0, 1, 1, 0}, {2, 0, 0, 0}}}}, .box = {-160, -120, 160, 200}, .code = {}}};
	m.buttons = {{{.frames = 4, .layers = {{1, {{0, 5, 0, 0}}}}, .box = {}, .code = {}}, {{0x10, std::string("\x07\0", 2)}, {0x400, std::string("\x06\0", 2)}}}};
	m.main = {.frames = 5, .layers = {{2, {{0, 2, 2, 1, 10}}}, {5, {{1, 3, 0, 0}, {3, 0, 0, 0}}}}, .box = {}, .code = {{4, 15, std::string("\0", 1)}}};
	// The button may only hold what comes before it.
	m.dictionary = {{0, 0}, {1, 0}, {7, 0}, {5, 0}, {5, 1}, {1, 1}, {6, 0}};
	m.hashes = {1, 0xABCD};
	return m;
}

void testParse() {
	const Bytes entry = library({sample(), MovieDef{}}, {kFont, kScalable});
	const auto lib = formats::parseMovies(entry);
	check(lib.has_value(), "library" + (lib ? "" : ": " + lib.error().message));
	if (!lib) {
		return;
	}
	check(lib->movies.size() == 2 && lib->fonts.size() == 2 && lib->textures.size() == 1 && lib->textures[0].offset == 0x40 &&
			  lib->textures[0].size == 0x40, "lists");
	const formats::Movie &m = lib->movies[0];
	check(m.hash == 0x11223344 && m.rate == 30 && m.width == 9600 && m.height == 5440, "head");
	check(m.dictionary.size() == 7 && m.dictionary[6].kind == formats::ThingKind::Button, "dictionary");
	check(m.shapes.size() == 2 && m.shapes[0].size() == 1 && !m.shapes[0][0].texture &&
			  m.shapes[0][0].color == formats::Color{0x10, 0x20, 0x30, 0x80} && m.shapes[0][0].vertices.size() == 3, "plain shape");
	check(m.shapes[1][0].texture == 0u && m.shapes[1][0].vertices[1] == formats::SurfaceVertex{100, 0, 1, 0}, "textured shape");
	check(m.texts[0].variable == std::uint16_t{0} && m.texts[0].firstText == 0 && !m.texts[0].firstString && m.texts[1].firstText == 2 && !m.texts[1].variable,
		  "texts");
	check(m.matrices[2].b == 1 && m.matrices[2].c == -1 && m.matrices[2].x == 1000 && m.matrices[1].a == 2, "matrices");
	check(m.colors[1] == std::array<std::int16_t, 4>{256, 128, 256, 128}, "colors");
	check(m.buttons.size() == 1 && m.buttons[0].handlers.size() == 2 && m.buttons[0].handlers[1].condition == 0x400 &&
			  m.buttons[0].handlers[1].code == Bytes{std::byte{6}, std::byte{0}}, "button");
	check(m.main.frames == 5 && m.main.layers.size() == 2 && m.main.layers[1].depth == 5 && m.main.layers[0].keys[0].name == std::uint16_t{10}, "timeline");
	check(m.main.code.size() == 1 && m.main.code[0].label == std::uint16_t{15} && m.string(15) == "label" && m.string(0) == "var", "code and strings");
	check(m.hashes == std::vector<std::uint32_t>{1, 0xABCD}, "hashes");
	const formats::MovieFont &f = lib->fonts[0];
	check(f.size == 200 && f.glyphs.size() == 7 && f.glyphs[4].code == 'B' && f.glyphs[4].advance == 120 && f.glyphs[4].corners[0].y == -100 &&
			  f.glyphs[4].corners[1].u == 0.5f && lib->fonts[1].size == 0, "fonts");
}

void reject(const std::string &what, const std::string &reason, const std::function<void(MovieDef &)> &damage, ErrorCode code = ErrorCode::Corrupt) {
	MovieDef m = sample();
	damage(m);
	const auto lib = formats::parseMovies(library({m}, {kFont}));
	check(!lib && lib.error().code == code && lib.error().message.contains(reason), what + (lib ? " (parsed)" : ": " + lib.error().message));
}

void testRejects() {
	reject("thing that does not exist", "key", [](MovieDef &m) { m.main.layers[0].second[0].thing = 7; });
	reject("matrix that does not exist", "key", [](MovieDef &m) { m.main.layers[0].second[0].matrix = 3; });
	reject("color that does not exist", "key", [](MovieDef &m) { m.main.layers[0].second[0].color = 3; });
	reject("clip in itself", "key", [](MovieDef &m) { m.clips[0].layers[0].second[0].thing = 2; });
	reject("clip with a later thing", "key", [](MovieDef &m) { m.clips[0].layers[0].second[0].thing = 6; });
	reject("name in the middle of a string", "string", [](MovieDef &m) { m.main.layers[0].second[0].name = 11; });
	reject("name past the strings", "string", [](MovieDef &m) { m.main.layers[0].second[0].name = 21; });
	reject("label", "string", [](MovieDef &m) { std::get<1>(m.main.code[0]) = 16; });
	reject("variable", "string", [](MovieDef &m) { m.texts[0].variable = 1; });
	reject("strings without an end", "strings", [](MovieDef &m) { m.strings.pop_back(); });
	reject("key past the frames", "order of keys", [](MovieDef &m) { m.main.layers[1].second[1].frame = 5; });
	reject("keys in disorder", "order of keys", [](MovieDef &m) { m.main.layers[1].second[0].frame = 3; });
	reject("depths in disorder", "order of depths", [](MovieDef &m) { m.main.layers[1].first = 2; });
	reject("code past the frames", "frame of code", [](MovieDef &m) { std::get<0>(m.main.code[0]) = 5; });
	reject("dictionary", "dictionary", [](MovieDef &m) { m.dictionary[1].second = 2; });
	reject("kind", "kind", [](MovieDef &m) { m.dictionary[1].first = 2; }, ErrorCode::Unsupported);
	reject("clip outside the dictionary", "not in the dictionary", [](MovieDef &m) { m.clips.push_back({}); });
	reject("text's font", "text", [](MovieDef &m) { m.texts[0].font = 1; });
	reject("text's hash", "text", [](MovieDef &m) { m.texts[1].firstHash = 3; });
	reject("alignment", "alignment", [](MovieDef &m) { m.texts[0].flags = 3; }, ErrorCode::Unsupported);
	reject("surface's texture", "texture", [](MovieDef &m) { m.shapes[1][0].texture = 1; });
	reject("strip", "triangles", [](MovieDef &m) { m.shapes[0][0].primitive = 4; }, ErrorCode::Unsupported);
	reject("part of a triangle", "triangles", [](MovieDef &m) { m.shapes[0][0].vertices.pop_back(); }, ErrorCode::Unsupported);
	reject("vertex that is no number", "vertex", [](MovieDef &m) { m.shapes[0][0].vertices[0][2] = std::nanf(""); });
}

void testHostile() {
	const Bytes good = library({sample()}, {kFont, kScalable});
	std::size_t parsed = 0;
	for (std::size_t size = 0; size < good.size(); size += size < 64 ? 1u : 7u) {
		parsed += formats::parseMovies(std::span(good).first(size)).has_value() ? 1u : 0u;
	}
	// Only the zeros at the end can be spared: 16 and those that round up.
	check(parsed <= 5, "cut libraries parse: " + std::to_string(parsed));
	std::mt19937 random(5);
	formats::Texts none = *formats::Texts::parse(texts({{1, "A"}}));
	std::size_t survived = 0;
	for (int i = 0; i < 4000; ++i) {
		Bytes bytes = good;
		for (auto left = 1 + random() % 4; left > 0; --left) {
			bytes[random() % bytes.size()] = static_cast<std::byte>(random());
		}
		if (const auto lib = formats::parseMovies(bytes)) {
			++survived;
			for (const formats::Movie &m : lib->movies) {
				(void)ui::drawStill(*lib, m, &none, {static_cast<std::uint16_t>(random() % 6), {}, {{"var", "A{icon}B#NA A A"}}});
			}
		}
	}
	check(survived > 100 && survived < 3990, "damaged libraries that parse: " + std::to_string(survived));
	// Many shapes that are all the first one.
	MovieDef m = sample();
	m.shapes = {{triangle(0xFFFFFFFF)}, {triangle(0xFFFFFFFF, 0)}};
	for (int i = 0; i < 100; ++i) {
		m.shapes[0][0].vertices.insert(m.shapes[0][0].vertices.end(), 3, {0, 0, 1, 1});
	}
	for (int i = 2; i < 20; ++i) {
		m.shapes.push_back({triangle(0xFFFFFFFF)});
	}
	check(formats::parseMovies(library({m}, {kFont})).has_value(), "many shapes");
	m.shareMeshes = true;
	const auto shared = formats::parseMovies(library({m}, {kFont}));
	check(!shared && shared.error().message.contains("used twice"), "shared meshes");
}

void testTexts() {
	const Bytes good = texts({{5, "five"}, {9, ""}, {0xFFFFFFF0, "last"}});
	const auto t = formats::Texts::parse(good);
	check(t && t->size() == 3 && t->find(5) == "five" && t->find(9) == "" && t->find(0xFFFFFFF0) == "last" && !t->find(6) && !t->find(0), "texts");
	for (std::size_t size = 0; size < good.size(); ++size) {
		check(!formats::Texts::parse(std::span(good).first(size)), "cut texts of " + std::to_string(size));
	}
	const auto refuse = [&](const std::string &what, std::size_t at, std::uint32_t value) {
		Out out;
		out.add(good);
		out.set(at, value);
		check(!formats::Texts::parse(out.bytes), what);
	};
	const std::size_t table = good.size() - 24;
	refuse("order of texts", table + 8, 5);
	refuse("text before the texts", table + 4, 0x8F);
	refuse("text after the texts", table + 4, 0x90 + 11);
	refuse("size of the texts", 0x20, 0x1000);
	refuse("size of the texts, whole", 0x20, 0xFFFFFFFF);
	refuse("text without an end", 0x20, 10);
	refuse("table", 0x28, 0xFFFFFFF8);
	refuse("end", 0x2C, 0);
	refuse("rows", 0x34, 16);
}

formats::TextField field(int right, formats::Align align = formats::Align::Left, bool wraps = false, std::uint16_t size = 200) {
	formats::TextField f;
	f.size = size;
	f.box = {-40, -40, static_cast<std::int16_t>(right), 400};
	f.align = align;
	f.wraps = wraps;
	return f;
}

void testLayout() {
	const auto lib = formats::parseMovies(library({}, {kFont, kScalable}));
	check(lib.has_value(), "fonts alone");
	if (!lib) {
		return;
	}
	const formats::MovieFont &font = lib->fonts[0];
	const auto noPictures = [](std::string_view) -> std::optional<float> { return std::nullopt; };
	const auto pictures = [](std::string_view name) -> std::optional<float> { return name == "X" ? std::optional(320.0f) : std::nullopt; };
	const auto lay = [&](const formats::TextField &f, std::string_view text) { return ui::layOut(font, f, text, noPictures); };
	using Places = std::vector<std::pair<float, float>>;
	const auto places = [](const ui::Laid &laid) {
		Places out;
		for (const auto &g : laid.glyphs) {
			out.emplace_back(g.x, g.y);
		}
		return out;
	};
	check(places(lay(field(1000), "AB A")) == Places{{-40, 0}, {60, 0}, {180, 0}, {240, 0}}, "from the left");
	check(places(lay(field(1000, formats::Align::Right), "AB")) == Places{{740, 0}, {840, 0}}, "to the right");
	check(places(lay(field(744, formats::Align::Middle), "AAAAA")) == Places{{80, 0}, {180, 0}, {280, 0}, {380, 0}, {480, 0}}, "in the middle, on pixels");
	// The space at the break is not in the first line's width but in the second's. So they are at 38 and 8, to pixels.
	check(places(lay(field(356, formats::Align::Middle, true), "AA AA")) == Places{{40, 0}, {140, 0}, {240, 0}, {0, 200}, {100, 200}}, "broken, in the middle");
	check(places(lay(field(356, formats::Align::Middle, true), "AA#NAA")) == Places{{40, 0}, {140, 0}, {40, 200}, {140, 200}}, "broken by a mark");
	check(lay(field(1000), "A$B\x01\xCE\xB1#\xC3\xA9\xE2\x84\xA2").glyphs.size() == 5, "what is left out");
	check(lay(field(1000), "A\xC3").glyphs.size() == 1 && lay(field(1000), "\xE2\x84").glyphs.empty() && lay(field(1000), "\xFF\x80"
																															   "A").glyphs.size() == 1,
		  "broken UTF-8");
	check(places(lay(field(1000), "A#NB")) == Places{{-40, 0}, {-40, 200}}, "line mark where lines are not broken");
	const auto marked = lay(field(1000, formats::Align::Left, true), "A#N#NB");
	check(places(marked) == Places{{-40, 0}, {-40, 400}}, "line marks");
	// Room is 600 - 40 + 40 - 100 = 500. The second line has that less a space of 60.
	const auto broken = lay(field(600, formats::Align::Left, true), "AA AA A");
	check(places(broken) == Places{{-40, 0}, {60, 0}, {160, 0}, {220, 0}, {320, 0}, {420, 0}, {-40, 200}}, "broken at a word");
	check(lay(field(560, formats::Align::Left, true), "AA AA").glyphs.back().y == 0 && lay(field(559, formats::Align::Left, true), "AA AA").glyphs.back().y == 200,
		  "broken where it no longer fits");
	check(lay(field(600), "AA AA A").glyphs.back().y == 0, "not broken");
	const auto part = ui::layOut(font, field(1000), "A#NB{X}#NAA#NB", pictures, ui::Lines{1, 2});
	check(part.lines == 4 && places(part) == Places{{-40, 0}, {-40, 200}, {60, 200}} && part.pictures.size() == 1 && part.pictures[0].line == 0, "some of the lines");
	check(ui::layOut(font, field(1000), "A#NB", pictures, ui::Lines{4000000000u, 2}).glyphs.empty() && lay(field(1000), "").lines == 1, "none of the lines");
	const auto withPicture = ui::layOut(font, field(1000), "A{X}B{Y}A{", pictures);
	check(withPicture.pictures.size() == 1 && withPicture.pictures[0].name == "X" && withPicture.pictures[0].x == 60 && places(withPicture) ==
		  Places{{-40, 0}, {380, 0}, {500, 0}}, "picture");
	const auto scaled = ui::layOut(lib->fonts[1], field(2080, formats::Align::Right, false, 160), "AAB", noPictures);
	// 420 and 500 by 160 / 1024 are 65.6 and 78.1.
	check(scaled.scale == 160.0f / 1024 && places(scaled) == Places{{1832, 0}, {1897, 0}, {1962, 0}}, "scaled, cut to whole units, not on pixels");
}

void testStill() {
	const auto lib = formats::parseMovies(library({sample()}, {kFont, kScalable}));
	const auto table = formats::Texts::parse(texts({{0xABCD, "BB"}}));
	if (!lib || !table) {
		check(false, "sample");
		return;
	}
	const auto draw = [&](const ui::Still &still, const formats::Texts *t = nullptr) { return *ui::drawStill(*lib, lib->movies[0], t, still); };
	const auto first = draw({});
	// The clip's matrix turns by a quarter, and the shape's, inside, doubles x and moves by (10, 20).
	check(first.size() == 1 && first[0].vertices.size() == 3 && first[0].vertices[0].x == 980 && first[0].vertices[0].y == 2010 &&
			  first[0].vertices[1].x == 980 && first[0].vertices[1].y == 2210 && first[0].vertices[2].x == 880, "matrices of parents");
	// Alpha 0x80 by 128 of 256: 128 * 127 / 255. Green 0x20 alike.
	check(first[0].color == formats::Color{0x10, 0x0F, 0x30, 63}, "colors of parents");
	check(draw({0, {{"2", {2, 256}}}, {}}).empty() && draw({0, {{"2", {1, 256}}}, {}}).size() == 1, "a key holds until the next, and nothing ends it");
	check(draw({0, {{"2", {0, 0}}}, {}}).empty(), "what code makes clear is not drawn");
	check(draw({1, {}, {}}).size() == 1 && draw({3, {}, {{"var", "A"}}}).size() == 1, "an empty text, and one that has ended");
	const auto text = draw({1, {}, {{"var", "A"}}});
	check(text.size() == 2 && text[1].texture == 0u && text[1].vertices.size() == 6 && text[1].vertices[0].x == -40 && text[1].vertices[0].y == 100 &&
			  text[1].vertices[2].x == 60 && text[1].vertices[2].y == 200, "a text's baseline is its size down");
	const auto icon = draw({1, {}, {{"var", "{icon}A"}}});
	// The picture is 320 wide, so the clip's own place is 160 right of the field's, and half the text's 200 down.
	check(icon.size() == 3 && icon[1].vertices[0].x == 280 && icon[2].vertices[0].x == 130 && icon[2].vertices[0].y == 120, "picture in a text");

	MovieDef m = sample();
	m.main.layers[1].second[0].thing = 4;
	const auto hashed = formats::parseMovies(library({m}, {kFont}));
	check(hashed && ui::drawStill(*hashed, hashed->movies[0], &*table, {1, {}, {}})->size() == 2 &&
			  ui::drawStill(*hashed, hashed->movies[0], nullptr, {1, {}, {}})->size() == 1, "text by hash");
	m = sample();
	m.main.layers[1].second[0].thing = 6;
	const auto button = formats::parseMovies(library({m}, {kFont}));
	check(button && ui::drawStill(*button, button->movies[0], nullptr, {1, {}, {}})->size() == 2, "button");

	// A picture whose clip has a text that shows the same picture.
	m = sample();
	m.dictionary = {{0, 0}, {1, 0}, {5, 0}, {7, 0}, {5, 1}, {1, 1}, {6, 0}};
	m.clips[0].layers[0].second = {{0, 2, 0, 0}};
	m.main.layers[0].second[0].thing = 3;
	m.main.layers[1].second[0].thing = 2;
	const auto self = formats::parseMovies(library({m}, {kFont}));
	const auto shown = self ? ui::drawStill(*self, self->movies[0], nullptr, {1, {}, {{"var", "{icon}A"}}}) : std::unexpected(self.error());
	check(shown && shown->size() == 4, "picture of itself");

	// Each clip holds the one before ten times: ten to the ninth shapes.
	m = MovieDef{};
	m.shapes = {{triangle(0xFFFFFFFF)}};
	m.dictionary = {{0, 0}, {1, 0}};
	for (int i = 0; i < 9; ++i) {
		TimelineDef clip;
		for (int k = 0; k < 10; ++k) {
			clip.layers.push_back({k, {{0, i + 1, 0, 0}}});
		}
		m.clips.push_back(clip);
		m.dictionary.push_back({7, i});
	}
	m.main.layers = {{1, {{0, 10, 0, 0}}}};
	const auto bomb = formats::parseMovies(library({m}, {}));
	const auto blown = bomb ? ui::drawStill(*bomb, bomb->movies[0], nullptr, {}) : std::unexpected(bomb.error());
	check(bomb && !blown && blown.error().code == ErrorCode::Unsupported, "more than is sensible");
	// A long chain.
	m = MovieDef{};
	for (int i = 0; i < 5000; ++i) {
		m.clips.push_back({.frames = 1, .layers = {{1, {{0, i, 0, 0}}}}, .box = {}, .code = {}});
		m.dictionary.push_back({7, i});
	}
	m.main.layers = {{1, {{0, 5000, 0, 0}}}};
	const auto chain = formats::parseMovies(library({m}, {}));
	check(chain && !ui::drawStill(*chain, chain->movies[0], nullptr, {}), "deeper than is sensible");
}

}  // namespace

int main() {
	testParse();
	testRejects();
	testHostile();
	testTexts();
	testLayout();
	testStill();
	return failures == 0 ? 0 : 1;
}
