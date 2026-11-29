// Playing movies that are made here.
#include <cmath>
#include <functional>
#include <cstdio>
#include <limits>
#include <random>
#include <string>

#include "movie_builder.h"
#include "ui/code.h"
#include "ui/player.h"

using namespace socom;
using namespace built;
using ui::Instance;
using ui::PlayerState;
using ui::toText;
using ui::Value;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

class TestHost final : public ui::Host {
public:
	std::map<std::string, Value> own;  // names that are the program's
	std::vector<std::string> calls;
	std::optional<Value> get(std::string_view name) const override {
		const auto found = own.find(std::string(name));
		return found == own.end() ? std::nullopt : std::optional(found->second);
	}
	bool set(std::string_view name, const Value &value) override {
		const auto found = own.find(std::string(name));
		if (found == own.end()) {
			return false;
		}
		found->second = value;
		return true;
	}
	void call(std::string_view command, std::string_view argument) override { calls.push_back(std::string(command) + " " + std::string(argument)); }
};

// Code, with the movie's strings as it goes.
class Code {
public:
	explicit Code(std::string &strings) : strings_(strings) {}
	Code &push(const std::string &text) { return op(0x96).raw("\0", 1).number(string(text)); }
	Code &push(const char *text) { return push(std::string(text)); }
	Code &push(int value) { return push(static_cast<double>(value)); }
	Code &push(double value) { return op(0x96).raw("\1", 1).number(std::bit_cast<std::uint32_t>(static_cast<float>(value))); }
	Code &pushHash(std::uint32_t which) { return op(0x96).raw("\0", 1).number(which << 16); }
	Code &op(int code) {
		bytes += static_cast<char>(code);
		return *this;
	}
	Code &url(const std::string &what, const std::string &argument) { return op(0x83).number(string(what)).number(string(argument)); }
	Code &target(const std::string &name) { return op(0x8B).number(string(name)); }
	Code &label(const std::string &name) { return op(0x8C).number(string(name)); }
	Code &frame(int n) { return op(0x81).half(n); }
	Code &jump(int by) { return op(0x99).half(by); }
	Code &jumpIf(int by) { return op(0x9D).half(by); }
	Code &gotoExpression(int play) { return op(0x9F).raw(play != 0 ? "\1" : "\0", 1); }
	Code &url2() { return op(0x9A).raw("\0", 1); }
	Code &end() { return op(0); }
	std::string bytes;

private:
	Code &raw(const char *data, std::size_t size) {
		bytes.append(data, size);
		return *this;
	}
	Code &number(std::uint32_t v) {
		for (int i = 0; i < 4; ++i) {
			bytes += static_cast<char>(v >> (8 * i));
		}
		return *this;
	}
	Code &half(int v) {
		bytes += static_cast<char>(v);
		bytes += static_cast<char>(v >> 8);
		return *this;
	}
	std::uint32_t string(const std::string &text) {
		std::size_t at = 0;
		while (at < strings_.size()) {
			const std::string here = strings_.c_str() + at;
			if (here == text) {
				return static_cast<std::uint32_t>(at);
			}
			at += here.size() + 1;
		}
		strings_ += text + '\0';
		return static_cast<std::uint32_t>(at);
	}
	std::string &strings_;
};

int nameOf(std::string &strings, const std::string &text) {
	// As Code puts it there.
	const Code code = Code(strings).label(text);
	return static_cast<unsigned char>(code.bytes[1]) | static_cast<unsigned char>(code.bytes[2]) << 8;
}

struct Loaded {
	formats::MovieLibrary library;
	formats::Texts texts;
	ui::Player player() const { return {library, library.movies[0], &texts}; }
};

Loaded load(const MovieDef &m) {
	auto library = formats::parseMovies(built::library({m}, {kFont}));
	auto table = formats::Texts::parse(texts({{0xABCD, "AB"}}));
	if (!library || !table) {
		check(false, "movie: " + (library ? table.error().message : library.error().message));
		return {{{}, {}, {formats::Movie{}}}, *formats::Texts::parse(texts({{1, ""}}))};
	}
	return {std::move(*library), std::move(*table)};
}

