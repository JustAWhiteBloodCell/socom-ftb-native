#include "hud/hud.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <iterator>

#include "formats/names.h"

namespace socom::hud {

namespace {

// Of pages, and of the other views of playing, from the lowest.
const std::array<std::vector<std::string_view>, 7> kMovies{{{"weaponinfobox", "actions", "spinfobox"}, {"tacmap"}, {"pausemenu"}, {"weaponinfobox", "spinfobox", "tcm"}, {"weaponinfobox", "spinfobox", "weaponselection"}, {"scopes"}, {"scopes", "weaponinfobox"}}};
// Of the map: pixels a second with the stick, and pixels for a unit more or less a second.
constexpr float kPictured = 6.25f;  // seconds after the wheel, by what was seen within 0.5
constexpr float kPan = 183, kZoom = 0.1f;
constexpr float kClick = 0.25f;  // of a second, for each click of a wheel; ours
// What movies are told that something is new, by what it is.
// Units of the reticle for a degree. Frames a second.
constexpr float kWider = 2, kRate = 60;
// Of the teammate's sign: from distances on the ground to units of the dial, and how near and far it is at most.
constexpr float kScale = 23.f / 300, kNearest = 30, kFarthest = 300;
constexpr int kUpOrder = 1, kDownOrder = 2, kRightOrder = 4, kFirstOrder = 5, kFirstRight = 13, kLastRight = 20;  // docs/re/ui-hud.md
// That the map and the team menu are to close. Ours: they do within this many frames.
constexpr int kCloseMap = 300, kCloseTeam = 304, kLongestClose = 60;
enum Event { kActions = 39, kPosture = 41, kAmmunition = 43, kSight = 49, kList = 50, kHidden = 100, kFireMode = 101, kHealth = 120 };

// Which gauge of the movie has a mark for so many times. docs/re/ui-hud.md
int gaugeOf(float times) {
	constexpr std::array<float, 5> kGauges{1.5f, 3, 4, 6, 8};
	const auto found = std::ranges::find(kGauges, times);
	return found == kGauges.end() ? 1 : static_cast<int>(found - kGauges.begin());
}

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
		if (name == "armory_maTotal1") {
			return number(f.allStrikes);
		}
		if (name == "armory_maTotal2") {
			return number(f.allDrops);
		}
		// Its code sets it when the bar is full, which is never seen, as one is called then.
		if (name == "valve_asCooldown") {
			return number(f.calling < 0 ? 1 : 0);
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
		if (name.starts_with("hudWeaponSel_")) {
			return wheel(name.substr(13));
		}
		if (name.starts_with("hudScopes_")) {
			return scopes(name.substr(10));
		}
		if (name.starts_with("hudTcm_")) {
			return team(name.substr(7));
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

	void call(std::string_view command, std::string_view argument) override {
		if (command == "hudTcm_TcmCommandSelected") {
			// Numbers of its left list come after its middle and its four sides.
			const int number = static_cast<int>(std::clamp(ui::toNumber(ui::Value(std::string(argument))), 0.0, 100.0)), which = number - kFirstOrder, all = static_cast<int>(state_.facts.orders.size());
			const bool side = number == kUpOrder || number == kDownOrder;
			state_.closing = std::max(state_.closing, 1);
			const int right = number - kFirstRight;
			const bool carried = !state_.facts.plants && number >= kFirstRight && number <= kLastRight && right < static_cast<int>(state_.facts.carried.size());
			state_.ordered = side ? all + number - kUpOrder : number == kRightOrder && state_.facts.plants ? all + 2 : carried ? all + 3 + right : which >= 0 && which < all ? which : -1;
		}
		constexpr std::size_t kMostHeard = 16;
		if (command == "sound_Play" && state_.heard.size() < kMostHeard) {
			state_.heard.push_back(formats::nameHash(argument));
		}
		if (command == "hudTcm_TcmClosed" || (command == "system_RemoveSelf" && state_.page != Page::Playing)) {
			state_.closed = true;
		}
		if (command == "PauseMenu_ExecuteSelection") {
			state_.chosen = state_.choice;
		}
		if (command == "system_NextEvent" && !self_.events.empty()) {
			self_.events.erase(self_.events.begin());
		}
	}

private:
	// Which is which was read from where the movie puts them. docs/re/ui-hud.md
	std::optional<ui::Value> wheel(std::string_view what) const {
		const Facts &f = state_.facts;
		constexpr std::array<std::array<std::string_view, 2>, 6> kNames{{{"primaryWeaponName", "primAmmoCount"}, {"secondaryWeaponName", "secAmmoCount"}, {"equip2Name", "e2AmmoCount"}, {"equip3Name", "e3AmmoCount"}, {"equip1Name", "e1AmmoCount"}, {"digiCamName", ""}}};
		// Of these only cross is known.
		constexpr std::array<std::string_view, 6> kEnabled{"e0Enabled", "e4Enabled", "e3Enabled", "e2Enabled", "e1Enabled", "e5Enabled"};
		for (std::size_t i = 0; i < kNames.size(); ++i) {
			if (what == kNames[i][0]) {
				return f.items[i].name;
			}
			if (what == kNames[i][1]) {
				return f.items[i].count;
			}
			if (what == kEnabled[i]) {
				return f.items[i].there ? 1.0 : 0.0;
			}
		}
		if (what == "primMode" || what == "secMode") {
			return static_cast<double>(f.items[what == "primMode" ? 0 : 1].mode);
		}
		return what == "current" ? static_cast<double>(f.inHands) : 0.0;
	}

	std::optional<ui::Value> scopes(std::string_view what) const {
		const Facts &f = state_.facts;
		if (what == "rangetext") {
			return f.range;
		}
		if (what == "zoomtext") {
			return std::format("x{:.1f}", f.zoom);
		}
		if (what == "asCurrentAmmo") {
			return static_cast<double>(f.strikes);
		}
		if (what == "binocgauge") {
			return static_cast<double>(std::clamp(f.calling, 0.0f, 1.0f));
		}
		if (what == "sdCurrentAmmo") {
			return static_cast<double>(f.drops);
		}
		if (what == "SDgauge") {
			return static_cast<double>(std::clamp(f.dropping, 0.0f, 1.0f));
		}
		const bool sight = f.view == View::Sight;
		if (what == "zoomtype") {
			return sight ? static_cast<double>(gaugeOf(f.zoom)) : 0.0;
		}
		// The binoculars are the first sort, and their zoom is not a gauge's.
		return what == "type" ? (sight ? 0.0 : 1.0) : what == "digicam" && f.photo ? 1.0 : 0.0;
	}

	std::optional<ui::Value> team(std::string_view what) const {
		const Facts &f = state_.facts;
		constexpr std::array<std::string_view, 4> kSides{"topString", "bottomString", "leftString", "rightString"};
		for (std::size_t i = 0; i < kSides.size(); ++i) {
			if (what == kSides[i]) {
				return f.sides[i];
			}
		}
		for (std::size_t i = 0; i < 4; ++i) {
			if (what == "leftSub" + std::to_string(i + 1) + "String") {
				return i < f.orders.size() && !f.plants ? f.orders[i] : std::string{};
			}
		}
		for (std::size_t i = 0; i < 8; ++i) {
			if (what == "rightSub" + std::to_string(i + 1) + "String") {
				return i < f.carried.size() && !f.plants ? f.carried[i] : std::string{};
			}
		}
		if (what == "RightMenuCount") {
			return f.plants ? 0.0 : static_cast<double>(f.carried.size());
		}
		if (what == "LeftMenuCount") {
			return f.plants ? 0.0 : static_cast<double>(f.orders.size());
		}
		if (what.ends_with("String") || what.ends_with("StringMP")) {
			return std::string{};
		}
		if (what == "enableSubmenu") {
			return f.plants ? 0.0 : 1.0;
		}
		// Its middle, which leaves it, and the right.
		if (f.plants) {
			return what == "0Enabled" || what == "4Enabled" ? 1.0 : 0.0;
		}
		// Its middle, up, down, the side with the orders, and the right where there is something to throw.
		return what == "0Enabled" || what == "1Enabled" || what == "2Enabled" || what == "3Enabled" || (what == "4Enabled" && !f.carried.empty()) ? 1.0 : 0.0;
	}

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
	if (a.zoom != b.zoom || a.strikes != b.strikes || a.calling != b.calling || a.drops != b.drops || a.dropping != b.dropping) {
		out.push_back(kSight);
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

const std::vector<ui::Player> &Hud::players(Page page, View view) const {
	const std::size_t other = page != Page::Playing || view == View::Usual ? 0 : view == View::Wheel ? 4 : view == View::Scopes ? 5 : 6;
	return players_[other != 0 ? other : static_cast<std::size_t>(page)];
}

void Hud::show(State &state, Page page, const Facts &facts) {
	state.page = page;
	state.movies.clear();
	state.map = {facts.at, MapView{}.scale};
	state.selected = -1;
	state.choice = 0;
	state.chosen.reset();
	state.ordered.reset();
	state.closed = false;
	state.closing = 0;
}

void Hud::close(State &state) {
	if (state.page == Page::Playing || state.closing > 0) {
		return;
	}
	state.closing = 1;
	if (state.page == Page::Pause) {
		// Is gone at once, though its movie has an end.
		state.closed = true;
		return;
	}
	for (State::Movie &movie : state.movies) {
		movie.events.insert(state.page == Page::Map ? kCloseMap : kCloseTeam);
	}
}

std::expected<std::vector<ui::Draw>, ui::Error> Hud::step(State &state, const Facts &facts, const Buttons &asked) const {
	const Buttons buttons = state.closing > 0 ? Buttons{} : asked;
	if (state.closing > 0 && ++state.closing > kLongestClose) {
		state.closed = true;
	}
	if (state.page == Page::Playing && facts.view != state.facts.view) {
		state.movies.clear();
	}
	const std::vector<ui::Player> &players = this->players(state.page, facts.view);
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
	state.pictured = facts.view == View::Wheel ? kPictured : std::max(state.pictured - 1 / kRate, 0.0f);
	if (state.page == Page::Map) {
		MapView &map = state.map;
		map.scale = std::clamp(map.scale + (static_cast<float>(buttons.zoomIn) - static_cast<float>(buttons.zoomOut)) * kZoom / kRate + buttons.wheel * kZoom * kClick, kSmallest, kLargest);
		map.centre[0] += (buttons.right * kPan / kRate - buttons.dragged[0]) / map.scale;
		map.centre[1] += (buttons.down * kPan / kRate - buttons.dragged[1]) / map.scale;
		if ((buttons.pressed & ui::kSquare) != 0) {
			map.centre = facts.at;
		}
		const auto go = [&] {
			if (state.selected >= 0 && static_cast<std::size_t>(state.selected) < facts.objectives.size()) {
				map.centre = facts.objectives[static_cast<std::size_t>(state.selected)].at.value_or(map.centre);
			}
		};
		if ((buttons.pressed & ui::kCircle) != 0) {
			go();
		}
		const int count = static_cast<int>(facts.objectives.size()), by = ((buttons.pressed & ui::kDown) != 0 ? 1 : 0) - ((buttons.pressed & ui::kUp) != 0 ? 1 : 0);
		if (by != 0 && count > 0) {
			state.selected = state.selected < 0 ? 0 : (state.selected + by + count) % count;
			go();
			for (State::Movie &movie : state.movies) {
				movie.events.insert(kList);
			}
		}
	}
	state.spread = kRest + kWider * std::max(facts.opened, 0.f);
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
		players[i].act(movie.state, (state.page == Page::Pause || state.page == Page::Team ? buttons.pressed : 0) | (movie.events.empty() ? 0 : static_cast<std::uint32_t>(ui::kEvent)), host);
		// What it does not listen to.
		movie.events.clear();
	}
	return out;
}

std::vector<Hud::Picture> Hud::pictures(const State &state) {
	// In the order of the items: the weapons, cross, circle, square and triangle.
	static constexpr std::array<Picture, 6> kOnWheel{{{0, {-11.75f, 2.75f, -35}, 0.68f}, {1, {10.5f, 2.75f, -35}, 0.68f}, {2, {0, -6.3f, -35}, 1}, {3, {11.5f, -2.75f, -35}, 1}, {4, {-11.5f, -2.75f, -35}, 1}, {5, {0, 6.5f, -35}, 1}}};
	static constexpr std::array<float, 3> kInHands{-20, -8.75f, -39};
	std::vector<Picture> out;
	if (state.page != Page::Playing) {
		return out;
	}
	for (const Picture &one : kOnWheel) {
		if (state.facts.view == View::Wheel && state.facts.items[one.item].there) {
			out.push_back(one);
		}
	}
	const auto held = static_cast<std::size_t>(std::max(state.facts.inHands, 0));
	if ((state.facts.view == View::Wheel || (state.facts.view == View::Usual && state.pictured > 0)) && held < state.facts.items.size() && state.facts.items[held].there) {
		out.push_back({held, kInHands, 1});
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
	// The scope has its own reticle, and covers the rest.
	if (state.page == Page::Pause || (state.page == Page::Playing && f.view == View::Sight)) {
		return {};
	}
	const float s = state.spread;
	const auto alpha = static_cast<std::uint8_t>(std::clamp((kClear + kClearer * (s - kRest)) * 255, 0.f, 255.f));
	const std::array<std::uint8_t, 4> ticks{static_cast<std::uint8_t>(f.over == Over::Other ? 0x18 : 0xE0), static_cast<std::uint8_t>(f.over == Over::Enemy ? 0x18 : 0xE0), static_cast<std::uint8_t>(f.over == Over::Nobody ? 0xE0 : 0x18), alpha};
	std::vector<Piece> out{{What::View, {}, {}, 0, {}}, {What::Dial, {}, {}, kPi - f.yaw, {}}, {What::Player, {}, {}, 0, {}}};
	if (f.toMate) {
		out.push_back({What::Mate, blip(*f.toMate, f.yaw), {}, 0, kBlue});
	}
	// What launches rockets has a reticle of its own, docs/re/ui-hud.md. Claymores, in the same square slot, do not.
	constexpr float kLarger = 5;
	if (f.launching) {
		out.push_back({What::Launcher, {}, {}, 0, std::array<std::uint8_t, 4>{0xE0, 0xE0, 0xE0, 255}, kLarger});
		return out;
	}
	// docs/re/weapons.md: a Claymore in the hands has none.
	if (!f.aimed) {
		return out;
	}
	out.push_back({What::Dot, {}, {}, 0, {}});
	out.push_back({What::Up, {0, s}, {}, 0, ticks});
	out.push_back({What::Down, {0, -s}, {}, 0, ticks});
	out.push_back({What::Left, {-s, 0}, {}, 0, ticks});
	out.push_back({What::Right, {s, 0}, {}, 0, ticks});
	return out;
}

std::array<float, 2> dialPlace(const std::array<float, 2> &to, float yaw) { return blip(to, yaw); }

}  // namespace socom::hud
