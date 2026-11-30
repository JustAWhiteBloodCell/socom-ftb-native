#include "hud/hud.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "formats/names.h"

namespace socom::hud {

namespace {

constexpr std::array<std::string_view, 3> kMovies{"weaponinfobox", "actions", "spinfobox"};  // from the lowest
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
enum Event { kActions = 39, kPosture = 41, kAmmunition = 43, kHidden = 100, kFireMode = 101, kHealth = 120 };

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
		return name.starts_with("hud") || name.starts_with("system_");
	}

	void call(std::string_view command, std::string_view) override {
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
	for (const std::string_view name : kMovies) {
		const auto movie = std::ranges::find(library.movies, formats::nameHash(std::string(name) + ".swf"), &formats::Movie::hash);
		if (movie == library.movies.end()) {
			return std::unexpected(ui::Error{disc::ErrorCode::Unsupported, "no movie " + std::string(name) + " for the HUD"});
		}
		out.players_.emplace_back(library, *movie, texts);
	}
	return out;
}

std::expected<std::vector<ui::Draw>, ui::Error> Hud::step(State &state, const Facts &facts) const {
	const bool first = state.movies.size() != players_.size();
	if (first) {
		state.movies.assign(players_.size(), {});
	} else {
		for (const int event : changes(state.facts, facts)) {
			for (State::Movie &movie : state.movies) {
				movie.events.insert(event);
			}
		}
	}
	state.facts = facts;
	if (facts.push > 0) {
		const Opening &opening = kOpenings[static_cast<std::size_t>(std::clamp(facts.player.posture, 0, 2))];
		state.spread = std::max(std::min(state.spread + opening.speed * std::min(facts.push, 1.f) / kRate, opening.most), state.spread - kTogether / kRate);
		state.still = 0;
	} else if (++state.still > kHold) {
		state.still = kHold + 1;
		state.spread = std::max(state.spread - kTogether / kRate, kRest);
	}
	std::vector<ui::Draw> out;
	for (std::size_t i = 0; i < players_.size(); ++i) {
		State::Movie &movie = state.movies[i];
		Host host(state, movie);
		players_[i].advance(movie.state);
		auto drawn = players_[i].draw(movie.state, host);
		if (!drawn) {
			return drawn;
		}
		std::ranges::move(*drawn, std::back_inserter(out));
		players_[i].act(movie.state, movie.events.empty() ? 0 : static_cast<std::uint32_t>(ui::kEvent), host);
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
	const float s = state.spread;
	const auto alpha = static_cast<std::uint8_t>(std::clamp((kClear + kClearer * (s - kRest)) * 255, 0.f, 255.f));
	const std::array<std::uint8_t, 4> gray{0xE0, 0xE0, 0xE0, alpha};
	std::vector<Piece> out{{What::View, {}, 0, {}}, {What::Dial, {}, kPi - f.yaw, {}}, {What::Player, {}, 0, {}}};
	if (f.toMate) {
		out.push_back({What::Mate, blip(*f.toMate, f.yaw), 0, kBlue});
	}
	out.push_back({What::Dot, {}, 0, {}});
	out.push_back({What::Up, {0, s}, 0, gray});
	out.push_back({What::Down, {0, -s}, 0, gray});
	out.push_back({What::Left, {-s, 0}, 0, gray});
	out.push_back({What::Right, {s, 0}, 0, gray});
	return out;
}

}  // namespace socom::hud
