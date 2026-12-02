#include "ui/session.h"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <utility>

#include "formats/names.h"

namespace socom::ui {

namespace {

using formats::Movie;

constexpr std::size_t kMostOpen = 32;
constexpr std::uint32_t kPopupMovie = 0x8737774D;  // its name is not known
// The texts of a popup's buttons, by the hashes of their key names.
constexpr std::uint32_t kOk = 0x1D129628, kYes = 0xBF260190, kNo = 0xC0D462B0;
constexpr std::uint32_t kMagic = 0x53554F53;  // "SOUS"
constexpr std::uint32_t kVersion = 2;
constexpr std::size_t kMostVariables = 256;
constexpr std::size_t kLongestText = 8192;
constexpr std::size_t kMostLines = 256;

std::string_view firstWord(std::string_view &text) {
	while (text.starts_with(' ')) {
		text.remove_prefix(1);
	}
	const std::size_t end = std::min(text.find(' '), text.size());
	const std::string_view word = text.substr(0, end);
	text.remove_prefix(end);
	return word;
}

bool same(std::string_view a, std::string_view b) {
	const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
	return std::ranges::equal(a, b, {}, lower, lower);
}

}  // namespace

std::uint32_t movieHash(std::string_view name) { return formats::nameHash(name.ends_with(".swf") ? std::string(name) : std::string(name) + ".swf"); }

// What one movie reaches: the session first, then what is outside.
class SessionHost final : public Host {
public:
	SessionHost(const Session &session, SessionState &state, Outside &outside, std::uint32_t self)
		: session_(session), state_(state), outside_(outside), self_(self) {}

	std::optional<Value> get(std::string_view name) const override { return read(state_, outside_, name); }

	static std::optional<Value> read(const SessionState &state, const Outside &outside, std::string_view name) {
		constexpr std::string_view kPlaying = "system_IsPlaying_";
		if (name.starts_with(kPlaying)) {
			const std::uint32_t hash = movieHash(name.substr(kPlaying.size()));
			return Value{std::ranges::any_of(state.open, [&](const OpenMovie &one) { return one.hash == hash && !one.closing; }) ? 1.0 : 0.0};
		}
		if (name.starts_with("popup_")) {
			const auto found = state.popup.find(name);
			return found == state.popup.end() ? Value{std::string{}} : found->second;
		}
		return outside.get(name);
	}

	bool set(std::string_view name, const Value &value) override {
		if (name.starts_with("popup_")) {
			if (state_.popup.size() < kMostVariables || state_.popup.contains(name)) {
				state_.popup.insert_or_assign(std::string(name), value);
			}
			return true;
		}
		return outside_.set(name, value);
	}

	void call(std::string_view command, std::string_view argument) override {
		std::string_view rest = argument;
		if (command == "system_Play") {
			play(argument, false);
		} else if (command == "system_SwitchMovie") {
			play(argument, false);
			close(self_);
		} else if (command == "system_PlayAsPopup") {
			for (OpenMovie &one : state_.open) {
				one.paused = true;
			}
			play(argument, true);
		} else if (command == "system_Stop") {
			close(movieHash(argument));
		} else if (command == "system_RemoveSelf") {
			close(self_);
			if (argument == "UnPauseAll") {
				for (OpenMovie &one : state_.open) {
					one.paused = false;
				}
			}
		} else if (command == "system_Pause" || command == "system_UnPause") {
			if (OpenMovie *one = open(movieHash(argument))) {
				one->paused = command == "system_Pause";
			}
		} else if (command == "system_SetHidden") {
			const std::string_view name = firstWord(rest);
			if (OpenMovie *one = open(movieHash(name))) {
				one->hidden = firstWord(rest) == "true";
			}
		} else if (command == "system_SetLazyEvaluate" || command == "system_SetActiveEvaluate") {
			// How often texts are looked at. Here it is always when they are drawn.
		} else if (command == "system_ScrollTextStart") {
			start(argument);
		} else if (command == "system_ScrollTextStop") {
			// It stays as it is.
		} else if (command == "system_ScrollTextUp" || command == "system_ScrollTextDown") {
			scroll(command == "system_ScrollTextDown");
		} else if (command == "system_PopupInit") {
			const std::string_view kind = firstWord(rest);
			ask(same(kind, "YESNO") ? 2 : 1, firstWord(rest));
		} else if (command == "popup_Close") {
			const auto chosen = state_.popup.find("popup_Selection");
			const Value button = chosen == state_.popup.end() ? Value{0.0} : chosen->second;
			state_.popup.insert_or_assign("popup_LastButton", button);
			close(self_);
		} else {
			outside_.call(command, argument);
		}
	}

private:
	OpenMovie *open(std::uint32_t hash) {
		const auto found = std::ranges::find_if(state_.open, [&](const OpenMovie &one) { return one.hash == hash && !one.closing; });
		return found == state_.open.end() ? nullptr : &*found;
	}

