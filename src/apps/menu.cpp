#include "menu.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <span>

#include "armory.h"
#include "assets/library.h"
#include "formats/names.h"
#include "sim/people.h"
#include "sim/tally.h"

namespace socom::apps {

namespace {

constexpr std::size_t kMostValues = 4096, kMostUndone = 512, kMostSounds = 16;

// Of a mission made up at a place: what the game goes by is not known (ours).
std::uint64_t seedOf(std::uint32_t madeUp, std::uint32_t place) { return std::uint64_t{madeUp} << 32 | place; }

// Variables that are the program's begin with one of these and _, docs/re/ui-menus.md.
constexpr std::array<std::string_view, 20> kPrefixes{"valve", "uivar", "game", "system", "popup", "MissionInfo", "OpsMap", "armory", "PauseMenu", "IngameHelp",
	"network", "campaign", "skb", "customchar", "teamsummary", "ListMission", "crosstalk", "sound", "zanim", "SVO"};

constexpr std::array<std::pair<std::string_view, std::uint32_t>, 12> kButtons{{
	{"l", ui::kLeftShoulder}, {"r", ui::kRightShoulder}, {"triangle", ui::kTriangle}, {"circle", ui::kCircle}, {"cross", ui::kCross}, {"square", ui::kSquare},
	{"select", ui::kSelect}, {"start", ui::kStart}, {"up", ui::kUp}, {"right", ui::kRight}, {"down", ui::kDown}, {"left", ui::kLeft}}};

// What a new profile has, read off the bars of the options: hundredths of their full width.
constexpr std::array<std::pair<std::string_view, double>, 5> kOptions{
	{{"uivar_MUSIC_VOLUME", 85}, {"uivar_DIALOG_VOLUME", 100}, {"uivar_SOUND_VOLUME", 100}, {"uivar_STICK_SENSITIVITY", 64}, {"uivar_STICK_DEADZONE", 20}}};
constexpr std::string_view kVariable = "valve_";  // of scripts
// What an influence is called that is no more than this, and then one that is more.
constexpr std::array<std::pair<std::int32_t, std::uint32_t>, 4> kInfluences{{{-1, 0xA19ADA54}, {199, 0xEFD5D065}, {399, 0xC39CA2FE}, {599, 0xB2908CCA}}};
constexpr std::uint32_t kMostInfluential = 0x64A9E5B8;
// What the results say of the influence a mission earned: the word of the first limit it is under, docs/re/ui-missions.md.
constexpr std::array<std::pair<std::int32_t, std::uint32_t>, 6> kEarnedInfluences{
	{{-49, 0x4F0A371F}, {-20, 0x7638F626}, {0, 0x40D0E5B0}, {1, 0xB716FD38}, {21, 0x1E959D0D}, {51, 0xC1467DE9}}};
constexpr std::uint32_t kMostEarnedInfluence = 0x708248FB;

// Texts of the armory, and what its movie has them in.
constexpr std::uint32_t kLocked = 0x23094FAC;
constexpr std::array<std::pair<std::string_view, std::uint32_t>, 4> kArmoryTexts{
	{{"armory_lockedString", kLocked}, {"armory_requiredString", 0x736624D4}, {"armory_itemBuyPromptString", 0xD4BD1E86}, {"armory_itemInsufficientCEString", 0x3A436F31}}};

// Names of what scripts call, to tell what is not done.
constexpr std::string_view kProfileName = "uivar_PROFILENAMEVAR";
constexpr std::array<std::string_view, 9> kCalls{"PlayMPEG", "ForceKillLoadScreen", "StartLoadScreen", "WaitForLoadScreen", "ProfileHandler",
	"MemcardHandler", "StoreOptions", "FlashPopup", "KillPopUp"};

bool ours(std::string_view name) {
	const std::size_t end = name.find('_');
	return end != std::string_view::npos && std::ranges::contains(kPrefixes, name.substr(0, end));
}

}  // namespace

// What scripts ask of the program, docs/re/ui-scripts.md.
class MenuMachine final : public script::Machine {
public:
	MenuMachine(MenuProgram &program, const ui::Session &session, ui::SessionState &menus) : program_(program), session_(session), menus_(menus) {}

	Done run(script::State &, const formats::Script &script, const formats::Command &command) override {
		using formats::Op;
		const std::uint32_t first = command.operands.empty() ? 0 : command.operands[0];
		if (command.is(Op::FlashPlay)) {
			if (!session_.open(menus_, first)) {
				program_.call("missing_movie", hex(first));
			}
		} else if (command.is(Op::FlashStop)) {
			session_.close(menus_, first);
		} else if (command.is(Op::Region)) {
			region(script, command);
		} else if (command.is(Op::Program)) {
			return ask(script, command);
		} else if (command.number == kSound && (first & kBegins) != 0) {
			program_.hear(MenuProgram::Heard::What::Play, nameOf(script, command, 1));
		} else if (command.number != kText) {
			program_.call("script command " + hex(command.number), "");
		}
		return Done::Yes;
	}

	bool test(script::State &, const formats::Script &script, const formats::Command &command) override {
		program_.call("script test " + (command.is(formats::Op::Program) ? hex(nameOf(script, command, 0)) : "command " + hex(command.number)), "");
		return false;
	}

