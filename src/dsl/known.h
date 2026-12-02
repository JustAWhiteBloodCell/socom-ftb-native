#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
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

// disc.names: a version line, then a line for each name: its kind, hash, name and `true`.
[[nodiscard]] std::string writeNames(const std::string &disc, const std::map<std::uint32_t, std::set<std::string>> &found);
[[nodiscard]] std::expected<std::map<std::uint32_t, std::string>, std::string> readNames(const std::filesystem::path &file, const std::string &disc);

}  // namespace socom::dsl
