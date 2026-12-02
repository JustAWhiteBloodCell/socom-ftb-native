#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "assets/interface.h"
#include "formats/texts.h"
#include "ui/session.h"

namespace socom::apps {

// The armory that a supply drop opens over a mission: the lobby's movie, answered for the player's loadout. docs/re/ui-missions.md
// What has a cost and was not bought is not offered here, as what choosing it does was not measured.
class DropPage final : public ui::Outside {
public:
	struct Kept {
		assets::Loadout loadout;
		std::uint32_t equity = 0;
		std::int32_t influence = 0;
		std::string influenceWord;  // what the menus call it
		std::set<std::uint32_t> bought;
	};
	// Neither armory nor texts may go before it.
	DropPage(const assets::Armory &armory, const formats::Texts &texts, Kept kept);

	static constexpr std::uint32_t kMovie = 0x55376E21;
	static constexpr std::uint32_t kLeave = 0x6B7C3C9A;  // the text that asks whether to leave
	// Whether Circle there asks it: not while something is being chosen.
	[[nodiscard]] bool leaves() const { return variable("ArmoryAvailable") == 1; }

	[[nodiscard]] const assets::Loadout &loadout() const { return kept_.loadout; }
	[[nodiscard]] const assets::Armory &armory() const { return armory_; }
	// The place whose model turns: the one that is chosen, unless it is being changed.
	[[nodiscard]] std::optional<std::size_t> turning() const;
	// What it asked for that is not done here, as names, with how often.
	[[nodiscard]] const std::map<std::string, std::uint32_t> &undone() const { return undone_; }

	std::optional<ui::Value> get(std::string_view name) const override;
	bool set(std::string_view name, const ui::Value &value) override;
	void call(std::string_view command, std::string_view argument) override;

private:
	void show();
	[[nodiscard]] std::uint32_t variable(std::string_view name) const;
	[[nodiscard]] bool free(std::uint32_t name) const;

	const assets::Armory &armory_;
	const formats::Texts &texts_;
	Kept kept_;
	std::map<std::string, ui::Value, std::less<>> values_, variables_;
	std::map<std::string, std::uint32_t> undone_;
};

}  // namespace socom::apps