	void play(std::string_view name, bool popup) {
		const std::uint32_t hash = movieHash(name);
		if (OpenMovie *one = open(hash)) {
			one->paused = false;
			return;
		}
		if (session_.find(hash) == nullptr || state_.open.size() >= kMostOpen) {
			outside_.call("missing_movie", name);
			return;
		}
		OpenMovie made;
		made.hash = hash;
		made.popup = popup;
		state_.open.push_back(std::move(made));
	}

	// "NAME(variable) LINES(13)". Anything else is no window.
	static std::optional<Player::Window> windowOf(std::string_view text) {
		Player::Window out;
		std::size_t lines = 0;
		for (std::string_view word = firstWord(text); !word.empty(); word = firstWord(text)) {
			const std::size_t open = word.find('(');
			if (open == std::string_view::npos || !word.ends_with(')')) {
				return std::nullopt;
			}
			const std::string_view inside = word.substr(open + 1, word.size() - open - 2);
			if (word.starts_with("NAME(")) {
				out.variable = inside;
			} else if (word.starts_with("LINES(")) {
				const auto [end, error] = std::from_chars(inside.data(), inside.data() + inside.size(), lines);
				lines = error == std::errc{} && end == inside.data() + inside.size() ? lines : 0;
			}
		}
		out.lines.count = std::min(lines, kMostLines);
		return out.variable.empty() || out.variable.size() > kLongestText || lines == 0 ? std::nullopt : std::optional(std::move(out));
	}

	void start(std::string_view argument) {
		auto window = windowOf(argument);
		OpenMovie *self = open(self_);
		if (self == nullptr || !window) {
			outside_.call("system_ScrollTextStart", argument);
			return;
		}
		// Started again, it stays where it is until it is scrolled.
		if (self->window && self->window->variable == window->variable) {
			window->lines.first = self->window->lines.first;
		}
		self->window = std::move(window);
	}

	void scroll(bool down) {
		OpenMovie *self = open(self_);
		if (self == nullptr || !self->window) {
			return;
		}
		Lines &lines = self->window->lines;
		// The first time it only goes to the top.
		if (std::exchange(self->window->fresh, false)) {
			lines.first = 0;
			return;
		}
		if (!down) {
			lines.first -= lines.first > 0;
			return;
		}
		const Movie *movie = session_.find(self_);
		const auto text = get(self->window->variable);
		const auto all = movie != nullptr && text ? Player(session_.library_, *movie, session_.texts_).linesOf(self->window->variable, toText(*text)) : std::nullopt;
		lines.first += all && lines.first + lines.count < *all;
	}

	void close(std::uint32_t hash) {
		if (OpenMovie *one = open(hash)) {
			one->closing = true;
		}
	}

	void ask(int buttons, std::string_view first) {
		state_.popup.clear();
		const auto text = [&](std::uint32_t hash) {
			const auto found = session_.texts_ == nullptr ? std::nullopt : session_.texts_->find(hash);
			return std::string(found.value_or(std::string_view{}));
		};
		state_.popup["popup_NumButtons"] = static_cast<double>(buttons);
		state_.popup["popup_Button1Text"] = text(buttons == 2 ? kYes : kOk);
		state_.popup["popup_Button2Text"] = buttons == 2 ? text(kNo) : std::string{};
		state_.popup["popup_Selection"] = first.empty() ? Value{0.0} : Value{toNumber(std::string(first))};
		state_.popup["popup_LastButton"] = -1.0;
		close(kPopupMovie);
		if (session_.find(kPopupMovie) == nullptr || state_.open.size() >= kMostOpen) {
			outside_.call("missing_movie", "popup");
			return;
		}
		OpenMovie made;
		made.hash = kPopupMovie;
		made.popup = true;
		state_.open.push_back(std::move(made));
	}

