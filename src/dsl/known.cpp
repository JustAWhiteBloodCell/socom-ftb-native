#include "dsl/known.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "dsl/names.h"
#include "formats/names.h"

namespace socom::dsl {

namespace {

constexpr std::size_t kShortest = 2, kLongest = 63;
constexpr const char *kHeader = "socom-names 1 ";

bool printable(std::byte b) { return b >= std::byte{0x20} && b <= std::byte{0x7E}; }
bool wordly(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

std::string hex(std::uint32_t value) {
	std::array<char, 12> text{};
	std::snprintf(text.data(), text.size(), "%08X", value);
	return text.data();
}

}  // namespace

void NameFinder::feed(std::span<const std::byte> bytes) {
	for (const std::byte b : bytes) {
		if (printable(b)) {
			run_ += static_cast<char>(b);
		} else {
			take();
		}
	}
}

void NameFinder::end() { take(); }

// A string, and each part of it between characters that no word has: names stand alone or inside paths and lists.
void NameFinder::take() {
	if (run_.size() > 4096) {
		run_.clear();
		return;
	}
	const auto look = [&](std::string_view text) {
		if (text.size() >= kShortest && text.size() <= kLongest) {
			if (const std::uint32_t hash = formats::nameHash(text); wanted_.contains(hash)) {
				found_[hash].insert(std::string(text));
			}
		}
	};
	look(run_);
	for (std::size_t begin = 0; begin < run_.size();) {
		std::size_t end = begin;
		while (end < run_.size() && wordly(run_[end])) {
			++end;
		}
		if (end > begin && (begin > 0 || end < run_.size())) {
			look(std::string_view(run_).substr(begin, end - begin));
		}
		begin = end + 1;
	}
	run_.clear();
}

std::map<std::uint32_t, std::string> usable(const std::map<std::uint32_t, std::set<std::string>> &found) {
	std::map<std::uint32_t, std::string> out;
	for (const auto &[hash, names] : found) {
		const std::string &name = *names.begin();
		// test stands for nothing in the game, and the language takes it for no name.
		if (names.size() == 1 && !name.empty() && !(name[0] >= '0' && name[0] <= '9') && std::ranges::all_of(name, wordly) && !keyword(name) && name != "test") {
			out.emplace(hash, name);
		}
	}
	return out;
}

std::string writeNames(const std::string &disc, const std::map<std::uint32_t, std::set<std::string>> &found) {
	std::string out = kHeader + disc + "\n";
	for (const auto &[hash, names] : found) {
		// A line is words between spaces; names with a space are none that a source could write.
		for (const std::string &name : names) {
			if (!name.contains(' ')) {
				out += "symbol #" + hex(hash) + " " + name + " true\n";
			}
		}
	}
	return out;
}

std::expected<std::map<std::uint32_t, std::string>, std::string> readNames(const std::filesystem::path &file, const std::string &disc) {
	std::ifstream in(file, std::ios::binary);
	if (!in) {
		return std::unexpected(file.string() + ": cannot be read");
	}
	std::string line;
	if (!std::getline(in, line) || line != kHeader + disc) {
		return std::unexpected(file.string() + ": not names of " + disc + " of this version");
	}
	std::map<std::uint32_t, std::set<std::string>> found;
	while (std::getline(in, line)) {
		std::istringstream words(line);
		std::string kind, hash, name, sort;
		if (!(words >> kind >> hash >> name >> sort) || hash.size() != 9 || hash[0] != '#' || sort != "true") {
			return std::unexpected(file.string() + ": a line that is not KIND #HASH NAME true");
		}
		std::uint32_t value = 0;
		const auto [end, error] = std::from_chars(hash.data() + 1, hash.data() + hash.size(), value, 16);
		if (error != std::errc{} || end != hash.data() + hash.size() || formats::nameHash(name) != value) {
			return std::unexpected(file.string() + ": " + name + " is not the name of " + hash);
		}
		found[value].insert(name);
	}
	return usable(found);
}

}  // namespace socom::dsl
