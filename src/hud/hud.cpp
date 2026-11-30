#include "hud/hud.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "formats/names.h"

namespace socom::hud {

namespace {

const std::array<std::vector<std::string_view>, 3> kMovies{{{"weaponinfobox", "actions", "spinfobox"}, {"tacmap"}, {"pausemenu"}}};  // of pages, from the lowest
// Of the map: pixels a second with the stick, and pixels for a unit more or less a second.
constexpr float kPan = 183, kZoom = 0.1f;
// What movies are told that something is new, by what it is.
// Of the reticle: units a second, frames a second, and for how many frames it waits before it closes.
constexpr float kTogether = 18, kRate = 60;
constexpr int kHold = 10;
// How fast it opens, and how far, by the player's posture.
struct Opening {
	float speed, most;
};
constexpr std::array<Opening, 3> kOpenings{{{18, kWidest}, {19, 13.75f}, {31, 11}}};
// Of the teammate's sign: from distances on the ground to units of the dial, and how near and far it is at most.
constexpr float kScale = 23.f / 300, kNearest = 30, kFarthest = 300;
enum Event { kActions = 39, kPosture = 41, kAmmunition = 43, kList = 50, kHidden = 100, kFireMode = 101, kHealth = 120 };

class Host final : public ui::Host {
public:
	Host(State &state, State::Movie &self) : state_(state), self_(self) {}

	std::optional<ui::Value> get(std::string_view name) const override {
		const Facts &f = state_.facts;
		const auto number = [](double value) { return std::optional<ui::Value>(value); };
		const auto text = [](const std::string &value) { return std::optional<ui::Value>(value); };
		if (name == "system_CurrentEvent") {
			return number(self_.events.empty() ? 0 : *self_.events.begin());
		}
		for (const auto &[who, at] : {std::pair{&f.player, '1'}, std::pair{&f.mate, '2'}}) {
			if (!name.starts_with("hudSpinfobox_") || name.back() != at) {
				continue;
			}
			const std::string_view what = name.substr(13, name.size() - 14);
			if (what == "name") {
				return text(who->name);
			}
			if (what == "health") {
				return number(static_cast<double>(std::clamp(who->health, 0.f, 1.f)));
			}
			if (what == "stance" || what == "aistate") {
				return number(who->posture);
			}
			if (what == "concealment") {
				return number(static_cast<double>(who->hidden));
			}
		}
		if (name == "hudTacmap_titleText") {
			return text(f.mission);
		}
		if (name == "hudTacmap_objDescription") {
			const auto at = static_cast<std::size_t>(std::max(state_.selected, 0));
			return text(at < f.objectives.size() ? f.objectives[at].description : std::string{});
		}
		if (name.starts_with("PauseMenu_")) {
			const std::string_view what = name.substr(10);
			if (what == "Count") {
				return number(static_cast<double>(f.choices.size()));
			}
			if (what == "DisplayableSelection") {
				return number(state_.choice + 1);
			}
			// The movie gives them back to move.
			if (what == "PreviousSelection" || what == "NextSelection") {
				return number(what == "NextSelection" ? 1 : -1);
			}
			for (std::size_t i = 0; i < f.choices.size(); ++i) {
				if (what == "Item_" + std::to_string(i + 1)) {
					return text(f.choices[i]);
				}
			}
			return text({});
		}
		if (name == "hudWeaponInfobox_ammocount") {
			return text(f.ammunition);
		}
		if (name == "hudWeaponInfobox_firemode") {
			return number(f.fireMode);
		}
		for (std::size_t i = 0; i < f.actions.size(); ++i) {
			const std::string at = std::to_string(i + 1);
			if (name == "hudAction_desc" + at) {
				return text(f.actions[i]);
			}
			if (name == "hudAction_actionBack" + at) {
				return number(f.actions[i].empty() ? 0 : 1);
			}
		}
		if (name.starts_with("valve_")) {
			const auto found = state_.variables.find(name);
			return found == state_.variables.end() ? number(0) : found->second;
		}
		// Others are 0: nobody is being revived, and nothing is to be photographed.
		return name.starts_with("hud") || name.starts_with("system_") ? number(0) : std::nullopt;
	}