	const Session &session_;
	SessionState &state_;
	Outside &outside_;
	std::uint32_t self_;
};

const Movie *Session::find(std::uint32_t hash) const {
	const auto found = std::ranges::find(library_.movies, hash, &Movie::hash);
	return found == library_.movies.end() ? nullptr : &*found;
}

bool Session::open(SessionState &state, std::string_view name) const { return open(state, movieHash(name)); }

void Session::close(SessionState &state, std::uint32_t hash) const {
	std::erase_if(state.open, [&](const OpenMovie &one) { return one.hash == hash; });
}

bool Session::askYesNo(SessionState &state, std::uint32_t text) const {
	if (find(kPopupMovie) == nullptr || state.open.size() >= kMostOpen) {
		return false;
	}
	const auto textOf = [&](std::uint32_t hash) { return std::string(texts_ == nullptr ? std::string_view{} : texts_->find(hash).value_or(std::string_view{})); };
	std::erase_if(state.open, [](const OpenMovie &one) { return one.hash == kPopupMovie; });
	state.popup = {{"popup_NumButtons", 2.0}, {"popup_Button1Text", textOf(kYes)}, {"popup_Button2Text", textOf(kNo)}, {"popup_Selection", 1.0}, {"popup_LastButton", -1.0},
				   {"popup_DisplayText", textOf(text)}};
	OpenMovie made;
	made.hash = kPopupMovie;
	made.popup = true;
	state.open.push_back(std::move(made));
	return true;
}

std::optional<bool> Session::answered(const SessionState &state) {
	if (std::ranges::any_of(state.open, [](const OpenMovie &one) { return one.hash == kPopupMovie; })) {
		return std::nullopt;
	}
	const auto last = state.popup.find("popup_LastButton");
	if (last == state.popup.end() || toNumber(last->second) < 0) {
		return std::nullopt;
	}
	return toNumber(last->second) == 0;
}

bool Session::open(SessionState &state, std::uint32_t hash) const {
	if (find(hash) == nullptr || state.open.size() >= kMostOpen) {
		return false;
	}
	if (!std::ranges::contains(state.open, hash, &OpenMovie::hash)) {
		OpenMovie made;
		made.hash = hash;
		state.open.push_back(std::move(made));
	}
	return true;
}

std::expected<std::vector<Draw>, Error> Session::step(SessionState &state, std::uint32_t pressed, Outside &outside) const {
	std::vector<Draw> out;
	std::optional<std::uint32_t> only;
	for (const OpenMovie &one : state.open) {
		if (one.popup) {
			only = one.hash;
		}
	}
	// A movie may close itself or others, which are gone in the next frame, and open more, which have their first one then.
	const std::size_t count = state.open.size();
	for (std::size_t i = 0; i < count; ++i) {
		const std::uint32_t hash = state.open[i].hash;
		const Movie *movie = find(hash);
		if (movie == nullptr) {
			continue;
		}
		const Player player(library_, *movie, texts_);
		SessionHost host(*this, state, outside, hash);
		if (!state.open[i].paused) {
			player.advance(state.open[i].state);
		}
		if (!state.open[i].hidden) {
			auto drawn = player.draw(state.open[i].state, host, state.open[i].window ? &*state.open[i].window : nullptr);
			if (!drawn) {
				return drawn;
			}
			std::ranges::move(*drawn, std::back_inserter(out));
		}
		if (state.open[i].paused) {
			continue;
		}
		// Apart, as the list may grow meanwhile.
		PlayerState playing = std::move(state.open[i].state);
		player.act(playing, only && *only != hash ? 0 : pressed, host);
		state.open[i].state = std::move(playing);
	}
	std::erase_if(state.open, [](const OpenMovie &one) { return one.closing; });
	return out;
}

namespace {

void put(std::vector<std::byte> &out, std::uint64_t value, std::size_t size) {
	for (std::size_t i = 0; i < size; ++i) {
		out.push_back(static_cast<std::byte>(value >> (8 * i)));
	}
}

void put(std::vector<std::byte> &out, std::string_view text) {
	put(out, text.size(), 4);
	for (const char c : text) {
		out.push_back(static_cast<std::byte>(c));
	}
}

class Bytes {
public:
	explicit Bytes(std::span<const std::byte> bytes) : bytes_(bytes) {}
	std::uint64_t number(std::size_t size) {
		std::uint64_t value = 0;
		const auto part = take(size);
		for (std::size_t i = 0; i < part.size(); ++i) {
			value |= std::to_integer<std::uint64_t>(part[i]) << (8 * i);
		}
		return value;
	}
	bool flag() {
		const std::uint64_t value = number(1);
		good = good && value <= 1;
		return value == 1;
	}
	std::string text() {
		const std::uint64_t size = number(4);
		good = good && size <= kLongestText;
		std::string out;
		for (const std::byte b : take(good ? size : 0)) {
			out.push_back(static_cast<char>(b));
		}
		return out;
	}
	std::span<const std::byte> take(std::uint64_t size) {
		if (!good || size > bytes_.size()) {
			good = false;
			return {};
		}
		const auto out = bytes_.first(size);
		bytes_ = bytes_.subspan(size);
		return out;
	}
	bool atEnd() const { return bytes_.empty(); }
	bool good = true;

private:
	std::span<const std::byte> bytes_;
};

}  // namespace

std::vector<std::byte> Session::save(const SessionState &state) const {
	std::vector<std::byte> out;
	put(out, kMagic, 4);
	put(out, kVersion, 4);
	put(out, state.open.size(), 4);
	for (const OpenMovie &one : state.open) {
		put(out, one.hash, 4);
		for (const bool value : {one.paused, one.hidden, one.popup}) {
			put(out, value ? 1 : 0, 1);
		}
		const Movie *movie = find(one.hash);
		const auto bytes = movie == nullptr ? std::vector<std::byte>{} : Player(library_, *movie, texts_).save(one.state);
		put(out, bytes.size(), 4);
		out.insert(out.end(), bytes.begin(), bytes.end());
		put(out, one.window ? 1 : 0, 1);
		if (one.window) {
			put(out, one.window->variable);
			put(out, one.window->lines.first, 4);
			put(out, one.window->lines.count, 4);
			put(out, one.window->fresh ? 1 : 0, 1);
		}
	}
	put(out, state.popup.size(), 4);
	for (const auto &[name, value] : state.popup) {
		put(out, name);
		const auto *number = std::get_if<double>(&value);
		put(out, number != nullptr ? 1 : 0, 1);
		if (number != nullptr) {
			put(out, std::bit_cast<std::uint64_t>(*number), 8);
		} else {
			put(out, std::get<std::string>(value));
		}
	}
	return out;
}

std::expected<SessionState, std::string> Session::load(std::span<const std::byte> bytes) const {
	Bytes in(bytes);
	if (in.number(4) != kMagic) {
		return std::unexpected("not saved menus");
	}
	if (const std::uint64_t version = in.number(4); version != kVersion) {
		return std::unexpected("saved by version " + std::to_string(version) + ", this is " + std::to_string(kVersion));
	}
	SessionState state;
	const std::uint64_t count = in.number(4);
	in.good = in.good && count <= kMostOpen;
	for (std::uint64_t i = 0; in.good && i < count; ++i) {
		OpenMovie one;
		one.hash = static_cast<std::uint32_t>(in.number(4));
		one.paused = in.flag();
		one.hidden = in.flag();
		one.popup = in.flag();
		const auto part = in.take(in.number(4));
		const Movie *movie = find(one.hash);
		if (!in.good || movie == nullptr || std::ranges::contains(state.open, one.hash, &OpenMovie::hash)) {
			return std::unexpected("damaged");
		}
		auto playing = Player(library_, *movie, texts_).load(part);
		if (!playing) {
			return std::unexpected(playing.error());
		}
		one.state = std::move(*playing);
		if (in.flag()) {
			Player::Window window;
			window.variable = in.text();
			window.lines.first = in.number(4);
			window.lines.count = in.number(4);
			window.fresh = in.flag();
			in.good = in.good && !window.variable.empty() && window.lines.count > 0 && window.lines.count <= kMostLines;
			one.window = std::move(window);
		}
		state.open.push_back(std::move(one));
	}
	const std::uint64_t variables = in.number(4);
	in.good = in.good && variables <= kMostVariables;
	for (std::uint64_t i = 0; in.good && i < variables; ++i) {
		std::string name = in.text();
		Value value;
		if (in.flag()) {
			const double number = std::bit_cast<double>(in.number(8));
			in.good = in.good && std::isfinite(number);
			value = number;
		} else {
			value = in.text();
		}
		in.good = in.good && (state.popup.empty() || state.popup.rbegin()->first < name);
		state.popup.insert_or_assign(std::move(name), std::move(value));
	}
	if (!in.good || !in.atEnd()) {
		return std::unexpected("damaged");
	}
	return state;
}

}  // namespace socom::ui
