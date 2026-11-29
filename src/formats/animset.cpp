#include "formats/animset.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <string>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

constexpr std::size_t kHeader = 0x80;
constexpr std::size_t kUses = 0x18, kActions = 0x40, kStyles = 0x54;  // where the header has each table
constexpr std::size_t kKind = 16, kBucket = 12, kNode = 16, kRecord = 16, kStyle = 4, kChoice = 8;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "animation set: " + what}; }

std::uint32_t byteAt(std::span<const std::byte> bytes, std::size_t at) { return std::to_integer<std::uint32_t>(bytes[at]); }

// Whether count things of a size fit into the entry from at.
bool fits(std::span<const std::byte> entry, std::size_t at, std::size_t count, std::size_t size) {
	return at <= entry.size() && count <= (entry.size() - at) / size;
}

std::expected<std::map<std::uint32_t, std::uint32_t>, Error> readTable(std::span<const std::byte> entry, std::size_t header, const char *what) {
	const std::size_t at = le32(entry, header), buckets = le32(entry, header + 4), nodes = le32(entry, header + 8);
	if (!fits(entry, at + kBucket * buckets, nodes, kNode)) {
		return std::unexpected(corrupt(std::string(what) + " outside the entry"));
	}
	std::map<std::uint32_t, std::uint32_t> out;
	for (std::size_t i = 0; i < nodes; ++i) {
		const std::size_t node = at + kBucket * buckets + kNode * i;
		if (!out.try_emplace(le32(entry, node + 8), le32(entry, node + 12)).second) {
			return std::unexpected(corrupt(std::string(what) + " has a key twice"));
		}
	}
	return out;
}

// Reads the styles of a record. budget is how many more bytes of styles the entry may have: hostile records could
// share theirs, and so ask for far more memory than the entry has.
std::expected<std::vector<AnimationSet::Style>, Error> readStyles(std::span<const std::byte> entry, std::size_t at, std::size_t count,
																  std::size_t styles, std::size_t &budget) {
	std::vector<AnimationSet::Style> out;
	for (std::size_t i = 0; i < count; ++i) {
		if (!fits(entry, at, 1, kStyle)) {
			return std::unexpected(corrupt("style outside the entry"));
		}
		AnimationSet::Style style{byteAt(entry, at), {}};
		const std::size_t choices = byteAt(entry, at + 2);
		at += kStyle;
		if (style.number >= styles || std::ranges::contains(out, style.number, &AnimationSet::Style::number)) {
			return std::unexpected(corrupt("style number"));
		}
		if (choices == 0 || !fits(entry, at, choices, kChoice)) {
			return std::unexpected(corrupt("choices"));
		}
		if (kStyle + kChoice * choices > budget) {
			return std::unexpected(corrupt("styles shared by records"));
		}
		budget -= kStyle + kChoice * choices;
		for (std::size_t k = 0; k < choices; ++k, at += kChoice) {
			const float weight = std::bit_cast<float>(le32(entry, at + 4));
			if (!std::isfinite(weight) || weight <= 0) {
				return std::unexpected(corrupt("weight"));
			}
			style.choices.push_back({le32(entry, at) & 0xFFFF, weight});
		}
		out.push_back(std::move(style));
	}
	return out;
}

}  // namespace

const AnimationSet::Record *AnimationSet::find(std::uint32_t kind, std::uint32_t action) const {
	const auto number = actions.find(action);
	const auto use = number == actions.end() ? uses.end() : uses.find({kind, number->second});
	return use == uses.end() ? nullptr : &records[use->second];
}

std::vector<AnimationSet::Choice> AnimationSet::choices(const Record &record, std::uint32_t style) const {
	if (record.styles.empty()) {
		return {{record.clip, 1}};
	}
	const auto number = styles.find(style);
	const auto found = number == styles.end() ? record.styles.end() : std::ranges::find(record.styles, number->second, &Style::number);
	return found == record.styles.end() ? record.styles.front().choices : found->choices;
}

std::uint32_t pick(std::span<const AnimationSet::Choice> choices, float roll) {
	float all = 0;
	for (const auto &choice : choices) {
		all += choice.weight;
	}
	float left = roll * all;
	for (const auto &choice : choices) {
		left -= choice.weight;
		if (left < 0) {
			return choice.clip;
		}
	}
	return choices.back().clip;  // a roll of 1, or rounding
}

std::expected<AnimationSet, Error> parseAnimationSet(std::span<const std::byte> entry) {
	if (entry.size() < kHeader) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	AnimationSet set;
	const std::size_t first = le32(entry, 0), last = le32(entry, 4);
	if (first > last || last > entry.size() || (last - first) % kKind != 0) {
		return std::unexpected(corrupt("list of kinds"));
	}
	for (std::size_t at = first; at < last; at += kKind) {
		set.kinds.push_back(le32(entry, at));
	}
	auto uses = readTable(entry, kUses, "table of uses");
	auto actions = readTable(entry, kActions, "table of actions");
	auto styles = readTable(entry, kStyles, "table of styles");
	for (const auto *table : {&uses, &actions, &styles}) {
		if (!*table) {
			return std::unexpected(table->error());
		}
	}
	set.actions = std::move(*actions);
	set.styles = std::move(*styles);
	std::map<std::uint32_t, std::size_t> places;  // of records read, by offset
	std::size_t budget = entry.size();
	for (const auto &[key, at] : *uses) {
		const std::uint32_t kind = key & 0xFFFF;
		if (kind >= set.kinds.size()) {
			return std::unexpected(corrupt("kind of a use"));
		}
		const auto [place, isNew] = places.try_emplace(at, set.records.size());
		if (isNew) {
			if (!fits(entry, at, 1, kRecord)) {
				return std::unexpected(corrupt("record outside the entry"));
			}
			AnimationSet::Record record{le32(entry, at + 4) & 0xFFFF, {}};
			if (const std::size_t list = le32(entry, at); list != 0) {
				auto read = readStyles(entry, list, le32(entry, at + 12) & 0x7F, set.styles.size(), budget);
				if (!read) {
					return std::unexpected(read.error());
				}
				record.styles = std::move(*read);
			}
			set.records.push_back(std::move(record));
		}
		set.uses.emplace(std::pair{kind, key >> 16}, place->second);
	}
	return set;
}

}  // namespace socom::formats