	bool set(std::string_view name, const ui::Value &value) override {
		if (name.starts_with("valve_")) {
			state_.variables.insert_or_assign(std::string(name), value);
			return true;
		}
		if (name == "hudPausemenu_move") {
			state_.choice = std::clamp(state_.choice + static_cast<int>(std::clamp(ui::toNumber(value), -1.0, 1.0)), 0, std::max(static_cast<int>(state_.facts.choices.size()) - 1, 0));
			return true;
		}
		return name.starts_with("hud") || name.starts_with("system_") || name.starts_with("PauseMenu_");
	}

	void call(std::string_view command, std::string_view) override {
		if (command == "PauseMenu_ExecuteSelection") {
			state_.chosen = state_.choice;
		}
		if (command == "system_NextEvent" && !self_.events.empty()) {
			self_.events.erase(self_.events.begin());
		}
	}

private:
	State &state_;
	State::Movie &self_;
};

std::array<float, 2> blip(const std::array<float, 2> &to, float yaw) {
	const float distance = std::clamp(std::hypot(to[0], to[1]), kNearest, kFarthest) * kScale, angle = yaw - std::atan2(to[0], to[1]);
	return {distance * std::sin(angle), distance * std::cos(angle)};
}

std::vector<int> changes(const Facts &a, const Facts &b) {
	std::vector<int> out;
	const auto either = [&](auto what) { return a.player.*what != b.player.*what || a.mate.*what != b.mate.*what; };
	if (a.actions != b.actions) {
		out.push_back(kActions);
	}
	if (either(&Who::posture)) {
		out.push_back(kPosture);
	}
	if (a.ammunition != b.ammunition) {
		out.push_back(kAmmunition);
	}
	if (either(&Who::hidden)) {
		out.push_back(kHidden);
	}
	if (a.fireMode != b.fireMode) {
		out.push_back(kFireMode);
	}
	if (either(&Who::health)) {
		out.push_back(kHealth);
	}
	return out;
}

}  // namespace

std::expected<Hud, ui::Error> Hud::make(const formats::MovieLibrary &library, const formats::Texts *texts) {
	Hud out;
	for (std::size_t page = 0; page < kMovies.size(); ++page) {
		for (const std::string_view name : kMovies[page]) {
			const auto movie = std::ranges::find(library.movies, formats::nameHash(std::string(name) + ".swf"), &formats::Movie::hash);
			if (movie == library.movies.end()) {
				return std::unexpected(ui::Error{disc::ErrorCode::Unsupported, "no movie " + std::string(name) + " for the HUD"});
			}
			out.players_[page].emplace_back(library, *movie, texts);
		}
	}
	return out;
}

void Hud::show(State &state, Page page, const Facts &facts) {
	state.page = page;
	state.movies.clear();
	state.map = {facts.at, MapView{}.scale};
	state.selected = -1;
	state.choice = 0;
	state.chosen.reset();
}

std::expected<std::vector<ui::Draw>, ui::Error> Hud::step(State &state, const Facts &facts, const Buttons &buttons) const {
	const std::vector<ui::Player> &players = this->players(state.page);
	const bool first = state.movies.size() != players.size();
	if (first) {
		state.movies.assign(players.size(), {});
	} else {
		for (const int event : changes(state.facts, facts)) {
			for (State::Movie &movie : state.movies) {
				movie.events.insert(event);
			}
		}
	}
	state.facts = facts;
	if (state.page == Page::Map) {
		MapView &map = state.map;
		map.scale = std::clamp(map.scale + (static_cast<float>(buttons.zoomIn) - static_cast<float>(buttons.zoomOut)) * kZoom / kRate, kSmallest, kLargest);
		map.centre[0] += buttons.right * kPan / kRate / map.scale;
		map.centre[1] += buttons.down * kPan / kRate / map.scale;
		if ((buttons.pressed & ui::kSquare) != 0) {
			map.centre = facts.at;
		}
		const int count = static_cast<int>(facts.objectives.size()), by = ((buttons.pressed & ui::kDown) != 0 ? 1 : 0) - ((buttons.pressed & ui::kUp) != 0 ? 1 : 0);
		if (by != 0 && count > 0) {
			state.selected = state.selected < 0 ? 0 : (state.selected + by + count) % count;
			for (State::Movie &movie : state.movies) {
				movie.events.insert(kList);
			}
		}
	}
	if (facts.push > 0) {
		const Opening &opening = kOpenings[static_cast<std::size_t>(std::clamp(facts.player.posture, 0, 2))];
		state.spread = std::max(std::min(state.spread + opening.speed * std::min(facts.push, 1.f) / kRate, opening.most), state.spread - kTogether / kRate);
		state.still = 0;
	} else if (++state.still > kHold) {
		state.still = kHold + 1;
		state.spread = std::max(state.spread - kTogether / kRate, kRest);
	}
	std::vector<ui::Draw> out;
	for (std::size_t i = 0; i < players.size(); ++i) {
		State::Movie &movie = state.movies[i];
		Host host(state, movie);
		players[i].advance(movie.state);
		auto drawn = players[i].draw(movie.state, host);
		if (!drawn) {
			return drawn;
		}
		std::ranges::move(*drawn, std::back_inserter(out));
		players[i].act(movie.state, (state.page == Page::Pause ? buttons.pressed : 0) | (movie.events.empty() ? 0 : static_cast<std::uint32_t>(ui::kEvent)), host);
		// What it does not listen to.
		movie.events.clear();
	}
	return out;
}

std::vector<Hud::Piece> Hud::pieces(const State &state) {
	using What = Piece::What;
	constexpr float kPi = 3.14159265f;
	constexpr std::array<std::uint8_t, 4> kBlue{0x4C, 0x7F, 0xB4, 255};
	// The wider, the clearer.
	constexpr float kClear = 0.2f, kClearer = 0.069f;
	const Facts &f = state.facts;
	if (state.page == Page::Map) {
		const std::array<float, 2> self = onMap(state.map, f.at);
		std::vector<Piece> there{{What::MapView, {}, self, kPi + f.yaw, {}}};
		if (f.toMate) {
			there.push_back({What::MapMate, {}, onMap(state.map, {f.at[0] + (*f.toMate)[0], f.at[1] + (*f.toMate)[1]}), 0, kBlue});
		}
		there.push_back({What::MapPlayer, {}, self, 0, {}});
		std::erase_if(there, [](const Piece &piece) {
			const auto &p = *piece.at;
			return p[0] < kMapWindow[0] || p[1] < kMapWindow[1] || p[0] > kMapWindow[2] || p[1] > kMapWindow[3];
		});
		return there;
	}
	if (state.page == Page::Pause) {
		return {};
	}
	const float s = state.spread;
	const auto alpha = static_cast<std::uint8_t>(std::clamp((kClear + kClearer * (s - kRest)) * 255, 0.f, 255.f));
	const std::array<std::uint8_t, 4> gray{0xE0, 0xE0, 0xE0, alpha};
	std::vector<Piece> out{{What::View, {}, {}, 0, {}}, {What::Dial, {}, {}, kPi - f.yaw, {}}, {What::Player, {}, {}, 0, {}}};
	if (f.toMate) {
		out.push_back({What::Mate, blip(*f.toMate, f.yaw), {}, 0, kBlue});
	}
	out.push_back({What::Dot, {}, {}, 0, {}});
	out.push_back({What::Up, {0, s}, {}, 0, gray});
	out.push_back({What::Down, {0, -s}, {}, 0, gray});
	out.push_back({What::Left, {-s, 0}, {}, 0, gray});
	out.push_back({What::Right, {s, 0}, {}, 0, gray});
	return out;
}

}  // namespace socom::hud
