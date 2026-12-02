// Movies that are made here and open and close each other.
#include <cstdio>
#include <functional>
#include <limits>
#include <random>
#include <string>

#include "movie_builder.h"
#include "movie_code.h"
#include "ui/session.h"

using namespace socom;
using namespace built;
using ui::OpenMovie;
using ui::SessionState;
using ui::toText;
using ui::Value;

namespace {

constexpr std::uint32_t kPopup = 0x8737774D;

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

class TestOutside final : public ui::Outside {
public:
	std::map<std::string, Value> own;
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

using Write = std::function<void(Code &)>;

Write ask(const std::string &command, const std::string &argument) {
	return [=](Code &c) { c.url("FSCommand:" + command, argument); };
}

// A picture of one color; a button with a handler for every condition; and what runs in the first of its frames.
MovieDef film(std::uint32_t hash, std::uint32_t color, const std::vector<std::pair<std::uint32_t, Write>> &handlers, const Write &first = {}, int frames = 1) {
	MovieDef m;
	m.hash = hash;
	m.shapes = {{triangle(color)}};
	m.dictionary = {{0, 0}, {1, 0}, {6, 0}};
	std::vector<std::pair<std::uint32_t, std::string>> made;
	for (const auto &[condition, write] : handlers) {
		Code code(m.strings);
		write(code);
		made.emplace_back(condition, code.end().bytes);
	}
	m.buttons = {{{.frames = 4, .layers = {}, .box = {}, .code = {}}, made}};
	m.main = {.frames = frames, .layers = {{1, {{0, 1, 0, 0}}}, {2, {{0, 2, 0, 0}}}}, .box = {}, .code = {}};
	if (first) {
		Code code(m.strings);
		first(code);
		m.main.code = {{0, -1, code.end().bytes}};
	}
	return m;
}

struct Loaded {
	formats::MovieLibrary library;
	formats::Texts texts;
	ui::Session session() const { return {library, &texts}; }
};

Loaded load(const std::vector<MovieDef> &films) {
	auto library = formats::parseMovies(built::library(films, {kFont}));
	auto table = formats::Texts::parse(texts({{0x1D129628, "FINE"}, {0xBF260190, "AYE"}, {0xC0D462B0, "NAY"}}));
	if (!library || !table) {
		check(false, "movies: " + (library ? table.error().message : library.error().message));
		return {{}, *formats::Texts::parse(texts({{1, ""}}))};
	}
	return {std::move(*library), std::move(*table)};
}

// One session as it goes.
struct Run {
	explicit Run(Loaded with) : loaded(std::move(with)), session(loaded.session()) {}
	// What is seen of a frame: how many draws.
	std::size_t step(std::uint32_t pressed = 0) {
		const auto drawn = session.step(state, pressed, outside);
		check(drawn.has_value(), "a frame");
		return drawn ? drawn->size() : 99;
	}
	std::string open() const {
		std::string out;
		for (const OpenMovie &one : state.open) {
			out += one.hash == ui::movieHash("a") ? 'a' : one.hash == ui::movieHash("b") ? 'b' : one.hash == kPopup ? 'p' : '?';
		}
		return out;
	}
	const OpenMovie &movie(std::string_view name) const {
		static const OpenMovie kNone;
		for (const OpenMovie &one : state.open) {
			if (one.hash == ui::movieHash(name)) {
				return one;
			}
		}
		check(false, "open: " + std::string(name));
		return kNone;
	}
	Loaded loaded;
	ui::Session session;
	SessionState state;
	TestOutside outside;
};

Loaded two(const Write &onCross, const Write &first = {}) {
	return load({film(ui::movieHash("a"), 0xFF0000FF, {{ui::kCross, onCross}}, first),
				 film(ui::movieHash("b"), 0xFF00FF00, {{ui::kCircle, ask("system_RemoveSelf", "")}, {ui::kCross, ask("b_heard", "")}}, {}, 60)});
}

void testOpening() {
	Run run(two(ask("system_Play", "b.swf")));
	check(!run.session.open(run.state, "c") && run.state.open.empty(), "no such movie");
	check(run.session.open(run.state, "a.swf") && run.session.open(run.state, "a") && run.open() == "a", "opened once, with the ending or without");
	check(run.step(ui::kCross) == 1 && run.open() == "ab", "opened");
	check(!run.movie("b").state.started, "its first frame is the next one");
	check(run.step() == 2 && run.movie("b").state.root.frame == 0, "now");
	check(run.step(ui::kCross) == 2 && run.open() == "ab" && run.outside.calls == std::vector<std::string>{"b_heard "}, "one that is open does not open again; all are asked");
	check(run.step(ui::kCircle) == 2 && run.open() == "a", "closed by itself, and still drawn that frame");
	check(run.step() == 1, "gone");
}

void testCalls() {
	{
		Run run(two(ask("system_SwitchMovie", "b")));
		run.session.open(run.state, "a");
		check(run.step(ui::kCross) == 1 && run.open() == "b" && run.step() == 1, "switched");
	}
	{
		Run run(two(ask("system_Stop", "b")));
		run.session.open(run.state, "b");
		run.session.open(run.state, "a");
		check(run.step(ui::kCross) == 2 && run.open() == "a", "stopped from above");
	}
	{
		Run run(two([](Code &c) { c.url("FSCommand:system_Pause", "b").url("FSCommand:system_SetHidden", "b.swf true"); }));
		run.session.open(run.state, "a");
		run.session.open(run.state, "b");
		check(run.step() == 2 && run.step(ui::kCross) == 1, "hidden at once, as it is above");
		const int there = run.movie("b").state.root.frame;
		run.step();
		check(run.movie("b").paused && run.movie("b").state.root.frame == there, "paused");
	}
	{
		Run run(two(ask("system_SetHidden", "b false")));
		run.session.open(run.state, "b");
		run.session.open(run.state, "a");
		run.state.open[0].hidden = true;
		check(run.step(ui::kCross) == 1 && run.step() == 2, "shown a frame later, as it is below");
		run.state.open[0].paused = true;
		check(run.step() == 2, "paused ones are drawn");
		run.state.open[0].hidden = false;
		run.outside.calls.clear();
		run.step(ui::kCircle);
		check(run.open() == "ba" && run.outside.calls.empty(), "and hear nothing");
	}
	{
		Run run(two(ask("system_UnPause", "b")));
		run.session.open(run.state, "b");
		run.session.open(run.state, "a");
		run.state.open[0].paused = true;
		run.step(ui::kCross);
		check(!run.movie("b").paused, "goes on");
	}
	{
		Run run(two([](Code &c) { c.url("FSCommand:system_Play", "c").url("FSCommand:sound_Play", ".X").push("seen").push("system_IsPlaying_a").op(0x1C).push(
			"system_IsPlaying_b").op(0x1C).op(0x21).op(0x1D); }));
		run.session.open(run.state, "a");
		run.step(ui::kCross);
		check(run.open() == "a" && run.outside.calls == std::vector<std::string>{"missing_movie c", "sound_Play .X"}, "what is not here is asked outside");
		check(toText(run.movie("a").state.variables.at("seen")) == "10", "who plays");
	}
	{
		Run run(two([](Code &c) { c.push("valve_x").push(7).op(0x1D); }));
		run.outside.own["valve_x"] = 1.0;
		run.session.open(run.state, "a");
		run.step(ui::kCross);
		check(toText(run.outside.own["valve_x"]) == "7" && run.movie("a").state.variables.empty(), "a variable from outside");
	}
}

void testPopups() {
	{
		Run run(two(ask("system_PlayAsPopup", "b")));
		run.session.open(run.state, "a");
		run.step(ui::kCross);
		check(run.open() == "ab" && run.movie("a").paused && run.movie("b").popup && !run.movie("b").paused, "above the others, which wait");
		run.step(ui::kCross);
		check(run.outside.calls == std::vector<std::string>{"b_heard "}, "buttons go to it");
		run.step(ui::kCircle);
		check(run.open() == "a" && run.movie("a").paused, "closed, and the others still wait");
	}
	{
		Run run(load({film(ui::movieHash("a"), 0xFF0000FF, {{ui::kCross, ask("system_PlayAsPopup", "b")}}),
					  film(ui::movieHash("b"), 0xFF00FF00, {{ui::kCircle, ask("system_RemoveSelf", "UnPauseAll")}})}));
		run.session.open(run.state, "a");
		run.step(ui::kCross);
		run.step(ui::kCircle);
		check(run.open() == "a" && !run.movie("a").paused, "closed, and the others go on");
	}
	const auto withPopup = [](const std::string &kind) {
		return load({film(ui::movieHash("a"), 0xFF0000FF, {{ui::kCross, ask("system_PopupInit", kind)}, {ui::kCircle, ask("a_heard", "")}}),
					 film(kPopup, 0xFF00FF00, {{ui::kCircle, [](Code &c) { c.push("popup_Selection").push(1).op(0x1D).url("FSCommand:popup_Close", ""); }}})});
	};
	{
		Run run(withPopup("yesno 1"));
		run.session.open(run.state, "a");
		run.step(ui::kCross);
		const auto &v = run.state.popup;
		check(run.open() == "ap" && !run.movie("a").paused, "a question");
		check(toText(v.at("popup_NumButtons")) == "2" && toText(v.at("popup_Button1Text")) == "AYE" && toText(v.at("popup_Button2Text")) == "NAY" &&
				  toText(v.at("popup_Selection")) == "1" && toText(v.at("popup_LastButton")) == "-1", "what it starts with");
		run.step(ui::kCircle);
		check(run.open() == "a" && toText(v.at("popup_LastButton")) == "1" && run.outside.calls.empty(), "answered, unheard by the others");
		run.step(ui::kCircle);
		check(run.outside.calls == std::vector<std::string>{"a_heard "}, "which then have the buttons again");
	}
	{
		// What the program asks itself.
		Run run(load({film(ui::movieHash("a"), 0xFF0000FF, {{ui::kCircle, ask("a_heard", "")}}),
					  film(kPopup, 0xFF00FF00, {{ui::kCircle, [](Code &c) { c.push("popup_Selection").push(1).op(0x1D).url("FSCommand:popup_Close", ""); }},
												{ui::kCross, [](Code &c) { c.push("popup_Selection").push(0).op(0x1D).url("FSCommand:popup_Close", ""); }}})}));
		run.session.open(run.state, "a");
		check(!ui::Session::answered(run.state) && run.session.askYesNo(run.state, 0xBF260190), "asked");
		check(run.open() == "ap" && toText(run.state.popup.at("popup_DisplayText")) == "AYE" && toText(run.state.popup.at("popup_Selection")) == "1" && !ui::Session::answered(run.state), "with No first");
		run.step(ui::kCircle);
		check(ui::Session::answered(run.state) == false && run.outside.calls.empty(), "no");
		check(run.session.askYesNo(run.state, 0xBF260190), "again");
		run.step(ui::kCross);
		check(ui::Session::answered(run.state) == true, "yes");
		Run without(two(ask("a_heard", "")));
		check(!without.session.askYesNo(without.state, 0xBF260190) && without.state.open.empty(), "not without a popup");
	}
	{
		Run run(withPopup("OK"));
		run.session.open(run.state, "a");
		run.step(ui::kCross);
		const auto &v = run.state.popup;
		check(toText(v.at("popup_NumButtons")) == "1" && toText(v.at("popup_Button1Text")) == "FINE" && toText(v.at("popup_Button2Text")).empty() &&
				  toText(v.at("popup_Selection")) == "0", "one button");
	}
	{
		Run run(two(ask("system_PopupInit", "OK")));
		run.session.open(run.state, "a");
		run.step(ui::kCross);
		check(run.open() == "a" && run.outside.calls == std::vector<std::string>{"missing_movie popup"}, "a library without one");
	}
	{
		// Opens and closes as long as code may run.
		Run run(load({film(ui::movieHash("a"), 0xFF0000FF, {}, [](Code &c) { c.url("FSCommand:system_PopupInit", "OK").jump(-14); }), film(kPopup, 0xFF00FF00, {})}));
		run.session.open(run.state, "a");
		run.step();
		check(run.open() == "ap" && run.movie("a").state.problems == 1, "no end of questions: " + run.open());
	}
	{
		// As many as may be open, and then a question.
		std::vector<MovieDef> films{film(ui::movieHash("a"), 0xFF0000FF, {{ui::kCross, ask("system_PopupInit", "OK")}}), film(kPopup, 0xFF00FF00, {})};
		for (int i = 0; i < 31; ++i) {
			films.push_back(film(ui::movieHash("n" + std::to_string(i)), 0xFFFFFFFF, {}));
		}
		Run run(load(films));
		run.session.open(run.state, "a");
		for (int i = 0; i < 31; ++i) {
			check(run.session.open(run.state, "n" + std::to_string(i)), "room");
		}
		check(!run.session.open(run.state, "popup"), "no such one, and no room");
		run.step(ui::kCross);
		check(run.state.open.size() == 32 && run.outside.calls == std::vector<std::string>{"missing_movie popup"}, "no room for a question");
		check(run.session.load(run.session.save(run.state)) == run.state, "that many can be saved");
		SessionState more = run.state;
		more.open.push_back({});
		more.open.back().hash = kPopup;
		check(!run.session.load(run.session.save(more)), "more cannot be loaded");
	}
}

void testWindow() {
	std::string how = "NAME(told) LINES(2)";
	MovieDef m = film(ui::movieHash("a"), 0xFF0000FF, {{ui::kCross, ask("system_ScrollTextStart", how)}, {ui::kDown, ask("system_ScrollTextDown", "")},
		{ui::kUp, ask("system_ScrollTextUp", "")}, {ui::kCircle, ask("system_ScrollTextStop", "")}, {ui::kLeft, ask("system_ScrollTextStart", "NAME(other) LINES(1)")},
		{ui::kRight, ask("system_ScrollTextStart", "NAME(told) LINES(0)")}});
	m.dictionary.push_back({5, 0});
	m.texts = {{.variable = static_cast<int>(m.strings.size())}};
	m.strings += std::string("told") + '\0';
	m.main.layers.push_back({3, {{0, 3, 0, 0}}});
	Run run(load({m}));
	run.outside.own["told"] = std::string("A#NB#NAA#NBBB");
	run.session.open(run.state, "a");
	// The vertices of the text, of all that is drawn.
	const auto seen = [&](std::uint32_t pressed = 0) {
		const auto drawn = run.session.step(run.state, pressed, run.outside);
		return drawn && drawn->size() > 1 ? drawn->back().vertices.size() / 6 : 0;
	};
	(void)seen();
	check(seen(ui::kCross) == 7, "all of it");
	const auto first = [&] { return run.state.open[0].window ? static_cast<int>(run.state.open[0].window->lines.first) : -1; };
	check(seen() == 2 && first() == 0, "two lines");
	const auto high = run.session.step(run.state, ui::kDown, run.outside);
	check(seen() == 2 && first() == 0, "the first time only to the top");
	(void)seen(ui::kDown);
	const auto next = run.session.step(run.state, 0, run.outside);
	check(next && high && next->back().vertices.size() == 18 && next->back().vertices[0].y == high->back().vertices[0].y && first() == 1, "the next one, where the first was");
	(void)seen(ui::kDown);
	check(seen(ui::kDown) == 5 && seen() == 5 && first() == 2, "the last two, and no further");
	const auto again = run.session.load(run.session.save(run.state));
	check(again && *again == run.state && again->open[0].window, "saved");
	SessionState bad = run.state;
	bad.open[0].window->lines.count = 0;
	check(!run.session.load(run.session.save(bad)), "no lines");
	bad.open[0].window = {"", {0, 2}};
	check(!run.session.load(run.session.save(bad)), "of nothing");
	(void)seen(ui::kCircle);
	(void)seen(ui::kCross);
	check(seen() == 5 && first() == 2, "stopped and started, where it was");
	(void)seen(ui::kUp);
	check(seen() == 2 && first() == 0, "until it is scrolled");
	(void)seen(ui::kDown);
	for (int i = 0; i < 4; ++i) {
		(void)seen(ui::kUp);
	}
	check(seen() == 2 && first() == 0, "back");
	run.outside.own["told"] = std::string("A");
	(void)seen(ui::kDown);
	check(seen() == 1 && first() == 0, "not where all is seen");
	run.outside.own["told"] = std::string("A#NB#NAA#NBBB");
	(void)seen(ui::kDown);
	(void)seen(ui::kRight);
	check(first() == 1 && run.outside.calls.back() == "system_ScrollTextStart NAME(told) LINES(0)", "no lines asked");
	(void)seen(ui::kLeft);
	check(seen(ui::kDown) == 7 && first() == 0, "another's");
}

void testSave() {
	Run run(load({film(ui::movieHash("a"), 0xFF0000FF, {{ui::kCross, ask("system_PopupInit", "YESNO")}, {ui::kCircle, ask("system_Play", "b")}}, {}, 9),
								film(ui::movieHash("b"), 0xFF00FF00, {}, [](Code &c) { c.push("n").push(0.5).op(0x1D); }, 5), film(kPopup, 0xFF00FF00, {})}));
	run.session.open(run.state, "a");
	run.step(ui::kCircle);
	run.step(ui::kCross);
	run.step();
	run.state.open[0].paused = true;
	run.state.open[1].hidden = true;
	run.state.popup["popup_Selection"] = 0.5;
	check(run.open() == "abp", "three movies");
	const auto bytes = run.session.save(run.state);
	const auto again = run.session.load(bytes);
	check(again && *again == run.state && run.session.save(*again) == bytes, "saved and loaded" + (again ? "" : ": " + again.error()));
	if (!again) {
		return;
	}
	SessionState other = *again;
	for (int i = 0; i < 12; ++i) {
		run.step();
		(void)run.session.step(other, 0, run.outside);
	}
	check(other == run.state, "and goes on alike");

	int cut = 0;
	for (std::size_t n = 0; n < bytes.size(); ++n) {
		cut += run.session.load(std::span(bytes).first(n)) ? 1 : 0;
	}
	check(cut == 0, "cut states");
	auto longer = bytes;
	longer.push_back(std::byte{0});
	check(!run.session.load(longer), "more than a state");
	const auto with = [&](std::size_t at, int value) {
		auto changed = bytes;
		changed[at] = static_cast<std::byte>(value);
		return run.session.load(changed);
	};
	check(!with(0, 1) && !with(4, 9) && with(4, 9).error().contains("version"), "another kind or version");
	check(!with(12, 1) && !with(16, 2) && !with(8, 200), "another movie, a flag of neither, too many");
	const std::string text(reinterpret_cast<const char *>(bytes.data()), bytes.size());
	check(!with(text.find("popup_Button2Text") + 12, '1'), "a variable twice");
	const auto refused = [&](const std::function<void(SessionState &)> &change) {
		SessionState state = *again;
		change(state);
		return !run.session.load(run.session.save(state));
	};
	check(refused([](SessionState &s) { s.open.push_back(s.open[0]); }), "a movie twice");
	check(refused([](SessionState &s) { s.popup["popup_Selection"] = std::numeric_limits<double>::infinity(); }), "no number");
	check(refused([](SessionState &s) { s.popup["popup_Selection"] = std::string(9000, 'x'); }), "a text too long");

	std::mt19937 random(7);
	int survived = 0;
	for (int i = 0; i < 20'000; ++i) {
		auto wild = bytes;
		for (int k = 0; k < 1 + i % 3; ++k) {
			wild[random() % wild.size()] = static_cast<std::byte>(random());
		}
		auto state = run.session.load(wild);
		if (state) {
			++survived;
			for (int k = 0; k < 3; ++k) {
				(void)run.session.step(*state, 0xFFFF, run.outside);
			}
			const auto kept = run.session.load(run.session.save(*state));
			check(kept && *kept == *state, "what a damaged state became can be saved");
		}
	}
	check(survived > 50 && survived < 19'000, "damaged states that load: " + std::to_string(survived));
}

}  // namespace

int main() {
	testOpening();
	testCalls();
	testPopups();
	testWindow();
	testSave();
	return failures == 0 ? 0 : 1;
}
