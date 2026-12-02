#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "assets/interface.h"
#include "formats/texts.h"
#include "ui/player.h"

namespace socom::apps {

// What the player can choose for a mission. docs/re/ui-missions.md, Choosing. Places are those of assets::Loadout.

// The place of one that menus number in their own way.
[[nodiscard]] std::optional<std::size_t> placeOf(std::uint32_t menus);

// What can be in a place, in order: names. Not what a mission here does nothing with.
[[nodiscard]] std::vector<std::uint32_t> offered(const assets::Armory &armory, const assets::Loadout &loadout, std::size_t place, std::int32_t influence);

// With the next in a place, or the one before, round and round. Another weapon has nothing on it.
[[nodiscard]] assets::Loadout changed(const assets::Armory &armory, const assets::Loadout &loadout, std::size_t place, bool forward, std::int32_t influence);

struct Choice {
	std::uint32_t text = 0;  // what it is called
	std::uint32_t cost = 0;
	std::uint32_t count = 0;  // of magazines, or of pieces; none of attachments
	std::uint32_t title = 0, about = 0;  // of more info, or 0
	std::uint8_t modes = 0;              // of firing
};
// Of a name. None if there is no such thing.
[[nodiscard]] std::optional<Choice> choiceOf(const assets::Armory &armory, std::uint32_t name);

// What the armory's movie shows of a loadout, by the names of its variables. What was bought costs nothing; now is the place that is chosen.
[[nodiscard]] std::vector<std::pair<std::string, ui::Value>> shownOf(const assets::Armory &armory, const formats::Texts &texts, const assets::Loadout &has,
																	 const std::set<std::uint32_t> &bought, std::uint32_t equity, std::optional<std::size_t> now);

}  // namespace socom::apps