	std::optional<std::uint32_t> entered;

private:
	static constexpr std::uint16_t kSound = 0x21;
	static constexpr std::uint32_t kBegins = 0x80;  // of its flags
	static constexpr std::uint16_t kText = 0x7E;  // only has a text in it, which nothing on the screen shows

	static std::string hex(std::uint32_t value) {
		std::array<char, 8> digits{};
		for (std::size_t i = 0; i < 8; ++i) {
			digits[i] = "0123456789ABCDEF"[value >> (28 - 4 * i) & 0xF];
		}
		return {digits.data(), digits.size()};
	}

	static std::uint32_t nameOf(const formats::Script &script, const formats::Command &command, std::size_t operand) {
		const std::uint32_t number = operand < command.operands.size() ? command.operands[operand] : 0;
		return number != 0 && number < script.symbols.size() ? script.symbols[number] : 0;
	}

	// Sets how far a mission is, or a variable from that.
	void region(const formats::Script &script, const formats::Command &command) {
		if (command.operands.size() < 3) {
			program_.call("script command 0000005A", "");
			return;
		}
		const std::uint32_t mission = command.operands[0];
		if (command.operands[1] == 0xFFFFFFFF) {
			if (program_.regions_.size() < kMostValues || program_.regions_.contains(mission)) {
				program_.regions_[mission] = command.operands[2];
			}
		} else if (const std::uint32_t name = nameOf(script, command, 1)) {
			const auto found = program_.regions_.find(mission);
			program_.scripts_.set(name, found == program_.regions_.end() ? 0 : found->second);
		}
	}

	// A path that a command has in its operands, or nothing that could be one.
	static std::string pathIn(const formats::Command &command) {
		constexpr std::size_t kAt = 4 * 15 + 2, kMost = 64;
		std::string out;
		for (std::size_t at = kAt; at / 4 < command.operands.size() && out.size() < kMost; ++at) {
			const char c = static_cast<char>(command.operands[at / 4] >> (8 * (at % 4)) & 0xFF);
			if (c == 0) {
				return out.contains("..") ? std::string{} : out;
			}
			if ((c < 'a' || c > 'z') && (c < 'A' || c > 'Z') && (c < '0' || c > '9') && c != '_' && c != '/' && c != '.') {
				break;
			}
			out.push_back(c);
		}
		return {};
	}

	Done ask(const formats::Script &script, const formats::Command &command) {
		const std::uint32_t name = nameOf(script, command, 0);
		if (name == formats::nameHash("PlayMPEG") && program_.shows_) {
			if (program_.film_) {
				if (!program_.filmOver_) {
					return Done::NotYet;
				}
				program_.film_.reset();
				program_.filmOver_ = false;
				return Done::Yes;
			}
			if (std::string path = pathIn(command); !path.empty()) {
				program_.film_ = std::move(path);
				return Done::NotYet;
			}
			program_.call("script call PlayMPEG", "");
		} else if (name == formats::nameHash("SetMission")) {
			program_.mission_ = nameOf(script, command, 1);
		} else if (name == formats::nameHash("SwitchMenu")) {
			entered = program_.mission_;
		} else if (name == formats::nameHash("ClearUIVar") || name == formats::nameHash("CopyUIVar")) {
			program_.call("script call " + hex(name), hex(nameOf(script, command, 1)));
		} else if (name == formats::nameHash("MemcardHandler") && command.operands.size() > 4) {
			// To wait until it is done needs nothing.
			constexpr std::uint32_t kWait = 2, kDelete = 4, kSave = 5, kLoad = 6;
			const std::uint32_t what = command.operands[4];
			if (what == kDelete || what == kSave || what == kLoad) {
				program_.keep(what == kDelete ? MenuProgram::Keep::Delete : what == kSave ? MenuProgram::Keep::Save : MenuProgram::Keep::Load);
			} else if (what != kWait) {
				program_.call("script call MemcardHandler", std::to_string(what));
			}
		} else if (name == formats::nameHash("FadeAllSounds")) {
			program_.hear(MenuProgram::Heard::What::FadeAll);
		} else if (name == formats::nameHash("StopAllSounds")) {
			program_.hear(MenuProgram::Heard::What::StopAll);
		} else {
			const auto known = std::ranges::find(kCalls, name, [](std::string_view one) { return formats::nameHash(one); });
			program_.call(known == kCalls.end() ? "script call " + hex(name) : "script call " + std::string(*known), "");
		}
		return Done::Yes;
	}

