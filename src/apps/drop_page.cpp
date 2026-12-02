#include "drop_page.h"

#include <array>
#include <string_view>
#include <utility>

#include "armory.h"

namespace socom::apps {

namespace {

constexpr std::string_view kVariable = "valve_";

}  // namespace

DropPage::DropPage(const assets::Armory &armory, const formats::Texts &texts, Kept kept) : armory_(armory), texts_(texts), kept_(std::move(kept)) {
	constexpr double kInMission = 3;  // armory_type_sp_ingame
	values_ = {{"armory_type", kInMission}, {"armory_type_sp_ui", 1.0}, {"armory_type_mp_ui", 2.0}, {"armory_type_sp_ingame", kInMission}, {"armory_type_mp_ingame", 4.0},
			   {"game_playerCE", static_cast<double>(kept_.equity)}, {"game_playerLI", kept_.influenceWord}};
	// Texts of the armory's own, as the lobby has them; its code compares with them.
	constexpr std::array<std::pair<std::string_view, std::uint32_t>, 4> kTexts{
		{{"armory_lockedString", 0x23094FAC}, {"armory_requiredString", 0x736624D4}, {"armory_itemBuyPromptString", 0xD4BD1E86}, {"armory_itemInsufficientCEString", 0x3A436F31}}};
	for (const auto &[name, text] : kTexts) {
		values_.insert_or_assign(std::string(name), std::string(texts_.find(text).value_or(std::string_view{})));
	}
	// The player's, and kept as it is.
	// The player's, kept as it is, and the part of the page that has the buttons, as the lobby's movie sets it.
	variables_ = {{"valve_UiCharSet", 1.0}, {"valve_DoNotResetArmory", 1.0}, {"valve_ArmoryAvailable", 1.0}, {"valve_sectionFocus", 1.0}};
	show();
}

std::optional<ui::Value> DropPage::get(std::string_view name) const {
	if (const auto found = variables_.find(name); found != variables_.end()) {
		return found->second;
	}
	if (name.starts_with(kVariable)) {
		return ui::Value{0.0};
	}
	const auto found = values_.find(name);
	return found == values_.end() ? std::nullopt : std::optional(found->second);
}

bool DropPage::set(std::string_view name, const ui::Value &value) {
	if (!name.starts_with(kVariable)) {
		return false;
	}
	variables_.insert_or_assign(std::string(name), value);
	return true;
}

std::uint32_t DropPage::variable(std::string_view name) const {
	const auto found = variables_.find(std::string(kVariable) + std::string(name));
	return found == variables_.end() ? 0 : static_cast<std::uint32_t>(std::max(ui::toNumber(found->second), 0.0));
}

std::optional<std::size_t> DropPage::turning() const { return variable("ArmoryAvailable") == 0 ? std::nullopt : placeOf(variable("ArmorySelIdx")); }

bool DropPage::free(std::uint32_t name) const {
	const auto choice = choiceOf(armory_, name);
	return !choice || choice->cost == 0 || kept_.bought.contains(name);
}

void DropPage::show() {
	for (auto &[name, value] : shownOf(armory_, texts_, kept_.loadout, kept_.bought, kept_.equity, placeOf(variable("ArmorySelIdx")))) {
		values_.insert_or_assign(std::move(name), std::move(value));
	}
}

void DropPage::call(std::string_view command, std::string_view argument) {
	enum class Way : std::uint32_t { Before = 0, Next = 1, Refresh = 2 };
	if (command == "armory_UpdateArmory" && variable("UiCharSet") == 1) {
		const auto way = static_cast<Way>(variable("ArmorySelDir"));
		const auto place = placeOf(variable("ArmorySelIdx"));
		if (place && (way == Way::Next || way == Way::Before)) {
			// Round to the next that costs nothing, or back to where it was.
			assets::Loadout next = kept_.loadout;
			for (std::size_t tries = 0; tries < 256; ++tries) {
				next = changed(armory_, next, *place, way == Way::Next, kept_.influence);
				if (free(next.items[*place]) || next.items[*place] == kept_.loadout.items[*place]) {
					break;
				}
			}
			if (free(next.items[*place])) {
				kept_.loadout = next;
			}
		}
		show();
		return;
	}
	if (command == "armory_Confirm" || command == "sound_Play") {
		// Nothing is bought here, and sounds are the mission's.
		return;
	}
	std::string what(command);
	if (!argument.empty()) {
		what += ' ';
		what += argument;
	}
	++undone_[what];
}

}  // namespace socom::apps
