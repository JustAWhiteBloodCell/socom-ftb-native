#include "dsl/variables.h"

#include <charconv>
#include <cstdio>
#include <set>

#include "formats/names.h"

namespace socom::dsl {

namespace {

constexpr std::uint32_t kMostValue = 0xFFFFFF;

std::string hex(std::uint32_t value, int digits) {
	std::array<char, 16> text{};
	std::snprintf(text.data(), text.size(), "%0*X", digits, value);
	return text.data();
}

std::uint32_t word(std::span<const std::byte> bytes, std::size_t at) {
	return static_cast<std::uint32_t>(bytes[at]) | static_cast<std::uint32_t>(bytes[at + 1]) << 8 | static_cast<std::uint32_t>(bytes[at + 2]) << 16 |
		   static_cast<std::uint32_t>(bytes[at + 3]) << 24;
}

std::optional<std::uint32_t> number(const Item &item, std::uint32_t most, Messages &messages) {
	std::uint64_t value = 0;
	const std::string &text = item.text;
	const bool hexadecimal = text.starts_with("0x");
	const char *begin = text.data() + (hexadecimal ? 2 : 0), *end = text.data() + text.size();
	const auto [stop, error] = std::from_chars(begin, end, value, hexadecimal ? 16 : 10);
	if (item.kind != Item::Kind::Number || error != std::errc{} || stop != end || value > most) {
		messages.error(item.place, "a whole number up to " + std::to_string(most) + ", as 12 or 0x1E");
		return std::nullopt;
	}
	return static_cast<std::uint32_t>(value);
}

}  // namespace

std::string decompileVariables(std::span<const std::byte> entry, const std::string &game, const std::string &base, const Pin &pin, const std::map<std::uint32_t, std::string> &known) {
	std::string out = "socom-mission 1\ngame " + game + "\nbase \"" + base + "\"\npin " + pin.file + " " + pin.entry + " " + pin.type + " " + pin.hash + "\n";
	std::string named, body;
	std::set<std::uint32_t> seen, listed;
	for (std::size_t at = 0; at + 8 <= entry.size(); at += 8) {
		const std::uint32_t hash = word(entry, at), value = word(entry, at + 4);
		const auto found = known.find(hash);
		const std::string name = found != known.end() ? found->second : "#" + hex(hash, 8);
		if (found != known.end() && listed.insert(hash).second) {
			named += (named.empty() ? "\t" : ", ") + (formats::nameHash(name) == hash ? name : name + " = #" + hex(hash, 8));
		}
		body += "variable " + name + (seen.insert(hash).second ? "" : " again") + " = " + std::to_string(value & kMostValue);
		if (const auto tag = static_cast<std::uint8_t>(value >> 24); tag != kUsualTag) {
			body += " tag 0x" + hex(tag, 2);
		}
		body += "\n";
	}
	if (!named.empty()) {
		out += "\nnames {\n" + named + "\n}\n";
	}
	return out + "\n" + body;
}

std::optional<std::vector<std::byte>> compileVariables(const Mission &mission, Messages &messages) {
	std::vector<std::byte> out;
	const auto put = [&](std::uint32_t value) {
		for (int i = 0; i < 4; ++i) {
			out.push_back(static_cast<std::byte>(value >> (8 * i)));
		}
	};
	std::set<std::uint32_t> seen;
	for (const Form &form : mission.forms) {
		const auto &items = form.items;
		if (items.empty() || items[0].is("socom") || items[0].is("game") || items[0].is("base") || items[0].is("pin") || items[0].is("names")) {
			continue;
		}
		// variable NAME [again] = VALUE [tag T]
		const bool again = items.size() > 2 && items[2].is("again");
		const std::size_t equals = again ? 3 : 2;
		if (!items[0].is("variable") || items.size() < equals + 2 || !items[equals].is("=") || (items.size() != equals + 2 && items.size() != equals + 4) ||
			(items.size() == equals + 4 && !items[equals + 2].is("tag"))) {
			messages.error(form.place, "variable NAME = VALUE, then tag T where it is not 9; again after the name of one that comes again");
			continue;
		}
		std::uint32_t hash = 0;
		if (items[1].kind == Item::Kind::Hash) {
			hash = static_cast<std::uint32_t>(items[1].number);
		} else if (const auto found = mission.names.byText.find(items[1].text); items[1].kind == Item::Kind::Word && found != mission.names.byText.end()) {
			hash = found->second.hash;
		} else {
			messages.error(items[1].place, "a variable: a name, or a hash as #7A3F1C22");
			continue;
		}
		if (seen.insert(hash).second == again) {
			messages.error(items[1].place, again ? "again, of a variable that did not come before" : "a variable that came before: write again after its name");
		}
		const auto value = number(items[equals + 1], kMostValue, messages);
		const auto tag = items.size() == equals + 4 ? number(items[equals + 3], 0xFF, messages) : std::optional<std::uint32_t>(kUsualTag);
		put(hash);
		put(value.value_or(0) | tag.value_or(0) << 24);
	}
	if (messages.failed()) {
		return std::nullopt;
	}
	return out;
}

}  // namespace socom::dsl