	MenuProgram &program_;
	const ui::Session &session_;
	ui::SessionState &menus_;
};

MenuProgram::MenuProgram(Worlds worlds) : worlds_(worlds), world_(worlds.menus) {
	if (worlds_.variables != nullptr) {
		for (const assets::Variable &one : *worlds_.variables) {
			scripts_.set(one.name, one.value);
		}
	}
	// These menus are those of one player, out of a mission.
	values_ = {{"game_time", 0.0}, {"game_MemcardIsDone", 1.0}, {"armory_type", 1.0}, {"armory_type_sp_ui", 1.0}, {"armory_type_mp_ui", 2.0}, {"armory_type_sp_ingame", 3.0}, {"armory_type_mp_ingame", 4.0}};
	for (const auto &[name, value] : kOptions) {
		values_.insert_or_assign(std::string(name), value);
	}
	for (const auto &[name, text] : worlds_.texts != nullptr ? std::span(kArmoryTexts) : std::span<const std::pair<std::string_view, std::uint32_t>>{}) {
		values_.insert_or_assign(std::string(name), textOf(text));
	}
}

void MenuProgram::enter(const formats::Program *world, ui::SessionState &menus) {
	menus = {};
	film_.reset();
	filmOver_ = false;
	entry_.reset();
	scripts_.threads.clear();
	world_ = world;
	if (world_ != nullptr) {
		script::Runner(*world_).load(scripts_);
	}
}

void MenuProgram::step(const ui::Session &session, ui::SessionState &menus) {
	++steps_;
	if (std::exchange(refused_, false)) {
		finish(Over::Left, menus);
	}
	values_.insert_or_assign("game_time", std::round(steps_ * 1000.0 / 60) / 1000);
	if (world_ == nullptr) {
		return;
	}
	MenuMachine machine(*this, session, menus);
	script::Runner(*world_).step(scripts_, machine);
	if (!machine.entered) {
		return;
	}
	const std::uint32_t next = *machine.entered;
	if (next == formats::nameHash("ui_movie") && worlds_.films != nullptr) {
		enter(worlds_.films, menus);
	} else if (next == formats::nameHash("ui") || next == formats::nameHash("ui_flash")) {
		enter(worlds_.menus, menus);
	} else {
		call("script call SwitchMenu", "to a world that is not here");
	}
}

void MenuProgram::finish(Over how, ui::SessionState &menus, const std::optional<MissionResult> &back) {
	constexpr std::uint32_t kMostEquity = 0xFFFFFF;
	earned_.reset();
	influenced_.reset();
	if (how == Over::Won && back && !list_.open) {
		earned_ = std::min(back->equity, kMostEquity - equity_);
		equity_ += *earned_;
		influenced_ = std::clamp(back->influence, -Campaign::kMostInfluence, Campaign::kMostInfluence);
		setInfluence(influence_ + *influenced_);
	}
	if (how == Over::Won && back) {
		strikes_ = std::min(back->strikes, Campaign::kMostStrikes);
		drops_ = std::min(back->drops, Campaign::kMostDrops);
		// What the page of results shows: numbers, done of all, and grades as letters. docs/re/gameplay-stats.md
		const Statistics &of = back->statistics;
		const auto stat = [&](std::string_view name, std::string text) { values_.insert_or_assign("uivar_Stat" + std::string(name), std::move(text)); };
		for (std::size_t i = 0; i < Statistics::kCounts.size(); ++i) {
			stat(Statistics::kCounts[i], std::to_string(of.counts[i]));
		}
		stat(Statistics::kCrosstalk, std::to_string(of.crosstalk[0]) + '/' + std::to_string(of.crosstalk[1]));
		for (std::size_t i = 0; i < Statistics::kGrades.size(); ++i) {
			stat(Statistics::kGrades[i], std::string(1, sim::letterOf(of.grades[i])));
		}
	}

	const auto mission = map_.missions.find(chosen());
	const auto number = mission == map_.missions.end() ? map_.numbers.end() : map_.numbers.find(mission->second);
	const auto set = [&](std::string_view name, std::uint32_t value) { scripts_.set(formats::nameHash(name), value); };
	set("gv_MissionNum", number == map_.numbers.end() ? 0 : number->second);
	// Of the story, or not: what the game has for others is not known, only that they unlock nothing.
	set("gv_MissionType", dynamic_ ? 0 : 1);
	set("MissionRedeploy", list_.open ? 1 : 0);
	set("ui_mission_over", static_cast<std::uint32_t>(how));
	pictures_ = {};
	enter(worlds_.menus, menus);
}

Campaign MenuProgram::campaign() const {
	Campaign out;
	out.regions = regions_;
	out.equity = equity_;
	out.bought = bought_;
	out.strikes = strikes_;
	out.drops = drops_;
	out.influence = influence_;
	out.place = map_.now;
	if (const auto name = values_.find(kProfileName); name != values_.end()) {
		out.name = ui::toText(name->second).substr(0, Campaign::kLongestName);
	}
	for (const assets::Variable &one : worlds_.variables != nullptr ? std::span(*worlds_.variables) : std::span<const assets::Variable>{}) {
		if (one.kept) {
			out.variables[one.name] = scripts_.variable(one.name);
		}
	}
	for (const auto &[name, value] : kOptions) {
		const auto found = values_.find(name);
		const double now = found == values_.end() ? value : ui::toNumber(found->second);
		out.options[std::string(name)] = std::isfinite(now) ? now : value;
	}
	return out;
}

void MenuProgram::resume(const Campaign &campaign) {
	regions_ = campaign.regions;
	list_ = {};
	equity_ = campaign.equity;
	bought_ = campaign.bought;
	strikes_ = campaign.strikes;
	drops_ = campaign.drops;
	chosen_.reset();
	map_.now = map_.before = campaign.place;
	values_.insert_or_assign(std::string(kProfileName), campaign.name);
	// Only what is kept by this disc and what is an option, whatever the file has.
	for (const assets::Variable &one : worlds_.variables != nullptr ? std::span(*worlds_.variables) : std::span<const assets::Variable>{}) {
		if (const auto found = campaign.variables.find(one.name); one.kept && found != campaign.variables.end()) {
			scripts_.set(one.name, found->second & 0xFFFFFF);
		}
	}
	for (const auto &[name, value] : kOptions) {
		if (const auto found = campaign.options.find(std::string(name)); found != campaign.options.end()) {
			values_.insert_or_assign(std::string(name), found->second);
		}
	}
	setInfluence(campaign.influence);
}

std::optional<ui::Value> MenuProgram::get(std::string_view name) const {
	if (name.starts_with(kVariable)) {
		return ui::Value{static_cast<double>(scripts_.variable(formats::nameHash(name.substr(kVariable.size()))))};
	}
	if (!ours(name)) {
		return std::nullopt;
	}
	constexpr std::string_view kEntry = "skb_";
	if (name.starts_with(kEntry) && entry_) {
		return getEntry(name.substr(kEntry.size()));
	}
	constexpr std::string_view kList = "ListMission_";
	if (name.starts_with(kList)) {
		return getList(name.substr(kList.size()));
	}
	if (name == "game_playerCE") {
		return static_cast<double>(equity_);
	}
	if (name == "game_playerLI") {
		return influenceText();
	}
	if (name == "MissionInfo_earnedCE" && earned_) {
		return static_cast<double>(*earned_);
	}
	if (name == "MissionInfo_earnedLI" && influenced_) {
		const auto found = std::ranges::find_if(kEarnedInfluences, [&](const auto &one) { return *influenced_ < one.first; });
		return textOf(found == kEarnedInfluences.end() ? kMostEarnedInfluence : found->second);
	}
	if (auto value = getMap(name)) {
		return value;
	}
	const auto found = values_.find(name);
	return found == values_.end() ? ui::Value{std::string{}} : found->second;
}

bool MenuProgram::set(std::string_view name, const ui::Value &value) {
	if (name.starts_with(kVariable)) {
		scripts_.set(formats::nameHash(name.substr(kVariable.size())), static_cast<std::uint32_t>(std::clamp(ui::toNumber(value), 0.0, 16777215.0)));
		return true;
	}
	if (!ours(name)) {
		return false;
	}
	if (name == "skb_InputString" && entry_) {
		entry_->set(ui::toText(value));
		return true;
	}
	if (values_.size() < kMostValues || values_.contains(name)) {
		values_.insert_or_assign(std::string(name), value);
	}
	return true;
}

void MenuProgram::hear(Heard::What what, std::uint32_t name) {
	if (sounds_.size() < kMostSounds) {
		sounds_.push_back({what, name});
	}
}

void MenuProgram::startMusic() {
	constexpr std::uint32_t kScript = 0x028785FD;  // of the menus, docs/re/ui-scripts.md
	if (worlds_.menus != nullptr) {
		(void)script::Runner(*worlds_.menus).start(scripts_, kScript);
	}
}

void MenuProgram::keep(Keep what) {
	constexpr std::size_t kMost = 16;
	if (kept_.size() < kMost) {
		kept_.push_back(what);
	}
}

std::optional<ui::Value> MenuProgram::getEntry(std::string_view what) const {
	if (what == "InputString") {
		return entry_->text();
	}
	if (what == "TitleString") {
		return entry_->title();
	}
	if (what == "ForceText") {
		return entry_->forced() ? 1.0 : 0.0;
	}
	const auto label = entry_->label(what);
	if (!label) {
		return ui::Value{std::string{}};
	}
	const auto text = label->text != 0 && worlds_.texts != nullptr ? worlds_.texts->find(label->text) : std::nullopt;
	return text ? std::string(*text) : label->letter;
}

bool MenuProgram::callEntry(std::string_view command, std::string_view argument) {
	if (command == "skb_InitExtended") {
		entry_ = TextEntry::parse(argument);
		if (!entry_) {
			return false;
		}
		const auto found = values_.find("uivar_" + entry_->variable());
		entry_->set(found == values_.end() ? std::string{} : ui::toText(found->second));
		return true;
	}
	if (!entry_) {
		return false;
	}
	if (command == "skb_ExecuteKey") {
		entry_->press(argument);
	} else if (command == "skb_BackSpace") {
		entry_->back();
	} else if (command == "skb_WriteUIVar") {
		set("uivar_" + entry_->variable(), entry_->text());
	} else if (command == "skb_Term") {
		entry_.reset();
	} else if (command != "skb_Cancel") {
		return false;
	}
	return true;
}

void MenuProgram::call(std::string_view command, std::string_view argument) {
	// What follows takes away what was played.
	if (command == "zanim_Play" && argument == "ResetCampaignData") {
		keep(Keep::SetAside);
	}
	if (command == "zanim_Play" && world_ != nullptr && script::Runner(*world_).start(scripts_, formats::nameHash(argument))) {
		return;
	}
	if (command == "sound_Play") {
		hear(Heard::What::Play, formats::nameHash(argument));
		return;
	}
	if (command == "game_Memcard" && (argument == "Save" || argument == "Load")) {
		keep(argument == "Save" ? Keep::Save : Keep::Load);
		return;
	}
	// The team screens' soldier: the player, the teammate (the character 2 after gv_Sidekick), or the one of the three to choose from, the character after its number.
	constexpr std::string_view kRender = "teamsummary_Render";
	if (const std::string_view whom = command.starts_with(kRender) ? command.substr(kRender.size()) : std::string_view{}; !whom.empty()) {
		constexpr std::uint32_t kPlayer = 1, kBuddy = 2;  // and three to choose from
		if (whom == "Player") {
			soldier_ = kPlayer;
			return;
		}
		if (whom == "Buddy") {
			soldier_ = scripts_.variable(formats::nameHash("gv_Sidekick")) + kBuddy;
			return;
		}
		if (constexpr std::string_view kBuddyOf = "Buddy1"; whom.size() == kBuddyOf.size() && whom.starts_with("Buddy") && whom.back() >= '1' && whom.back() <= '3') {
			soldier_ = static_cast<std::uint32_t>(whom.back() - '1') + kBuddy;
			return;
		}
	}
	if (callEntry(command, argument) || callMap(command, argument) || callList(command, argument) || callInfo(command, argument) || callArmory(command, argument)) {
		return;
	}
	if (command == "game_LaunchCurrentMission") {
		dynamic_.reset();
		if (const formats::MissionCard *mission = card()) {
			started_ = mission->mission;
			return;
		}
		// Where one was won, another is made up: the one that the map told of, and the next time another.
		constexpr std::uint32_t kAgain = 2;
		if (const auto there = map_.missions.find(chosen()); !list_.open && there != map_.missions.end() && status(there->first) == kAgain) {
			started_ = there->second;
			dynamic_ = seedOf(madeUp_, there->first);
			++madeUp_;
			return;
		}
		// Back to the lobby, in the next step.
		refused_ = true;
	}
	std::string what(command);
	if (!argument.empty()) {
		what += ' ';
		what += argument;
	}
	if (undone_.size() < kMostUndone || undone_.contains(what)) {
		++undone_[std::move(what)];
	}
}

namespace {

std::string_view word(std::string_view &text) {
	const std::size_t begin = std::min(text.find_first_not_of(' '), text.size());
	const std::size_t end = std::min(text.find(' ', begin), text.size());
	const std::string_view out = text.substr(begin, end - begin);
	text.remove_prefix(end);
	return out;
}

std::optional<std::uint32_t> number(std::string_view text) {
	std::uint32_t value = 0;
	const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
	return error == std::errc{} && end == text.data() + text.size() ? std::optional(value) : std::nullopt;
}

}  // namespace

std::vector<std::uint32_t> MenuProgram::listed() const {
	constexpr std::uint32_t kAgain = 2;
	std::vector<std::uint32_t> out;
	for (const auto &[place, mission] : map_.missions) {
		if (status(place) == kAgain) {
			out.push_back(place);
		}
	}
	return out;
}

std::uint32_t MenuProgram::chosen() const {
	const auto places = list_.open ? listed() : std::vector<std::uint32_t>{};
	return places.empty() ? map_.now : places[std::min(list_.first + list_.row, places.size() - 1)];
}

std::optional<ui::Value> MenuProgram::getList(std::string_view what) const {
	constexpr std::string_view kName = "Name_";
	const auto places = listed();
	if (what == "Count") {
		return static_cast<double>(places.size());
	}
	if (what == "AbsoluteSelection") {
		return static_cast<double>(chosen() + 1);
	}
	if (what == "NextSelection" && list_.first + list_.row + 1 < places.size()) {
		list_.row + 1 < list_.rows ? ++list_.row : ++list_.first;
	} else if (what == "PreviousSelection" && list_.first + list_.row > 0) {
		list_.row > 0 ? --list_.row : --list_.first;
	}
	if (what == "NextSelection" || what == "PreviousSelection") {
		return static_cast<double>(list_.row + 1);
	}
	const auto row = what.starts_with(kName) ? number(what.substr(kName.size())) : std::nullopt;
	if (!row || *row < 1 || *row > list_.rows || list_.first + *row > places.size() || worlds_.missions == nullptr || worlds_.texts == nullptr) {
		return ui::Value{std::string{}};
	}
	const auto card = std::ranges::find(*worlds_.missions, map_.missions.at(places[list_.first + *row - 1]), &formats::MissionCard::mission);
	const auto title = card == worlds_.missions->end() ? std::nullopt : worlds_.texts->find(card->title);
	return ui::Value{std::string(title.value_or(std::string_view{}))};
}

bool MenuProgram::callList(std::string_view command, std::string_view argument) {
	constexpr std::uint32_t kMostRows = 32;
	if (command == "game_RegisterList" && word(argument) == "ListMission") {
		const auto rows = number(word(argument));
		if (rows && *rows >= 1 && *rows <= kMostRows) {
			list_ = {true, *rows, 0, 0};
			return true;
		}
	} else if (command == "ListMission_ResetSelection") {
		list_.first = list_.row = 0;
		return true;
	}
	return false;
}

bool MenuProgram::callMap(std::string_view command, std::string_view argument) {
	constexpr std::string_view kPrefix = "OpsMap_";
	constexpr std::uint32_t kPlaces = 256;
	if (!command.starts_with(kPrefix)) {
		return false;
	}
	command.remove_prefix(kPrefix.size());
	if (command == "SetMission") {
		// The map has come, and not again behind the lobby of one of the list.
		list_.open = list_.open && scripts_.variable(formats::nameHash("MissionRedeploy")) != 0;
		const std::string_view name = word(argument);
		if (const auto place = number(word(argument)); place && *place < kPlaces) {
			map_.missions[*place] = formats::nameHash(name);
			if (name.size() == 3 && name[0] == 'P' && name[1] >= '0' && name[1] <= '9' && name[2] >= 'a' && name[2] <= 'i') {
				map_.numbers[formats::nameHash(name)] = static_cast<std::uint32_t>((name[1] - '0') * 10 + (name[2] - 'a') + 1);
			}
			return true;
		}
	} else if (command == "SetNeighbor") {
		const auto from = number(word(argument));
		const std::string_view way = word(argument);
		const auto to = number(word(argument));
		if (from && to && *from < kPlaces && *to < kPlaces && way.size() == 1) {
			map_.beside[{*from, way[0]}] = *to;
			return true;
		}
	} else if (command.starts_with("Go") && command.size() > 2) {
		// Not onto one that is locked.
		if (const auto found = map_.beside.find({map_.now, command[2]}); found != map_.beside.end() && status(found->second).value_or(0) != 0) {
			map_.before = map_.now;
			map_.now = found->second;
		}
		return true;
	} else if (command == "AcknowledgeSelectionChange") {
		map_.before = map_.now;
		return true;
	}
	return false;
}

std::optional<ui::Value> MenuProgram::getMap(std::string_view name) const {
	constexpr std::string_view kStatus = "OpsMap_Status";
	if (name == "OpsMap_CurrentSelection" || name == "OpsMap_PreviousSelection") {
		return ui::Value{static_cast<double>(name == "OpsMap_CurrentSelection" ? map_.now : map_.before)};
	}
	constexpr std::string_view kInfo = "MissionInfo_";
	if (name.starts_with(kInfo)) {
		return getInfo(name.substr(kInfo.size()));
	}
	const auto place = name.starts_with(kStatus) ? number(name.substr(kStatus.size())) : std::nullopt;
	const auto how = place ? status(*place) : std::nullopt;
	return how ? std::optional(ui::Value{static_cast<double>(*how)}) : std::nullopt;
}

const formats::MissionCard *MenuProgram::card() const {
	constexpr std::uint32_t kStory = 1;
	const auto mission = map_.missions.find(chosen());
	if (mission == map_.missions.end() || (!list_.open && status(chosen()) != kStory) || worlds_.missions == nullptr) {
		return nullptr;
	}
	const auto card = std::ranges::find(*worlds_.missions, mission->second, &formats::MissionCard::mission);
	return card == worlds_.missions->end() ? nullptr : &*card;
}

const formats::Intel *MenuProgram::intel() const {
	const formats::MissionCard *mission = card();
	const formats::Intel *out = nullptr;
	for (const formats::Intel &one : mission != nullptr ? std::span(mission->intel) : std::span<const formats::Intel>{}) {
		if (one.influence <= influence_) {
			out = &one;
		}
	}
	return out;
}

const formats::MissionCard *MenuProgram::storyAt(std::uint32_t place) const {
	const auto there = map_.missions.find(place);
	if (there == map_.missions.end() || worlds_.missions == nullptr) {
		return nullptr;
	}
	const auto found = std::ranges::find(*worlds_.missions, there->second, &formats::MissionCard::mission);
	return found == worlds_.missions->end() ? nullptr : &*found;
}

std::optional<MenuProgram::Offered> MenuProgram::offered() const {
	constexpr std::uint32_t kAgain = 2;
	const auto there = map_.missions.find(chosen());
	if (list_.open || there == map_.missions.end() || status(there->first) != kAgain || worlds_.offers == nullptr) {
		return std::nullopt;
	}
	const auto offer = worlds_.offers->find(there->second);
	if (offer == worlds_.offers->end()) {
		return std::nullopt;
	}
	const std::uint64_t seed = seedOf(madeUp_, there->first);
	return Offered{&offer->second, sim::makeUp(offer->second.all, seed), seed};
}

std::optional<ui::Value> MenuProgram::getInfo(std::string_view what) const {
	const formats::MissionCard *mission = card();
	if (worlds_.texts == nullptr) {
		return std::nullopt;
	}
	// A mission made up where one was won is named by its first primary objective, and told of by the descriptions of those, each after a dash;
	// its terrain is that of the story's mission there. docs/re/ui-missions.md
	if (const auto made = mission == nullptr ? offered() : std::nullopt) {
		const auto textOf = [&](std::uint32_t hash) { return std::string(hash == 0 ? std::string_view{} : worlds_.texts->find(hash).value_or(std::string_view{})); };
		std::string name, told;
		for (std::size_t i = 0; i < made->made.objectives.size() && i < made->offer->told.size(); ++i) {
			const formats::Mission::Objective &one = made->made.objectives[i];
			if (!one.primary || one.last || !one.fromStart) {
				continue;
			}
			name = name.empty() ? textOf(made->offer->told[i].title) : name;
			told += (told.empty() ? "-" : "\n-") + textOf(made->offer->told[i].description);
		}
		const formats::MissionCard *story = storyAt(chosen());
		const std::string terrain = story != nullptr ? textOf(story->terrain) : std::string();
		const std::string out = what == "Name" ? name : what == "Description" || what == "LongDescription" ? told : what == "Terrain" ? terrain : std::string();
		return out.empty() ? std::nullopt : std::optional(ui::Value{out});
	}
	if (mission == nullptr) {
		return std::nullopt;
	}
	const formats::Intel *known = intel();
	const std::uint32_t text = what == "Name" ? mission->title : what == "Terrain" ? mission->terrain : what == "Description" ? mission->overview
		: what == "LongDescription" ? mission->briefing : what == "DeployText" ? mission->orders
		: what == "IntelDossier" && known != nullptr ? known->text : what == "IntelTextureCaption" && known != nullptr ? known->caption : 0;
	const auto found = text != 0 ? worlds_.texts->find(text) : std::nullopt;
	return found ? std::optional(ui::Value{std::string(*found)}) : std::nullopt;
}

const assets::Loadout *MenuProgram::loadout(std::uint32_t who) const {
	const formats::MissionCard *mission = card();
	if (mission == nullptr || worlds_.teams == nullptr) {
		return nullptr;
	}
	const auto team = worlds_.teams->find(mission->mission);
	if (team == worlds_.teams->end() || who < 1 || who > team->second.size()) {
		return nullptr;
	}
	return who == 1 && chosen_ && chosen_->first == mission->mission ? &chosen_->second : &team->second[who - 1];
}

std::uint32_t MenuProgram::costOf(std::uint32_t name) const {
	const auto choice = worlds_.armory != nullptr && !bought_.contains(name) ? choiceOf(*worlds_.armory, name) : std::nullopt;
	return choice ? choice->cost : 0;
}

std::string MenuProgram::textOf(std::uint32_t hash) const { return std::string(worlds_.texts == nullptr ? std::string_view{} : worlds_.texts->find(hash).value_or(std::string_view{})); }

// The movie of the intel looks at a variable.
void MenuProgram::setInfluence(std::int32_t influence) {
	influence_ = std::clamp(influence, -Campaign::kMostInfluence, Campaign::kMostInfluence);
	scripts_.set(formats::nameHash("PLAYER_LI"), static_cast<std::uint32_t>(std::max(influence_, 0)));
}

std::string MenuProgram::influenceText() const {
	const auto found = std::ranges::find_if(kInfluences, [&](const auto &one) { return influence_ <= one.first; });
	return textOf(found == kInfluences.end() ? kMostInfluential : found->second);
}

// Shows what one of the team has, docs/re/ui-missions.md.
void MenuProgram::showLoadout(const assets::Loadout &has) {
	if (worlds_.armory == nullptr || worlds_.texts == nullptr) {
		return;
	}
	for (auto &[name, value] : shownOf(*worlds_.armory, *worlds_.texts, has, bought_, equity_, placeOf(scripts_.variable(formats::nameHash("ArmorySelIdx"))))) {
		values_.insert_or_assign(std::move(name), std::move(value));
	}
}

std::optional<std::uint32_t> MenuProgram::chosenMission() const {
	const formats::MissionCard *mission = card();
	return mission != nullptr ? std::optional(mission->mission) : std::nullopt;
}

std::optional<MenuProgram::Shown> MenuProgram::shown() const {
	const formats::MissionCard *mission = card();
	const assets::Loadout *has = loadout(scripts_.variable(formats::nameHash("UiCharSet")));
	if (mission == nullptr || has == nullptr) {
		return std::nullopt;
	}
	return Shown{mission->mission, *has, placeOf(scripts_.variable(formats::nameHash("ArmorySelIdx"))), scripts_.variable(formats::nameHash("ArmoryAvailable")) == 0, help_};
}

bool MenuProgram::callArmory(std::string_view command, std::string_view argument) {
	enum class Way : std::uint32_t { Before = 0, Next = 1, Refresh = 2 };
	constexpr std::uint32_t kPlayer = 1;
	const formats::MissionCard *mission = card();
	const std::uint32_t who = scripts_.variable(formats::nameHash("UiCharSet"));
	// The movie puts an item's model on the node of more info, and back on its own, docs/re/ui-missions.md.
	// It names the call with its words in one, or apart.
	constexpr std::string_view kAttach = "armory_Attach3DNode";
	if (command.starts_with(kAttach) && (command.size() == kAttach.size() || command[kAttach.size()] == ' ')) {
		if (command.size() > kAttach.size()) {
			argument = command.substr(kAttach.size() + 1);
		}
		const std::size_t space = argument.find(' ');
		const auto place = placeOf(number(argument.substr(0, space)).value_or(0));
		const std::string_view node = space == std::string_view::npos ? std::string_view{} : argument.substr(space + 1);
		if (node == "3DNodeHelp") {
			help_ = place;
		} else if (place && help_ == place) {
			help_.reset();
		}
		return true;
	}
	if (command == "armory_UpdateArmory" && changeStrikes(who)) {
		return true;
	}
	const assets::Loadout *has = loadout(who);
	if (has == nullptr || worlds_.texts == nullptr) {
		return false;
	}
	if (command == "armory_Confirm") {
		const auto place = placeOf(number(argument).value_or(0));
		const std::uint32_t cost = place ? costOf(has->items[*place]) : 0;
		if (!place || who != kPlayer || cost == 0 || cost > equity_ || bought_.size() >= Campaign::kMostBought) {
			return false;
		}
		equity_ -= cost;
		bought_.insert(has->items[*place]);
		showLoadout(*has);
		return true;
	}
	if (command != "armory_UpdateArmory") {
		return false;
	}
	const auto way = static_cast<Way>(scripts_.variable(formats::nameHash("ArmorySelDir")));
	if (way == Way::Refresh) {
		// Where the movies do not say that it is to stay, everyone has what the mission gives them.
		if (who == kPlayer && scripts_.variable(formats::nameHash("DoNotResetArmory")) == 0) {
			chosen_.reset();
			has = loadout(who);
		}
		showLoadout(*has);
		return true;
	}
	// The others have what the mission gives them: what else they take makes no difference in one here.
	const auto place = placeOf(scripts_.variable(formats::nameHash("ArmorySelIdx")));
	if (worlds_.armory == nullptr || !place || who != kPlayer || (way != Way::Next && way != Way::Before)) {
		return false;
	}
	const assets::Loadout next = changed(*worlds_.armory, *has, *place, way == Way::Next, influence_);
	chosen_ = {mission->mission, next};
	showLoadout(next);
	return true;
}

// Air strikes and supply drops: up buys one, down gives one back, at once. docs/re/ui-missions.md
bool MenuProgram::changeStrikes(std::uint32_t who) {
	constexpr std::uint32_t kPlayer = 1, kLess = 0, kMore = 1, kMostEquity = 0xFFFFFF;
	struct Called {
		std::uint32_t place;
		const char *name;
		std::uint8_t &count;
		std::uint8_t most;
		const char *total, *cost;
	};
	const std::array<Called, 2> both{{{11, "AIRSTRIKE", strikes_, Campaign::kMostStrikes, "armory_maTotal1", "armory_maCost1"},
									   {12, "SUPPLYDROP", drops_, Campaign::kMostDrops, "armory_maTotal2", "armory_maCost2"}}};
	const std::uint32_t way = scripts_.variable(formats::nameHash("ArmorySelDir"));
	const std::uint32_t place = scripts_.variable(formats::nameHash("ArmorySelIdx"));
	bool changed = false;
	for (const Called &one : both) {
		const auto choice = worlds_.armory != nullptr ? choiceOf(*worlds_.armory, formats::nameHash(one.name)) : std::nullopt;
		if (!choice) {
			continue;
		}
		const bool there = who == kPlayer && place == one.place;
		if (there && way == kMore && one.count < one.most && choice->cost <= equity_) {
			equity_ -= choice->cost;
			++one.count;
		} else if (there && way == kLess && one.count > 0 && choice->cost <= kMostEquity - equity_) {
			equity_ += choice->cost;
			--one.count;
		}
		values_.insert_or_assign(one.total, std::to_string(one.count));
		values_.insert_or_assign(one.cost, std::to_string(choice->cost));
		changed = changed || (there && (way == kMore || way == kLess));
	}
	// What else is shown is for who comes after.
	return changed;
}

std::uint32_t MenuProgram::sidekick() const {
	// Whatever else a script left in the variable, only the three choices are teammates; Wraith is what the disc starts with.
	const std::uint32_t chosen = scripts_.variable(formats::nameHash("gv_Sidekick"));
	return chosen < 3 ? chosen : assets::Library::kSidekick;
}

std::vector<std::uint32_t> MenuProgram::items() const {
	const formats::MissionCard *mission = card();
	if (!chosen_ || dynamic_ || mission == nullptr || mission->mission != chosen_->first) {
		return {};
	}
	const assets::Loadout &given = worlds_.teams->at(chosen_->first).front();
	assets::Loadout out = chosen_->second;
	// The menus let no one go on with what was not bought. If one could, they have what the mission gives.
	if (std::ranges::any_of(out.items, [&](std::uint32_t name) { return costOf(name) != 0 && !std::ranges::contains(given.items, name); })) {
		return {};
	}
	return out == given ? std::vector<std::uint32_t>{} : std::vector(out.items.begin(), out.items.end());
}

bool MenuProgram::callInfo(std::string_view command, std::string_view argument) {
	if (command == "MissionInfo_Term") {
		pictures_ = {};
		return true;
	}
	const bool map = command == "MissionInfo_SetMapTexture";
	// A mission made up where one was won has the picture of the story's mission there. docs/re/ui-missions.md
	const formats::MissionCard *mission = card() != nullptr || !map || !offered() ? card() : storyAt(chosen());
	if ((!map && command != "MissionInfo_SetIntelTexture") || mission == nullptr) {
		return false;
	}
	const formats::Intel *known = intel();
	const std::uint32_t picture = map ? mission->picture : known != nullptr ? known->picture : 0;
	if (picture == 0 || argument.empty()) {
		return false;
	}
	if (pictures_.mission != mission->mission) {
		pictures_ = {mission->mission, {}};
	}
	constexpr std::size_t kMost = 16;
	if (pictures_.shown.size() < kMost) {
		pictures_.shown[formats::nameHash(argument)] = picture;
	}
	return true;
}

std::optional<std::uint32_t> MenuProgram::status(std::uint32_t place) const {
	const auto mission = map_.missions.find(place);
	if (mission == map_.missions.end()) {
		return std::nullopt;
	}
	const auto found = regions_.find(mission->second);
	return found == regions_.end() ? 0 : found->second;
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
