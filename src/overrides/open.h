#pragma once

#include "overrides/overlay.h"

// How programs that play a disc open it: with what the player put over it.
namespace socom::overrides {

struct Choice {
	bool off = false;                                // the disc alone
	bool strict = false;                             // a set that is refused ends it
	std::optional<std::filesystem::path> directory{};  // of the folders of all discs, if not the player's usual one
};

inline constexpr const char *kOptions = "[--overrides DIR] [--no-overrides] [--strict-overrides]";

// Takes the option at i, with what belongs to it. False if it is none of these.
[[nodiscard]] bool take(Choice &choice, int argc, char **argv, int &i);

// The same choice as options, for another program.
[[nodiscard]] std::vector<std::string> arguments(const Choice &choice);

struct Opened {
	std::unique_ptr<vfs::Tree> tree;
	std::string disc;  // its ID
	cache::Digest fingerprint{};
	std::vector<Row> rows;
	std::filesystem::path folder;  // empty if none was looked at
};

[[nodiscard]] std::expected<Opened, Error> open(const std::string &image, const Choice &choice);

// The same over a tree. usual: where the folders of all discs are if the choice does not say.
[[nodiscard]] std::expected<Opened, Error> open(std::unique_ptr<vfs::Tree> disc, const Choice &choice, const std::optional<std::filesystem::path> &usual);

// Lines for the player. None if there is nothing to tell.
[[nodiscard]] std::vector<std::string> describe(const Opened &opened);

// The sets that something in effect is of, for a message: short, whatever they are called.
[[nodiscard]] std::string setsOf(const Opened &opened);

}  // namespace socom::overrides
