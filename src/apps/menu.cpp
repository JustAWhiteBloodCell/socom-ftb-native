#include "menu.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>

namespace socom::apps {

namespace {

constexpr std::size_t kMostValues = 4096, kMostUndone = 512;

// Variables that are the program's begin with one of these and _, docs/re/ui-menus.md.
constexpr std::array<std::string_view, 20> kPrefixes{"valve", "uivar", "game", "system", "popup", "MissionInfo", "OpsMap", "armory", "PauseMenu", "IngameHelp",
	"network", "campaign", "skb", "customchar", "teamsummary", "ListMission", "crosstalk", "sound", "zanim", "SVO"};

constexpr std::array<std::pair<std::string_view, std::uint32_t>, 12> kButtons{{
	{"l", ui::kLeftShoulder}, {"r", ui::kRightShoulder}, {"triangle", ui::kTriangle}, {"circle", ui::kCircle}, {"cross", ui::kCross}, {"square", ui::kSquare},
	{"select", ui::kSelect}, {"start", ui::kStart}, {"up", ui::kUp}, {"right", ui::kRight}, {"down", ui::kDown}, {"left", ui::kLeft}}};

bool ours(std::string_view name) {
	const std::size_t end = name.find('_');
	return end != std::string_view::npos && std::ranges::contains(kPrefixes, name.substr(0, end));
}

}  // namespace

MenuProgram::MenuProgram() {
	// What a new profile has, read off the bars of the options: hundredths of their full width.
	values_ = {{"uivar_MUSIC_VOLUME", 85.0}, {"uivar_DIALOG_VOLUME", 100.0}, {"uivar_SOUND_VOLUME", 100.0}, {"uivar_STICK_SENSITIVITY", 64.0}, {"uivar_STICK_DEADZONE", 20.0},
			   {"game_time", 0.0}};
}

void MenuProgram::step() {
	++steps_;
	values_.insert_or_assign("game_time", std::round(steps_ * 1000.0 / 60) / 1000);
}

std::optional<ui::Value> MenuProgram::get(std::string_view name) const {
	if (!ours(name)) {
		return std::nullopt;
	}
	const auto found = values_.find(name);
	return found == values_.end() ? ui::Value{std::string{}} : found->second;
}

bool MenuProgram::set(std::string_view name, const ui::Value &value) {
	if (!ours(name)) {
		return false;
	}
	if (values_.size() < kMostValues || values_.contains(name)) {
		values_.insert_or_assign(std::string(name), value);
	}
	return true;
}

void MenuProgram::call(std::string_view command, std::string_view argument) {
	std::string what(command);
	if (!argument.empty()) {
		what += ' ';
		what += argument;
	}
	if (undone_.size() < kMostUndone || undone_.contains(what)) {
		++undone_[std::move(what)];
	}
}

std::optional<std::uint32_t> buttonNamed(std::string_view name) {
	const auto found = std::ranges::find(kButtons, name, &std::pair<std::string_view, std::uint32_t>::first);
	return found == kButtons.end() ? std::nullopt : std::optional(found->second);
}

std::optional<std::pair<std::uint32_t, std::uint32_t>> parsePress(std::string_view text) {
	std::uint32_t step = 0, buttons = 0;
	const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), step);
	std::string_view rest = text.substr(static_cast<std::size_t>(end - text.data()));
	if (error != std::errc{} || !rest.starts_with(':')) {
		return std::nullopt;
	}
	while (!rest.empty()) {
		rest.remove_prefix(1);
		const std::size_t length = std::min(rest.find('+'), rest.size());
		const auto button = buttonNamed(rest.substr(0, length));
		if (!button) {
			return std::nullopt;
		}
		buttons |= *button;
		rest.remove_prefix(length);
	}
	return std::pair{step, buttons};
}

}  // namespace socom::apps
