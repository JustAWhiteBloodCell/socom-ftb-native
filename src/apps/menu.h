#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "ui/session.h"

namespace socom::apps {

// What menus get from the program. There are no missions, sounds, scripts, profiles or network behind it yet: variables keep what menus set, and what
// cannot be done is counted, so that it can be told.
class MenuProgram final : public ui::Outside {
public:
	MenuProgram();

	// One more step of 1/60 s.
	void step();

	std::optional<ui::Value> get(std::string_view name) const override;
	bool set(std::string_view name, const ui::Value &value) override;
	void call(std::string_view command, std::string_view argument) override;

	const std::map<std::string, ui::Value, std::less<>> &values() const { return values_; }
	// Calls that nothing was done for, with their arguments, and how often. No more than so many are kept apart.
	const std::map<std::string, std::uint32_t, std::less<>> &undone() const { return undone_; }

private:
	std::map<std::string, ui::Value, std::less<>> values_;
	std::map<std::string, std::uint32_t, std::less<>> undone_;
	std::uint32_t steps_ = 0;
};

// The condition of a button by its name, as "cross". None if there is no such.
[[nodiscard]] std::optional<std::uint32_t> buttonNamed(std::string_view name);

// "100:down" or "100:down+cross": at which step what is pressed.
[[nodiscard]] std::optional<std::pair<std::uint32_t, std::uint32_t>> parsePress(std::string_view text);

}  // namespace socom::apps
