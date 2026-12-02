#include "dsl/actions.h"

#include <array>
#include <charconv>
#include <cstdio>

namespace socom::dsl {

namespace {

constexpr std::size_t kList = 0x14, kRecord = 100, kWords = kRecord / 4;

std::uint32_t word(std::span<const std::byte> bytes, std::size_t at) {
	return static_cast<std::uint32_t>(bytes[at]) | static_cast<std::uint32_t>(bytes[at + 1]) << 8 | static_cast<std::uint32_t>(bytes[at + 2]) << 16 |
		   static_cast<std::uint32_t>(bytes[at + 3]) << 24;
}

void add(std::vector<std::byte> &out, std::uint32_t value) {
	for (int i = 0; i < 4; ++i) {
		out.push_back(static_cast<std::byte>(value >> (8 * i)));
	}
}

std::string hex(std::uint32_t value) {
	std::array<char, 16> text{};
	std::snprintf(text.data(), text.size(), "0x%08X", value);
	return text.data();
}

}  // namespace

std::expected<Actions, std::string> readActions(std::span<const std::byte> entry) {
	if (entry.size() < kList) {
		return std::unexpected("shorter than its head");
	}
	const std::uint32_t end = word(entry, 4);
	if (word(entry, 0) != kList || word(entry, 8) != end || word(entry, 12) != 0 || end < kList || end > entry.size() || (end - kList) % 4 != 0) {
		return std::unexpected("its head");
	}
	const std::size_t count = (end - kList) / 4;
	if (entry.size() - end != kRecord * count) {
		return std::unexpected("records that do not fill it");
	}
	Actions out;
	out.head = word(entry, 0x10);
	for (std::size_t i = 0; i < count; ++i) {
		if (word(entry, kList + 4 * i) != end + kRecord * i) {
			return std::unexpected("records out of order");
		}
		std::vector<std::uint32_t> record;
		for (std::size_t k = 0; k < kWords; ++k) {
			record.push_back(word(entry, end + kRecord * i + 4 * k));
		}
		out.records.push_back(std::move(record));
	}
	return out;
}

std::vector<std::byte> writeActions(const Actions &actions) {
	std::vector<std::byte> out;
	const auto end = static_cast<std::uint32_t>(kList + 4 * actions.records.size());
	add(out, kList);
	add(out, end);
	add(out, end);
	add(out, 0);
	add(out, actions.head);
	for (std::size_t i = 0; i < actions.records.size(); ++i) {
		add(out, static_cast<std::uint32_t>(end + kRecord * i));
	}
	for (const auto &record : actions.records) {
		for (std::size_t k = 0; k < kWords; ++k) {
			add(out, k < record.size() ? record[k] : 0);
		}
	}
	return out;
}

std::string decompileActions(const Actions &actions, const std::string &game, const std::string &base, const Pin &pin) {
	std::string out = "socom-mission 1\ngame " + game + "\nbase \"" + base + "\"\npin " + pin.file + " " + pin.entry + " " + pin.type + " " + pin.hash + "\n\n";
	out += "head [" + hex(actions.head) + "]\n";
	for (const auto &record : actions.records) {
		out += "action [";
		for (std::size_t i = 0; i < record.size(); ++i) {
			out += (i == 0 ? "" : i % 8 == 0 ? "\n\t" : " ") + hex(record[i]);
		}
		out += "]\n";
	}
	return out;
}

std::optional<Actions> compileActions(const Mission &mission, Messages &messages) {
	Actions out;
	const auto words = [&](const Item &list) {
		std::vector<std::uint32_t> all;
		for (const auto &element : list.elements) {
			for (const Item &item : element) {
				std::uint64_t value = 0;
				const bool hexadecimal = item.text.starts_with("0x");
				const char *begin = item.text.data() + (hexadecimal ? 2 : 0), *end = item.text.data() + item.text.size();
				const auto [stop, error] = std::from_chars(begin, end, value, hexadecimal ? 16 : 10);
				if (item.kind != Item::Kind::Number || error != std::errc{} || stop != end || value > 0xFFFFFFFF) {
					messages.error(item.place, "a word: a whole number of 32 bits");
				}
				all.push_back(static_cast<std::uint32_t>(value));
			}
		}
		return all;
	};
	for (const Form &form : mission.forms) {
		const auto &items = form.items;
		if (items.empty() || items[0].is("socom") || items[0].is("game") || items[0].is("base") || items[0].is("pin") || items[0].is("names") || items[0].is("text")) {
			continue;
		}
		if (items.size() == 2 && items[1].kind == Item::Kind::List && items[0].is("head")) {
			const auto head = words(items[1]);
			if (head.size() != 1) {
				messages.error(items[1].place, "the head is one word");
			} else {
				out.head = head[0];
			}
		} else if (items.size() == 2 && items[1].kind == Item::Kind::List && items[0].is("action")) {
			out.records.push_back(words(items[1]));
			if (out.records.back().size() != kWords) {
				messages.error(items[1].place, "an action has 25 words");
			}
		} else {
			messages.error(form.place, "head [WORD], or action [25 words]");
		}
	}
	if (messages.failed()) {
		return std::nullopt;
	}
	return out;
}

}  // namespace socom::dsl
