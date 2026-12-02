#include "overrides/tables.h"

#include <algorithm>
#include <charconv>

#include "dsl/minl.h"

namespace socom::overrides {

namespace {

// LOCZ: a head of 90 bytes, the texts from 90, zero ended, then at the next 16 the table: rows of hash and place, by hash
// (docs/re/ui-text.md). These words of the head are worked out; the rest is kept.
constexpr std::size_t kTextsAt = 0x90, kTextBytes = 0x20, kTableAt = 0x28, kEnd = 0x2C, kEndAgain = 0x30, kTableBytes = 0x34, kTextBytesAgain = 0x80;
constexpr std::size_t kTableAlignment = 16;
// The longest text and value taken.
constexpr std::size_t kMostText = 1 << 16;
constexpr std::uint32_t kUsualTag = 0x09, kMostValue = 0xFFFFFF;

std::uint32_t get(std::span<const std::byte> bytes, std::size_t at) {
	return static_cast<std::uint32_t>(bytes[at]) | static_cast<std::uint32_t>(bytes[at + 1]) << 8 | static_cast<std::uint32_t>(bytes[at + 2]) << 16 |
		   static_cast<std::uint32_t>(bytes[at + 3]) << 24;
}

void put(std::vector<std::byte> &bytes, std::size_t at, std::uint32_t value) {
	for (std::size_t i = 0; i < 4; ++i) {
		bytes[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

void add(std::vector<std::byte> &bytes, std::uint32_t value) {
	bytes.resize(bytes.size() + 4);
	put(bytes, bytes.size() - 4, value);
}

std::string hex(std::uint32_t value) {
	std::string out(8, '0');
	for (int i = 7; i >= 0; --i, value >>= 4) {
		out[static_cast<std::size_t>(i)] = "0123456789ABCDEF"[value & 15];
	}
	return out;
}

std::expected<std::vector<std::byte>, std::string> texts(std::span<const std::byte> entry, const std::map<std::uint32_t, std::string> &keys) {
	if (entry.size() < kTextsAt) {
		return std::unexpected("LOCZ: shorter than its head");
	}
	const std::size_t tableAt = get(entry, kTableAt), tableBytes = get(entry, kTableBytes);
	if (tableAt < kTextsAt || tableAt > entry.size() || tableBytes > entry.size() - tableAt || tableBytes % 8 != 0) {
		return std::unexpected("LOCZ: its table is outside it");
	}
	// The texts in the order of their places, each by its key.
	std::vector<std::pair<std::size_t, std::uint32_t>> order;
	for (std::size_t row = tableAt; row < tableAt + tableBytes; row += 8) {
		order.emplace_back(get(entry, row + 4), get(entry, row));
	}
	std::ranges::sort(order);
	std::vector<std::pair<std::uint32_t, std::string>> all;
	for (const auto &[at, key] : order) {
		if (at < kTextsAt || at >= tableAt) {
			return std::unexpected("LOCZ: a text outside its texts");
		}
		const auto end = std::find(entry.begin() + static_cast<std::ptrdiff_t>(at), entry.begin() + static_cast<std::ptrdiff_t>(tableAt), std::byte{0});
		if (end == entry.begin() + static_cast<std::ptrdiff_t>(tableAt)) {
			return std::unexpected("LOCZ: a text that does not end");
		}
		std::string text;
		std::transform(entry.begin() + static_cast<std::ptrdiff_t>(at), end, std::back_inserter(text), [](std::byte b) { return static_cast<char>(b); });
		all.emplace_back(key, std::move(text));
	}
	for (const auto &[key, text] : keys) {
		if (text.size() > kMostText || text.contains('\0')) {
			return std::unexpected(hex(key) + ".txt: a text of at most 64 KiB, without a zero byte");
		}
		const auto found = std::ranges::find(all, key, &std::pair<std::uint32_t, std::string>::first);
		if (found != all.end()) {
			found->second = text;
		} else {
			all.emplace_back(key, text);
		}
	}
	std::vector<std::byte> out(entry.begin(), entry.begin() + kTextsAt);
	std::vector<std::pair<std::uint32_t, std::uint32_t>> rows;
	for (const auto &[key, text] : all) {
		rows.emplace_back(key, static_cast<std::uint32_t>(out.size()));
		std::ranges::transform(text, std::back_inserter(out), [](char c) { return static_cast<std::byte>(c); });
		out.push_back(std::byte{0});
	}
	const auto textBytes = static_cast<std::uint32_t>(out.size() - kTextsAt);
	out.resize((out.size() + kTableAlignment - 1) / kTableAlignment * kTableAlignment);
	const auto table = static_cast<std::uint32_t>(out.size());
	std::ranges::sort(rows);
	for (const auto &[key, at] : rows) {
		add(out, key);
		add(out, at);
	}
	put(out, kTextBytes, textBytes);
	put(out, kTableAt, table);
	put(out, kEnd, static_cast<std::uint32_t>(out.size()));
	put(out, kEndAgain, static_cast<std::uint32_t>(out.size()));
	put(out, kTableBytes, static_cast<std::uint32_t>(out.size() - table));
	put(out, kTextBytesAgain, textBytes);
	return out;
}

std::expected<std::uint32_t, std::string> number(std::string_view text, std::uint32_t most) {
	std::uint32_t value = 0;
	const bool hexadecimal = text.starts_with("0x");
	const char *begin = text.data() + (hexadecimal ? 2 : 0), *end = text.data() + text.size();
	const auto [stop, error] = std::from_chars(begin, end, value, hexadecimal ? 16 : 10);
	if (error != std::errc{} || stop != end || begin == end || value > most) {
		return std::unexpected("not a whole number up to " + std::to_string(most));
	}
	return value;
}

std::expected<std::vector<std::byte>, std::string> values(std::span<const std::byte> entry, const std::map<std::uint32_t, std::string> &keys) {
	if (entry.size() % 8 != 0) {
		return std::unexpected("VALV: not of 8-byte records");
	}
	std::vector<std::byte> out(entry.begin(), entry.end());
	for (const auto &[key, text] : keys) {
		// VALUE, or VALUE tag T; a line end after it is no matter.
		std::string_view rest = text;
		while (!rest.empty() && (rest.back() == '\n' || rest.back() == '\r' || rest.back() == ' ')) {
			rest.remove_suffix(1);
		}
		const std::size_t space = rest.find(' ');
		const auto value = number(rest.substr(0, space), kMostValue);
		auto tag = std::expected<std::uint32_t, std::string>(kUsualTag);
		if (space != std::string_view::npos) {
			const std::string_view after = rest.substr(space + 1);
			tag = after.starts_with("tag ") ? number(after.substr(4), 0xFF) : std::unexpected(std::string("VALUE, or VALUE tag T"));
		}
		if (!value || !tag) {
			return std::unexpected(hex(key) + ".txt: " + (!value ? value.error() : tag.error()));
		}
		// Every record of the key takes it, as the game may read any of them.
		bool found = false;
		for (std::size_t at = 0; at < out.size(); at += 8) {
			if (get(out, at) == key) {
				put(out, at + 4, *value | *tag << 24);
				found = true;
			}
		}
		if (!found) {
			add(out, key);
			add(out, *value | *tag << 24);
		}
	}
	return out;
}

std::expected<std::vector<std::byte>, std::string> missions(std::span<const std::byte> entry, const std::map<std::uint32_t, std::string> &keys) {
	auto minl = dsl::readMinl(entry);
	if (!minl) {
		return std::unexpected("MINl: " + minl.error());
	}
	for (const auto &[key, text] : keys) {
		const auto record = std::ranges::find(minl->records, key, [](const dsl::MinlRecord &one) { return dsl::nameOf(one); });
		if (record == minl->records.end() || !record->mission) {
			return std::unexpected(hex(key) + ".MSNd: the list has no mission of that name to replace");
		}
		auto mission = dsl::readMsnd(std::as_bytes(std::span(text)));
		if (!mission) {
			return std::unexpected(hex(key) + ".MSNd: " + mission.error());
		}
		record->mission = std::move(*mission);
	}
	return dsl::writeMinl(*minl);
}

}  // namespace

bool isTable(std::string_view type) { return type == "LOCZ" || type == "VALV" || type == "MINl"; }

std::expected<std::uint32_t, std::string> tableKey(std::string_view type, std::string_view file) {
	const std::string_view suffix = type == "MINl" ? ".MSNd" : ".txt";
	if (file.size() != 8 + suffix.size() || !file.ends_with(suffix)) {
		return std::unexpected(std::string(file) + ": a key is named as its hash, eight hexadecimal digits, and " + std::string(suffix));
	}
	std::uint32_t key = 0;
	const auto [end, error] = std::from_chars(file.data(), file.data() + 8, key, 16);
	if (error != std::errc{} || end != file.data() + 8) {
		return std::unexpected(std::string(file) + ": a key is named as its hash, eight hexadecimal digits, and .txt");
	}
	return key;
}

std::expected<std::vector<std::byte>, std::string> putKeys(std::string_view type, std::span<const std::byte> entry, const std::map<std::uint32_t, std::string> &keys) {
	if (type == "LOCZ") {
		return texts(entry, keys);
	}
	if (type == "VALV") {
		return values(entry, keys);
	}
	if (type == "MINl") {
		return missions(entry, keys);
	}
	return std::unexpected(std::string(type) + " is no table");
}

}  // namespace socom::overrides