// What a variable is after code ran in the only frame of a movie.
Value result(const std::function<void(Code &)> &write, TestHost &host, std::uint32_t *problems = nullptr) {
	MovieDef m;
	Code code(m.strings);
	code.push("out");
	write(code);
	code.op(0x1D).end();
	m.hashes = {0xABCD, 0xFFFF};
	m.main.code = {{0, -1, code.bytes}};
	const Loaded loaded = load(m);
	PlayerState state;
	loaded.player().step(state, 0, host);
	loaded.player().step(state, 0, host);
	if (problems != nullptr) {
		*problems = state.problems;
	}
	const auto found = state.variables.find("out");
	return found == state.variables.end() ? Value{std::string("(unset)")} : found->second;
}

void testOpcodes() {
	TestHost host;
	const auto text = [&](const std::string &what, const std::string &want, const std::function<void(Code &)> &write) {
		const std::string got = toText(result(write, host));
		check(got == want, what + ": " + got);
	};
	text("add", "5", [](Code &c) { c.push("2").push(3).op(0x0A); });
	text("subtract", "-1", [](Code &c) { c.push("2").push(3).op(0x0B); });
	text("multiply", "7.5", [](Code &c) { c.push("2.5").push(3).op(0x0C); });
	text("divide", "0.4", [](Code &c) { c.push("2").push("5").op(0x0D); });
	text("divide by 0", "0", [](Code &c) { c.push("2").push(0).op(0x0D); });
	text("equal numbers", "1", [](Code &c) { c.push("2.0").push(2).op(0x0E); });
	text("text is 0", "1", [](Code &c) { c.push("abc").push(0).op(0x0E); });
	text("less", "1", [](Code &c) { c.push(2).push("10").op(0x0F); });
	text("not less", "0", [](Code &c) { c.push(2).push(2).op(0x0F); });
	text("and", "0", [](Code &c) { c.push(2).push(0).op(0x10); });
	text("or", "1", [](Code &c) { c.push(2).push(0).op(0x11); });
	text("not", "1", [](Code &c) { c.push("").op(0x12); });
	text("same text", "0", [](Code &c) { c.push("2").push("2.0").op(0x13); });
	text("length", "3", [](Code &c) { c.push("abc").op(0x14); });
	text("part", "bc", [](Code &c) { c.push("abcd").push(2).push(2).op(0x15); });
	text("part past the end", "", [](Code &c) { c.push("abcd").push(9).push(2).op(0x15); });
	text("part of a negative", "", [](Code &c) { c.push("abcd").push(-5).push(-2).op(0x15); });
	text("pop", "1", [](Code &c) { c.push(1).push(2).op(0x17); });
	text("whole", "-2", [](Code &c) { c.push("-2.9").op(0x18); });
	text("join", "ab3", [](Code &c) { c.push("ab").push(3).op(0x21); });
	text("character", "65", [](Code &c) { c.push("AB").op(0x32); });
	text("unset variable", "", [](Code &c) { c.push("nothing").op(0x1C); });
	text("text by hash", "AB", [](Code &c) { c.pushHash(1); });
	text("text by a hash that the table lacks", "", [](Code &c) { c.pushHash(2); });
	text("frame", "1", [](Code &c) { c.push("").push(4).op(0x22); });
	text("frames", "1", [](Code &c) { c.push("").push(5).op(0x22); });
	text("alpha", "100", [](Code &c) { c.push("").push(6).op(0x22); });
	text("of nobody", "", [](Code &c) { c.push("nobody").push(4).op(0x22); });
	text("jump over", "1", [](Code &c) { c.push(1).jump(6).push(2); });
	text("jump if", "1", [](Code &c) { c.push(1).push(1).jumpIf(6).push(2); });
	text("jump if not", "2", [](Code &c) { c.push(5).push(0).jumpIf(7).op(0x17).push(2); });
	text("empty stack", "x", [](Code &c) { c.op(0x17).op(0x17).push("out").push("x"); });

	std::uint32_t problems = 0;
	const auto problem = [&](const std::string &what, const std::function<void(Code &)> &write) {
		const Value got = result(write, host, &problems);
		check(problems == 1 && toText(got) == "(unset)", what + ": " + std::to_string(problems) + " problems, " + toText(got));
	};
	problem("loop without an end", [](Code &c) { c.jump(-3); });
	problem("stack without an end", [](Code &c) { c.push(1).jump(-9); });
	problem("stack of 300", [](Code &c) {
		for (int i = 0; i < 300; ++i) {
			c.push(1);
		}
	});
	problem("jump out", [](Code &c) { c.jump(10'000); });
	problem("jump back out", [](Code &c) { c.jump(-100); });
	problem("unknown opcode", [](Code &c) { c.op(0x3F); });
	problem("unknown opcode with operands", [](Code &c) { c.op(0x88); });
	problem("string that is not there", [](Code &c) { c.op(0x8C).op(0xFF).op(0xFF).op(0).op(0); });
	problem("hash that is not there", [](Code &c) { c.pushHash(3); });
	problem("infinite number", [](Code &c) { c.push(static_cast<double>(std::numeric_limits<float>::infinity())); });
	(void)result([](Code &c) {
		c.push("abcdefgh").op(0x1D).push("x").push("abcdefgh").op(0x1D);
		// x = x + x, again and again
		c.push("x").push("x").op(0x1C).push("x").op(0x1C).op(0x21).op(0x1D).jump(-25);
	}, host, &problems);
	check(problems == 1, "text without an end");
	// A property that cannot be told is a problem, and the code goes on.
	check(toText(result([](Code &c) { c.push("").push(0).op(0x22); }, host, &problems)).empty() && problems == 1, "place that a key gave");
	MovieDef cut;
	cut.main.code = {{0, -1, std::string("\x96\0\0", 3)}};
	const Loaded loaded = load(cut);
	PlayerState state;
	loaded.player().step(state, 0, host);
	loaded.player().step(state, 0, host);
	check(state.problems == 1, "cut code");
}

void testValues() {
	check(ui::toNumber(std::string(" 12abc")) == 12 && ui::toNumber(std::string("+3")) == 3 && ui::toNumber(std::string("inf")) == 0 &&
			  ui::toNumber(std::string("")) == 0 && ui::toNumber(std::string("1e999")) == 0, "numbers of texts");
	check(ui::toText(3.0) == "3" && ui::toText(-0.5) == "-0.5" && ui::toText(1e15) == "1e+15" && ui::toText(0.1 + 0.2) == "0.3", "texts of numbers");
	check(ui::plainName("_level0:a") == "a" && ui::plainName("/:a") == "a" && ui::plainName("a:b") == "a:b", "names");
}

void testHost() {
	TestHost host;
	host.own = {{"valve_x", 4.0}};
	check(toText(result([](Code &c) { c.push("valve_x").op(0x1C); }, host)) == "4", "the program's variable");
	check(toText(result([](Code &c) { c.push("_level0:valve_x").push("7").op(0x1D).push("valve_x").op(0x1C); }, host)) == "7" &&
			  toText(host.own["valve_x"]) == "7", "set");
	(void)result([](Code &c) {
		c.url("FSCommand:system_Play", "other.swf").push("FSCommand:sound_").push("Play").op(0x21).push(".X").url2().push("plain").push(2).url2();
	}, host);
	check(host.calls == std::vector<std::string>{"system_Play other.swf", "sound_Play .X", "plain 2"}, "calls");
	check(toText(result([](Code &c) { c.push("_level0:a").push(5).op(0x1D).push("/:a").op(0x1C); }, host)) == "5", "one set of variables");
}

std::vector<int> frames(const Loaded &loaded, int steps) {
	TestHost host;
	PlayerState state;
	std::vector<int> out;
	for (int i = 0; i < steps; ++i) {
		loaded.player().step(state, 0, host);
		out.push_back(state.root.frame);
	}
	return out;
}

void testTimelines() {
	const auto movie = [](int count, const std::vector<std::pair<int, std::function<void(Code &)>>> &codes) {
		MovieDef m;
		m.main.frames = count;
		for (const auto &[frame, write] : codes) {
			Code code(m.strings);
			write(code);
			const int label = nameOf(m.strings, "f" + std::to_string(frame));
			m.main.code.emplace_back(frame, label, code.end().bytes);
		}
		return load(m);
	};
	using Frames = std::vector<int>;
	check(frames(movie(3, {}), 7) == Frames{0, 1, 2, 0, 1, 2, 0}, "goes round");
	check(frames(movie(1, {}), 3) == Frames{0, 0, 0}, "one frame");
	check(frames(movie(4, {{2, [](Code &c) { c.op(0x07); }}}), 6) == Frames{0, 1, 2, 2, 2, 2}, "stop");
	check(frames(movie(6, {{1, [](Code &c) { c.label("f4"); }}, {4, [](Code &) {}}}), 6) == Frames{0, 1, 4, 4, 4, 4}, "a goto stops, a frame later");
	check(frames(movie(6, {{1, [](Code &c) { c.label("f4").op(0x06); }}, {4, [](Code &) {}}}), 6) == Frames{0, 1, 4, 5, 0, 1}, "goto and play");
	check(frames(movie(6, {{1, [](Code &c) { c.frame(3); }}}), 4) == Frames{0, 1, 3, 3}, "goto by number, from 0");
	check(frames(movie(6, {{1, [](Code &c) { c.push(3).gotoExpression(1); }}}), 4) == Frames{0, 1, 2, 3}, "by expression, from 1");
	check(frames(movie(6, {{1, [](Code &c) { c.push("f4").gotoExpression(0); }}, {4, [](Code &) {}}}), 4) == Frames{0, 1, 4, 4}, "by expression, a label");
	check(frames(movie(6, {{1, [](Code &c) { c.frame(6); }}}), 4) == Frames{0, 1, 2, 3}, "goto past the end does nothing");
	check(frames(movie(6, {{1, [](Code &c) { c.label("nowhere"); }}}), 4) == Frames{0, 1, 2, 3}, "goto to no label does nothing");
	check(frames(movie(6, {{1, [](Code &c) { c.op(0x04); }}, {2, [](Code &c) { c.op(0x05); }}}), 4) == Frames{0, 1, 2, 1}, "next and previous");

	// A frame that sends to itself runs its code each time.
	MovieDef m;
	Code code(m.strings);
	code.push("n").push("n").op(0x1C).push(1).op(0x0A).op(0x1D).frame(1).op(0x06).end();
	m.main.frames = 2;
	m.main.code = {{1, -1, code.bytes}};
	const Loaded loop = load(m);
	TestHost host;
	PlayerState state;
	for (int i = 0; i < 6; ++i) {
		loop.player().step(state, 0, host);
	}
	check(state.root.frame == 1 && toText(state.variables["n"]) == "4", "idle: " + toText(state.variables["n"]));

	// One that plays on its only frame does not.
	m = {};
	m.main.code = {{0, -1, Code(m.strings).push("n").push("n").op(0x1C).push(1).op(0x0A).op(0x1D).end().bytes}};
	const Loaded single = load(m);
	PlayerState once;
	for (int i = 0; i < 4; ++i) {
		single.player().step(once, 0, host);
	}
	check(toText(once.variables["n"]) == "1", "code of an only frame");
}

// A clip of three frames with a name, which stops; a button; a text.
MovieDef scene() {
	MovieDef m;
	Code stop(m.strings), send(m.strings), press(m.strings), other(m.strings);
	stop.op(0x07).end();
	send.target("clip/inner").label("go").target("").push("clip").op(0x20).target("").end();
	press.push("pressed").push("A").op(0x1D).target("clip").frame(1).end();
	other.push("other").push(1).op(0x1D).end();
	const int go = nameOf(m.strings, "go"), clip = nameOf(m.strings, "clip"), inner = nameOf(m.strings, "inner");
	m.shapes = {{triangle(0xFFFFFFFF)}};
	m.dictionary = {{0, 0}, {1, 0}, {7, 0}, {7, 1}, {6, 0}, {5, 0}};
	m.texts = {{.variable = nameOf(m.strings, "pressed")}};
	m.clips = {{.frames = 3, .layers = {{1, {{0, 1, 0, 0}, {2, 0, 0, 0}}}}, .box = {}, .code = {{0, -1, stop.bytes}, {2, go, stop.bytes}}},
			   {.frames = 2, .layers = {{1, {{0, 2, 0, 0, inner}}}}, .box = {}, .code = {{0, -1, stop.bytes}}}};
	m.buttons = {{{.frames = 4, .layers = {}, .box = {}, .code = {}}, {{0x10, press.bytes}, {0x20, other.bytes}}}};
	m.main = {.frames = 4, .layers = {{1, {{0, 3, 0, 0, clip}}}, {2, {{1, 4, 0, 0}}}, {3, {{0, 5, 0, 0}}}}, .box = {},
			  .code = {{2, -1, send.bytes}, {3, -1, stop.bytes}}};
	return m;
}

void testClips() {
	const Loaded loaded = load(scene());
	const ui::Player player = loaded.player();
	TestHost host;
	PlayerState state;
	const auto step = [&](std::uint32_t pressed = 0) { player.step(state, pressed, host); };
	step();
	check(state.root.children.size() == 1 && state.root.children[0].children.size() == 1 && state.root.children[0].thing == 3, "clips are made");
	const auto drawn = [&] { return player.draw(state, host)->size(); };
	check(drawn() == 1, "a clip in a clip is drawn");
	step(0x10);
	check(state.root.children.size() == 2 && toText(state.variables["pressed"]) == "A" && !state.variables.contains("other"), "a button's handler, once the button is there");
	check(state.root.children[0].frame == 0 && state.root.children[0].sent, "what a handler sends on goes a frame later");
	check(drawn() == 2, "a text shows what a handler set");
	step();
	check(state.root.frame == 2 && state.root.children[0].frame == 1, "sent by a handler");
	check(state.root.children[0].children[0].frame == 0 && !state.root.children[0].alpha, "code of a frame is not seen in it");
	step();
	const Instance &inner = state.root.children[0].children[0];
	check(inner.frame == 2 && inner.children.empty() && state.root.children[0].frame == 1, "sent by a path");
	check(state.problems == 0, "no problems");
	check(drawn() == 1, "what the clip no longer has is not drawn");
	step(0x30);
	check(state.variables.contains("other"), "two buttons at once");

	// Alpha and the like, set by code on a clip.
	MovieDef m = scene();
	Code code(m.strings);
	const auto set = [&](double property, double value) { code.push("clip").push(property).push(value).op(0x23); };
	set(6, 50);
	set(0, 10);
	set(1, 20);
	set(2, 300);
	set(3, 50);
	code.end();
	m.main.code[0] = {2, -1, code.bytes};
	const Loaded changed = load(m);
	PlayerState s;
	for (int i = 0; i < 3; ++i) {
		changed.player().step(s, 0, host);
	}
	const auto before = changed.player().draw(s, host);
	changed.player().step(s, 0, host);
	const auto after = changed.player().draw(s, host);
	check(before && after && (*before)[0].color[3] == 255 && (*after)[0].color[3] == 127 && (*after)[0].vertices[0].x == 200 &&
			  (*after)[0].vertices[0].y == 400 && (*after)[0].vertices[1].x == 500 && (*after)[0].vertices[2].y == 450, "properties");
	m.main.code[0] = {2, -1, Code(m.strings).push("clip").push(7).push(0).op(0x23).end().bytes};
	const Loaded hidden = load(m);
	PlayerState h;
	for (int i = 0; i < 4; ++i) {
		hidden.player().step(h, 0, host);
	}
	check(h.root.children.size() == 2 && hidden.player().draw(h, host)->empty(), "hidden");
	check(!h.root.children[0].visible, "flag");

	// A clip that goes and comes is new; one that only moves is not.
	m = scene();
	m.main = {.frames = 4, .layers = {{1, {{0, 2, 0, 0}, {1, 2, 0, 0}, {2, 0, 0, 0}, {3, 2, 0, 0}}}}, .box = {}, .code = {}};
	m.clips[0].code.clear();
	const Loaded coming = load(m);
	PlayerState c;
	std::vector<int> at;
	for (int i = 0; i < 4; ++i) {
		coming.player().step(c, 0, host);
		at.push_back(c.root.children.empty() ? -1 : c.root.children[0].frame);
	}
	check(at == std::vector<int>{0, 1, -1, 0}, "same clip, no clip, new clip");
	m.main.layers[0].second = {{0, 2, 0, 0}, {2, 3, 0, 0}};
	const Loaded other = load(m);
	PlayerState o;
	for (int i = 0; i < 3; ++i) {
		other.player().step(o, 0, host);
	}
	check(o.root.children[0].thing == 3 && o.root.children[0].frame == 0 && o.root.children[0].children.size() == 1, "another clip is new");

	// A name that a later key gives is not known before.
	m = scene();
	const int later = nameOf(m.strings, "later");
	const auto toLater = Code(m.strings).target("later").frame(1).end().bytes;
	m.main = {.frames = 4, .layers = {{1, {{0, 2, 0, 0}, {2, 2, 0, 0, later}}}}, .box = {}, .code = {{0, -1, toLater}, {2, -1, toLater}}};
	const Loaded named = load(m);
	PlayerState n;
	std::vector<int> there;
	for (int i = 0; i < 4; ++i) {
		named.player().step(n, 0, host);
		there.push_back(n.root.children[0].frame);
	}
	check(there == std::vector<int>{0, 0, 0, 1}, "a name from the key that gives it");
}

void testLimits() {
	// Each clip holds the one before ten times.
	MovieDef m;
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
	const Loaded bomb = load(m);
	TestHost host;
	PlayerState state;
	bomb.player().step(state, 0, host);
	check(state.problems > 0, "too many clips");
	m = {};
	for (int i = 0; i < 5000; ++i) {
		m.clips.push_back({.frames = 1, .layers = {{1, {{0, i, 0, 0}}}}, .box = {}, .code = {}});
		m.dictionary.push_back({7, i});
	}
	m.main.layers = {{1, {{0, 5000, 0, 0}}}};
	const Loaded chain = load(m);
	PlayerState deep;
	chain.player().step(deep, 0, host);
	chain.player().step(deep, 0, host);
	std::size_t depth = 0;
	for (const Instance *i = &deep.root; !i->children.empty(); i = &i->children[0]) {
		++depth;
	}
	check(depth == 64, "clips in clips: " + std::to_string(depth));
	check(chain.player().load(chain.player().save(deep)) == deep, "and they can be saved");
}

void testSave() {
	const Loaded loaded = load(scene());
	const ui::Player player = loaded.player();
	TestHost host;
	PlayerState state;
	for (int i = 0; i < 5; ++i) {
		player.step(state, i == 2 ? 0x30 : 0, host);
	}
	state.variables["number"] = 0.1;
	state.root.children[0].x = -3.25;
	state.root.children[0].scaleY = 12;
	state.root.children[0].visible = false;
	const auto bytes = player.save(state);
	auto again = player.load(bytes);
	check(again && *again == state && player.save(*again) == bytes, "saved and loaded" + (again ? "" : ": " + again.error()));
	if (!again) {
		return;
	}
	for (int i = 0; i < 4; ++i) {
		player.step(state, 0x10, host);
		player.step(*again, 0x10, host);
	}
	check(*again == state, "and goes on alike");
	std::size_t loadedCut = 0;
	for (std::size_t size = 0; size < bytes.size(); ++size) {
		loadedCut += player.load(std::span(bytes).first(size)).has_value() ? 1u : 0u;
	}
	check(loadedCut == 0, "cut states");
	auto longer = bytes;
	longer.push_back(std::byte{0});
	check(!player.load(longer), "more than a state");
	const auto changed = [&](std::size_t at, unsigned by) {
		auto copy = bytes;
		copy[at] ^= static_cast<std::byte>(by);
		return player.load(copy);
	};
	check(!changed(0, 1) && !changed(4, 1) && changed(4, 1).error().contains("version") && changed(8, 1).error().contains("another movie"), "what it is of");
	auto wrong = *again;
	wrong.root.frame = 4;
	check(!player.load(player.save(wrong)), "a frame that is not there");
	wrong = *again;
	wrong.root.children[0].next = 2;
	check(!player.load(player.save(wrong)), "a next frame that is not there");
	wrong = *again;
	wrong.root.children[0].thing = 2;
	check(!player.load(player.save(wrong)), "a thing that its frame has not");
	std::mt19937 random(7);
	std::size_t survived = 0;
	for (int i = 0; i < 20'000; ++i) {
		auto copy = bytes;
		for (auto left = 1 + random() % 3; left > 0; --left) {
			copy[random() % copy.size()] = static_cast<std::byte>(random());
		}
		if (auto wild = player.load(copy)) {
			++survived;
			player.step(*wild, 0xFFFF, host);
			(void)player.draw(*wild, host);
			player.step(*wild, 0, host);
		}
	}
	check(survived > 50 && survived < 19'000, "damaged states that load: " + std::to_string(survived));
}

void testHostileCode() {
	std::mt19937 random(11);
	constexpr int kOpcodes[] = {0x04, 0x05, 0x06, 0x07, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x17, 0x18,
								0x1C, 0x1D, 0x20, 0x21, 0x22, 0x23, 0x26, 0x32, 0x81, 0x83, 0x8B, 0x8C, 0x96, 0x99, 0x9A, 0x9D, 0x9F};
	TestHost host;
	for (int i = 0; i < 400; ++i) {
		MovieDef m = scene();
		std::string code;
		for (int k = 0; k < 60; ++k) {
			code += static_cast<char>(kOpcodes[random() % std::size(kOpcodes)]);
			for (auto left = random() % 6; left > 0; --left) {
				code += static_cast<char>(random() % 3 == 0 ? random() : random() % 8);
			}
		}
		m.main.code[0] = {2, -1, code};
		m.buttons[0].second[0].second = code;
		const Loaded loaded = load(m);
		PlayerState a, b;
		TestHost one, two;
		for (int k = 0; k < 6; ++k) {
			loaded.player().step(a, 0x10, one);
			loaded.player().step(b, 0x10, two);
			(void)loaded.player().draw(a, one);
		}
		if (!(a == b) || one.calls != two.calls) {
			check(false, "the same code does the same");
			return;
		}
		if (loaded.player().load(loaded.player().save(a)) != a) {
			check(false, "what code made can be saved");
			return;
		}
	}
}

}  // namespace

int main() {
	testOpcodes();
	testValues();
	testHost();
	testTimelines();
	testClips();
	testLimits();
	testSave();
	testHostileCode();
	return failures == 0 ? 0 : 1;
}
