#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <initializer_list>
#include <map>
#include <set>
#include <span>
#include <string>

// True names of hashes, found among the strings of a disc: what disc.names holds. docs/design/mission-dsl.md, section 4.
namespace socom::dsl {

// Looks through bytes for strings whose CRC-32 is one of the wanted hashes. Feed it a file in pieces, in order.
class NameFinder {
public:
	explicit NameFinder(std::set<std::uint32_t> wanted) : wanted_(std::move(wanted)) {}

	void feed(std::span<const std::byte> bytes);
	// Where a file ends, so that a string does not run from one into the next.
	void end();

	// By hash, every text found for it; a hash with two can not be told apart.
	[[nodiscard]] const std::map<std::uint32_t, std::set<std::string>> &found() const { return found_; }

private:
	void take();

	std::set<std::uint32_t> wanted_;
	std::string run_;
	std::map<std::uint32_t, std::set<std::string>> found_;
};

// Names that the language can write: those that are words of it and not its keywords, and of a hash with one name only.
[[nodiscard]] std::map<std::uint32_t, std::string> usable(const std::map<std::uint32_t, std::set<std::string>> &found);

// A mapping file: a version line, then a line for each name: its kind, hash, name and sort. `true` and `guess` are names whose
// CRC-32 is the hash, `guess` where it may be by chance (guessed.names); `label` is yours for any hash (mine.names).
// disc.names has true names, written by writeNames, guessed.names guesses, written by writeGuesses.
[[nodiscard]] std::string writeNames(const std::string &disc, const std::map<std::uint32_t, std::set<std::string>> &found);
[[nodiscard]] std::string writeGuesses(const std::string &disc, const std::map<std::uint32_t, std::set<std::string>> &guessed);
// The usable names of a mapping file; labels only where they are allowed, as in mine.names.
[[nodiscard]] std::expected<std::map<std::uint32_t, std::string>, std::string> readNames(const std::filesystem::path &file, const std::string &disc, bool labels = false);
// Mappings in their order (yours, the disc's, guessed): the first that names a hash wins, and a name that an earlier hash
// has is left out, as a source can not give one name two hashes.
[[nodiscard]] std::map<std::uint32_t, std::string> merged(std::initializer_list<const std::map<std::uint32_t, std::string> *> mappings);

}  // namespace socom::dsl
