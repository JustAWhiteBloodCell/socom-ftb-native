#pragma once

#include <expected>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

// Where decompiled missions and compiled sets go, and how a set is written. docs/design/mission-dsl.md, sections 3 to 6.
namespace socom::dsl {

// The tool's version, written into what it compiles.
inline constexpr int kToolVersion = 1;
// The file that says a set was compiled, and from what. Its name begins with _, so it is no override.
inline constexpr const char *kCompiled = "_compiled.txt";

// Whether a place is in a git work tree, and not below a .harness directory there: game content may not go there.
[[nodiscard]] bool inWorkTree(const std::filesystem::path &place);

// The file name of a ZDB entry in an override set: NAME.TYPE, with %XX for a byte that a file name should not have
// (docs/design/overrides.md, section 2).
[[nodiscard]] std::string entryFile(std::string_view name, std::string_view type);

// A set of overrides made whole: files by their path in it, / between parts, and what to write into kCompiled.
struct Set {
	std::map<std::string, std::vector<std::byte>> files;
	std::string compiled;
};

// Writes a set as folder/name, in place of the one there, whole or not at all. A set there that this tool did not make, and any
// place in a git work tree, is refused.
[[nodiscard]] std::expected<void, std::string> writeSet(const std::filesystem::path &folder, const std::string &name, const Set &set);

}  // namespace socom::dsl
