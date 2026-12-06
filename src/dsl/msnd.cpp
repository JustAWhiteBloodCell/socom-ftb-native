#include "dsl/msnd.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <set>

#include "formats/names.h"

namespace socom::dsl {

namespace {

constexpr std::size_t kHead = 0x90, kTable = 0x1C, kSections = 7;
// Per section: the size of a record, and where its vectors are, those that hold vectors marked.
struct Layout {
	std::uint32_t size;
	std::vector<std::pair<std::uint32_t, bool>> vectors;
	std::vector<std::uint32_t> order;  // in which their data follows
};
const std::array<Layout, kSections> &layouts() {
	static const std::array<Layout, kSections> kAll{{
		{0x8C, {{0x30, false}, {0x40, false}, {0x50, false}, {0x60, false}}, {0x30, 0x40, 0x50, 0x60}},
		{0xA0, {{0x48, false}, {0x60, true}, {0x84, false}}, {0x48, 0x60, 0x84}},
		{0xF0, {{0x04, false}, {0x54, false}, {0xBC, false}, {0xD8, false}}, {0xBC, 0x54, 0x04, 0xD8}},
		{0x44, {{0x10, true}}, {0x10}},
		{0x100, {{0x30, false}}, {0x30}},
		{0x18, {{0x04, false}}, {0x04}},
		{0x38, {{0x04, false}, {0x14, false}, {0x24, false}}, {0x04, 0x14, 0x24}},
	}};
	return kAll;
}

std::optional<std::uint32_t> word(std::span<const std::byte> bytes, std::size_t at) {
	if (at > bytes.size() || bytes.size() - at < 4) {
		return std::nullopt;
	}
	return static_cast<std::uint32_t>(bytes[at]) | static_cast<std::uint32_t>(bytes[at + 1]) << 8 | static_cast<std::uint32_t>(bytes[at + 2]) << 16 |
		   static_cast<std::uint32_t>(bytes[at + 3]) << 24;
}

// A vector at a place: begin, end, end again, size; its words, or the vectors it holds.
std::expected<MsndVector, std::string> vectorAt(std::span<const std::byte> bytes, std::size_t at, bool deep, std::size_t depth, std::uint32_t base) {
	auto begin = word(bytes, at), end = word(bytes, at + 4), again = word(bytes, at + 8);
	const auto size = word(bytes, at + 12);
	// An empty one may be all zeros, whatever the base.
	if (begin && end && again && (*begin != 0 || *end != 0 || *again != 0)) {
		if (*begin < base || *end < base || *again < base) {
			return std::unexpected("a vector before the entry at " + std::to_string(at));
		}
		*begin -= base;
		*end -= base;
		*again -= base;
	}
	if (!begin || !end || !again || !size || *begin > *end || *end != *again || *end > bytes.size() || (*end - *begin) % 4 != 0 || depth > 1) {
		return std::unexpected("not a vector at " + std::to_string(at));
	}
	MsndVector out;
	std::uint64_t inside = *end - *begin;
	if (deep) {
		if ((*end - *begin) % 16 != 0) {
			return std::unexpected("a vector of vectors at " + std::to_string(at));
		}
		out.inner.emplace();
		for (std::size_t item = *begin; item < *end; item += 16) {
			auto one = vectorAt(bytes, item, false, depth + 1, base);
			if (!one) {
				return std::unexpected(one.error());
			}
			inside += 4 * one->words.size();
			out.inner->push_back(std::move(one->words));
		}
	} else {
		for (std::size_t i = *begin; i < *end; i += 4) {
			out.words.push_back(*word(bytes, i));
		}
	}
	if (*size != inside) {
		return std::unexpected("the size of a vector at " + std::to_string(at));
	}
	return out;
}

class Writer {
public:
	std::size_t size() const { return bytes_.size(); }
	void add(std::uint32_t value) {
		for (int i = 0; i < 4; ++i) {
			bytes_.push_back(static_cast<std::byte>(value >> (8 * i)));
		}
	}
	void put(std::size_t at, std::uint32_t value) {
		for (std::size_t i = 0; i < 4; ++i) {
			bytes_[at + i] = static_cast<std::byte>(value >> (8 * i));
		}
	}
	explicit Writer(std::uint32_t base) : base_(base) {}
	void quad(std::size_t at, std::size_t begin, std::size_t end, std::size_t size) {
		begin += base_;
		end += base_;
		put(at, static_cast<std::uint32_t>(begin));
		put(at + 4, static_cast<std::uint32_t>(end));
		put(at + 8, static_cast<std::uint32_t>(end));
		put(at + 12, static_cast<std::uint32_t>(size));
	}
	// A vector's data at the end; the vector itself at holder. Its size with what it holds.
	std::size_t vector(const MsndVector &vector, std::size_t holder) {
		const std::size_t begin = size();
		if (!vector.inner) {
			for (const std::uint32_t one : vector.words) {
				add(one);
			}
			quad(holder, begin, size(), size() - begin);
			return size() - begin;
		}
		bytes_.resize(bytes_.size() + 16 * vector.inner->size());
		const std::size_t end = size();
		std::size_t total = end - begin;
		for (std::size_t i = 0; i < vector.inner->size(); ++i) {
			total += this->vector(MsndVector{(*vector.inner)[i], std::nullopt}, begin + 16 * i);
		}
		quad(holder, begin, end, total);
		return total;
	}
	std::vector<std::byte> take() { return std::move(bytes_); }

private:
	std::vector<std::byte> bytes_;
	std::uint32_t base_ = 0;
};

std::string hex(std::uint32_t value) {
	std::array<char, 16> text{};
	std::snprintf(text.data(), text.size(), "0x%08X", value);
	return text.data();
}

std::string list(const std::vector<std::uint32_t> &words, int depth) {
	std::string out = "[";
	for (std::size_t i = 0; i < words.size(); ++i) {
		out += (i == 0 ? "" : i % 8 == 0 ? "\n" + std::string(static_cast<std::size_t>(depth + 1), '\t') : " ") + hex(words[i]);
	}
	return out + "]";
}

// Fields that have a name in source, by section and place; docs/re/gameplay-missions.md says what they are.
enum class Shape { Hash, Pair, Halves, Type, Rank, Count };
struct Field {
	std::size_t section;
	std::uint32_t offset;
	std::string_view word;
	Shape shape;
};
constexpr std::array<Field, 12> kFields{{
	{1, 0x00, "tasks", Shape::Pair},    // how many of its tasks are in a run: at least, and so many more at most
	{1, 0x30, "state", Shape::Hash},    // its variable: 1 done, 2 failed
	{1, 0x34, "doable", Shape::Hash},   // 1 when it can be done
	{1, 0x38, "active", Shape::Hash},   // makes it active
	{1, 0x44, "rank", Shape::Rank},     // bit 0 secondary, bit 4 bonus
	{1, 0x80, "earns", Shape::Halves},  // command equity, local influence
	{2, 0x00, "earns", Shape::Halves},
	{2, 0x44, "worth", Shape::Halves},  // what its person is worth
	{2, 0x78, "type", Shape::Type},     // its kind in the low five bits
	{2, 0x7C, "node", Shape::Hash},     // of kinds 5 to 8, where it is done
	{3, 0x04, "pick", Shape::Count},    // how many of its groups are in a run
	{4, 0x04, "name", Shape::Hash},
}};
constexpr std::uint32_t kSecondary = 0x1, kBonus = 0x10, kTypeBits = 0x1F;

// The sections and records that are known, by name; the others are section N { record { ... } }.
constexpr std::array<std::string_view, kSections> kSectionWords{"", "objectives", "tasks", "areas", "groups", "", ""};
constexpr std::array<std::string_view, kSections> kRecordWords{"", "objective", "task", "area", "group", "", ""};

// Vectors that are known, by name: their words are numbers of records, or hashes.
struct NamedVector {
	std::size_t section;
	std::uint32_t offset;
	std::string_view word;
	bool hashes;
	std::size_t of = 0;  // the section whose records it numbers, which a source may name instead; 0 for none
};
constexpr std::array<NamedVector, 5> kVectors{{
	{1, 0x60, "needs", false, 2},   // sets of task numbers, all of which must be done
	{1, 0x84, "follows", true},     // the objectives that come first, by their variable
	{2, 0x54, "regions", false},    // of kind 12, of the maps (AIMm)
	{2, 0xD8, "areas", false, 3},   // of kind 11
	{3, 0x10, "groups", false, 4},  // sets of group numbers
}};

const NamedVector *vectorNamed(std::size_t section, std::uint32_t offset) {
	const auto found = std::ranges::find_if(kVectors, [&](const NamedVector &v) { return v.section == section && v.offset == offset; });
	return found == kVectors.end() ? nullptr : &*found;
}

// The kinds of task by what they ask (docs/re/gameplay-missions.md, Kinds of task); 4, 9 and 10 are on no disc.
constexpr std::array<std::pair<std::uint32_t, std::string_view>, 10> kKinds{{
	{0, "script"},
	{1, "kill"},
	{2, "capture"},
	{3, "restrain"},
	{5, "collect"},
	{6, "photograph"},
	{7, "destroy"},
	{8, "demolish"},
	{11, "eliminate"},
	{12, "reach"},
}};

const Field *fieldAt(std::size_t section, std::uint32_t offset) {
	const auto found = std::ranges::find_if(kFields, [&](const Field &f) { return f.section == section && f.offset == offset; });
	return found == kFields.end() ? nullptr : &*found;
}

}  // namespace

std::expected<Msnd, std::string> readMsnd(std::span<const std::byte> entry, std::uint32_t base) {
	if (entry.size() < kHead) {
		return std::unexpected("shorter than its head");
	}
	Msnd out;
	for (std::size_t i = 0; i < out.head.size(); ++i) {
		out.head[i] = *word(entry, 4 * i);
	}
	out.afterTable = *word(entry, kTable + 16 * kSections);
	std::size_t at = kHead;
	for (std::size_t number = 0; number < kSections; ++number) {
		const Layout &layout = layouts()[number];
		const auto begin = *word(entry, kTable + 16 * number) - base, end = *word(entry, kTable + 16 * number + 4) - base,
				   again = *word(entry, kTable + 16 * number + 8) - base, size = *word(entry, kTable + 16 * number + 12);
		if (begin != at || end != again || end < begin || (end - begin) % layout.size != 0 || end > entry.size() || size > entry.size() - begin) {
			return std::unexpected("section " + std::to_string(number));
		}
		for (std::size_t place = begin; place < end; place += layout.size) {
			MsndRecord record;
			for (std::size_t i = 0; i < layout.size; i += 4) {
				record.words.push_back(*word(entry, place + i));
			}
			for (const auto &[offset, deep] : layout.vectors) {
				auto vector = vectorAt(entry, place + offset, deep, 0, base);
				if (!vector) {
					return std::unexpected(vector.error());
				}
				record.vectors.emplace(offset, std::move(*vector));
				std::fill_n(record.words.begin() + offset / 4, 4, 0u);
			}
			out.sections[number].push_back(std::move(record));
		}
		at = begin + size;
	}
	if (at != entry.size()) {
		return std::unexpected("the last section does not reach the end");
	}
	return out;
}

std::vector<std::byte> writeMsnd(const Msnd &msnd, std::uint32_t base) {
	Writer out(base);
	for (const std::uint32_t one : msnd.head) {
		out.add(one);
	}
	for (std::size_t i = 0; i < 4 * kSections; ++i) {
		out.add(0);
	}
	out.add(msnd.afterTable);
	for (std::size_t number = 0; number < kSections; ++number) {
		const Layout &layout = layouts()[number];
		const std::size_t begin = out.size();
		for (const MsndRecord &record : msnd.sections[number]) {
			for (std::size_t i = 0; i < layout.size / 4; ++i) {
				out.add(i < record.words.size() ? record.words[i] : 0);
			}
		}
		const std::size_t end = out.size();
		for (std::size_t index = 0; index < msnd.sections[number].size(); ++index) {
			const MsndRecord &record = msnd.sections[number][index];
			for (const std::uint32_t offset : layout.order) {
				const auto found = record.vectors.find(offset);
				const bool deep = std::ranges::find(layout.vectors, std::pair{offset, true}) != layout.vectors.end();
				const MsndVector empty{{}, deep ? std::optional(std::vector<std::vector<std::uint32_t>>{}) : std::nullopt};
				out.vector(found != record.vectors.end() ? found->second : empty, begin + index * layout.size + offset);
			}
		}
		out.quad(kTable + 16 * number, begin, end, out.size() - begin);
	}
	return out.take();
}

std::string decompileMsnd(const Msnd &msnd, const std::string &game, const std::string &base, const Pin &pin, const std::map<std::uint32_t, std::string> &known,
						  const std::map<std::uint32_t, std::string> &regions) {
	std::set<std::string> used;
	const auto name = [&](std::uint32_t hash) {
		// A true name stands alone in the names block; a label says its hash there.
		if (const auto found = known.find(hash); found != known.end()) {
			std::array<char, 16> text{};
			std::snprintf(text.data(), text.size(), " = #%08X", hash);
			used.insert(formats::nameHash(found->second) == hash ? found->second : found->second + text.data());
			return found->second;
		}
		std::array<char, 16> text{};
		std::snprintf(text.data(), text.size(), "#%08X", hash);
		return std::string(text.data());
	};
	const auto value = [&](const Field &field, std::uint32_t word) -> std::string {
		const auto half = [](std::uint32_t w, int shift) { return static_cast<std::int16_t>(static_cast<std::uint16_t>(w >> shift)); };
		switch (field.shape) {
		case Shape::Hash: return name(word);
		case Shape::Pair: return "(" + std::to_string(word & 0xFFFF) + ", " + std::to_string(word >> 16) + ")";
		case Shape::Halves: return "(" + std::to_string(half(word, 0)) + ", " + std::to_string(half(word, 16)) + ")";
		case Shape::Type: {
			const auto kind = std::ranges::find(kKinds, word & kTypeBits, &std::pair<std::uint32_t, std::string_view>::first);
			return (kind != kKinds.end() ? std::string(kind->second) : std::to_string(word & kTypeBits)) + " rest " + hex(word & ~kTypeBits);
		}
		case Shape::Count: return std::to_string(word);
		case Shape::Rank: {
			const std::uint32_t rank = word & (kSecondary | kBonus);
			const std::string named = rank == 0 ? "primary" : rank == kSecondary ? "secondary" : rank == kBonus ? "bonus" : "secondary bonus";
			return named + ((word & ~(kSecondary | kBonus)) != 0 ? " rest " + hex(word & ~(kSecondary | kBonus)) : "");
		}
		}
		return {};
	};
	const auto items = [&](const NamedVector &named, const std::vector<std::uint32_t> &words, int depth) {
		std::string out = "[";
		for (std::size_t i = 0; i < words.size(); ++i) {
			const auto region = named.word == "regions" ? regions.find(words[i]) : regions.end();
			out += (i == 0 ? "" : i % 8 == 0 ? "\n" + std::string(static_cast<std::size_t>(depth + 1), '\t') : " ") +
				   (region != regions.end() ? "\"" + region->second + "\"" : named.hashes ? name(words[i]) : std::to_string(words[i]));
		}
		return out + "]";
	};
	std::string body = "head " + list(std::vector<std::uint32_t>(msnd.head.begin(), msnd.head.end()), 0) + "\nafter " + list({msnd.afterTable}, 0) + "\n";
	for (std::size_t number = 0; number < kSections; ++number) {
		body += kSectionWords[number].empty() ? "\nsection " + std::to_string(number) + " {\n" : "\n" + std::string(kSectionWords[number]) + " {\n";
		for (const MsndRecord &record : msnd.sections[number]) {
			// The words, with _ where a field has its own line.
			std::string words = "[", fields;
			for (std::size_t i = 0; i < record.words.size(); ++i) {
				words += i == 0 ? "" : i % 8 == 0 ? "\n\t\t\t" : " ";
				if (const Field *field = fieldAt(number, static_cast<std::uint32_t>(4 * i))) {
					words += "_";
					fields += "\t\t" + std::string(field->word) + " " + value(*field, record.words[i]) + "\n";
				} else {
					words += hex(record.words[i]);
				}
			}
			body += "\t" + std::string(kRecordWords[number].empty() ? "record" : kRecordWords[number]) + " {\n\t\twords " + words + "]\n" + fields;
			for (const auto &[offset, vector] : record.vectors) {
				std::array<char, 8> place{};
				std::snprintf(place.data(), place.size(), "0x%02X", offset);
				if (const NamedVector *named = vectorNamed(number, offset); named != nullptr && !vector.inner) {
					body += "\t\t" + std::string(named->word) + " " + items(*named, vector.words, 2) + "\n";
				} else if (named != nullptr) {
					body += "\t\t" + std::string(named->word) + " [";
					for (std::size_t i = 0; i < vector.inner->size(); ++i) {
						body += (i == 0 ? "" : ",\n\t\t\t") + items(*named, (*vector.inner)[i], 3);
					}
					body += "]\n";
				} else if (!vector.inner) {
					body += std::string("\t\tat ") + place.data() + " " + list(vector.words, 2) + "\n";
				} else {
					body += std::string("\t\tat ") + place.data() + " [";
					for (std::size_t i = 0; i < vector.inner->size(); ++i) {
						body += (i == 0 ? "" : ",\n\t\t\t") + list((*vector.inner)[i], 3);
					}
					body += "]\n";
				}
			}
			body += "\t}\n";
		}
		body += "}\n";
	}
	std::string out = "socom-mission 1\ngame " + game + "\nbase \"" + base + "\"\npin " + pin.file + " " + pin.entry + " " + pin.type + " " + pin.hash + "\n\n";
	if (!used.empty()) {
		out += "names {\n";
		std::size_t i = 0;
		for (const std::string &one : used) {
			out += (i % 8 == 0 ? "\t" : " ") + one;
			++i;
			out += std::string(i < used.size() ? "," : "") + (i % 8 == 0 || i == used.size() ? "\n" : "");
		}
		out += "}\n\n";
	}
	return out + body;
}

namespace {

class Reader {
public:
	Reader(const Mission &mission, Messages &messages, const std::map<std::uint32_t, std::string> &regions) : mission_(mission), messages_(messages), regions_(regions) {}

	std::optional<std::uint32_t> hash(const Item &item) {
		if (item.kind == Item::Kind::Hash) {
			return static_cast<std::uint32_t>(item.number);
		}
		if (const auto found = mission_.names.byText.find(item.text); item.kind == Item::Kind::Word && found != mission_.names.byText.end()) {
			return found->second.hash;
		}
		messages_.error(item.place, "a name, or a hash as #7A3F1C22");
		return std::nullopt;
	}

	std::optional<std::int64_t> whole(const Item &item, std::int64_t least, std::int64_t most) {
		std::int64_t value = 0;
		const bool hexadecimal = item.text.starts_with("0x");
		const char *begin = item.text.data() + (hexadecimal ? 2 : 0), *end = item.text.data() + item.text.size();
		const auto [stop, error] = std::from_chars(begin, end, value, hexadecimal ? 16 : 10);
		if (item.kind != Item::Kind::Number || error != std::errc{} || stop != end || value < least || value > most) {
			messages_.error(item.place, "a whole number from " + std::to_string(least) + " to " + std::to_string(most));
			return std::nullopt;
		}
		return value;
	}

	// The two numbers of a tuple, each in its range.
	std::optional<std::pair<std::int64_t, std::int64_t>> two(const Item &item, std::int64_t least, std::int64_t most) {
		if (item.kind != Item::Kind::Tuple || item.elements.size() != 2 || item.elements[0].size() != 1 || item.elements[1].size() != 1) {
			messages_.error(item.place, "two numbers, as (5, -10)");
			return std::nullopt;
		}
		const auto a = whole(item.elements[0][0], least, most), b = whole(item.elements[1][0], least, most);
		return a && b ? std::optional(std::pair{*a, *b}) : std::nullopt;
	}

	// A field's line: its word, then its value as decompileMsnd writes it.
	std::optional<std::uint32_t> field(const Field &field, const std::vector<Item> &items) {
		const auto rest = [&](std::size_t at, std::uint32_t mask) -> std::optional<std::uint32_t> {
			if (at == items.size()) {
				return 0;
			}
			if (at + 2 != items.size() || !items[at].is("rest")) {
				messages_.error(items[at].place, "then nothing, or rest and the other bits");
				return std::nullopt;
			}
			const auto value = whole(items[at + 1], 0, 0xFFFFFFFF);
			if (value && (static_cast<std::uint32_t>(*value) & mask) != 0) {
				messages_.error(items[at + 1].place, "the rest has none of the field's own bits");
			}
			return value ? std::optional(static_cast<std::uint32_t>(*value)) : std::nullopt;
		};
		switch (field.shape) {
		case Shape::Hash:
			return items.size() == 2 ? hash(items[1]) : std::nullopt;
		case Shape::Count: {
			const auto value = items.size() == 2 ? whole(items[1], 0, 0xFFFFFFFF) : std::nullopt;
			return value ? std::optional(static_cast<std::uint32_t>(*value)) : std::nullopt;
		}
		case Shape::Pair: {
			const auto pair = items.size() == 2 ? two(items[1], 0, 0xFFFF) : std::nullopt;
			return pair ? std::optional(static_cast<std::uint32_t>(pair->first | pair->second << 16)) : std::nullopt;
		}
		case Shape::Halves: {
			const auto pair = items.size() == 2 ? two(items[1], -32768, 32767) : std::nullopt;
			return pair ? std::optional(static_cast<std::uint32_t>(static_cast<std::uint16_t>(pair->first) | static_cast<std::uint32_t>(static_cast<std::uint16_t>(pair->second)) << 16)) : std::nullopt;
		}
		case Shape::Type: {
			const auto kind = items.size() >= 2 ? std::ranges::find_if(kKinds, [&](const auto &k) { return items[1].is(k.second); }) : kKinds.end();
			const auto type = kind != kKinds.end() ? std::optional<std::int64_t>(kind->first) : items.size() >= 2 ? whole(items[1], 0, kTypeBits) : std::nullopt;
			const auto other = rest(2, kTypeBits);
			return type && other ? std::optional(static_cast<std::uint32_t>(*type) | *other) : std::nullopt;
		}
		case Shape::Rank: {
			std::size_t at = 1;
			std::uint32_t rank = 0;
			if (at < items.size() && items[at].is("primary")) {
				++at;
			} else {
				while (at < items.size() && (items[at].is("secondary") || items[at].is("bonus"))) {
					rank |= items[at].is("secondary") ? kSecondary : kBonus;
					++at;
				}
				if (at == 1) {
					messages_.error(items[0].place, "rank primary, secondary, bonus, or secondary bonus");
					return std::nullopt;
				}
			}
			const auto other = rest(at, kSecondary | kBonus);
			return other ? std::optional(rank | *other) : std::nullopt;
		}
		}
		return std::nullopt;
	}

	std::optional<std::uint32_t> number(const Item &item) {
		std::uint64_t value = 0;
		const std::string &text = item.text;
		const bool hexadecimal = text.starts_with("0x");
		const char *begin = text.data() + (hexadecimal ? 2 : 0), *end = text.data() + text.size();
		const auto [stop, error] = std::from_chars(begin, end, value, hexadecimal ? 16 : 10);
		if (item.kind != Item::Kind::Number || error != std::errc{} || stop != end || value > 0xFFFFFFFF) {
			messages_.error(item.place, "a word: a whole number of 32 bits, as 12 or 0x0000001E");
			return std::nullopt;
		}
		return static_cast<std::uint32_t>(value);
	}

	// The numbers or the names of a named vector.
	std::vector<std::uint32_t> words(const NamedVector &named, const Item &list) {
		std::vector<std::uint32_t> out;
		if (list.kind != Item::Kind::List) {
			messages_.error(list.place, std::string(named.word) + " [...]");
			return out;
		}
		for (const auto &element : list.elements) {
			for (const Item &item : element) {
				// A region by its name, in quotes.
				if (named.word == "regions" && item.kind == Item::Kind::Text) {
					const auto found = std::ranges::find(regions_, item.text, &std::pair<const std::uint32_t, std::string>::second);
					if (found == regions_.end()) {
						messages_.error(item.place, "no region of that name in the maps beside it");
					}
					out.push_back(found != regions_.end() ? found->first : 0);
					continue;
				}
				// An objective that comes first by its name: its variable, once all are read.
				if (named.word == "follows" && item.kind == Item::Kind::Word && recordNames_[1].contains(item.text)) {
					follows_.push_back({record_, out.size(), recordNames_[1].at(item.text)});
					out.push_back(0);
					continue;
				}
				if (named.of != 0 && item.kind == Item::Kind::Word) {
					const auto found = recordNames_[named.of].find(item.text);
					if (found == recordNames_[named.of].end()) {
						messages_.error(item.place, "no " + std::string(kRecordWords[named.of]) + " of that name in this source");
					}
					out.push_back(found != recordNames_[named.of].end() ? static_cast<std::uint32_t>(found->second) : 0);
					continue;
				}
				out.push_back((named.hashes ? hash(item) : number(item)).value_or(0));
			}
		}
		return out;
	}

	// Words, where _ stands for a field that has its own line: those places in blanks.
	std::vector<std::uint32_t> words(const Item &list, std::set<std::size_t> *blanks = nullptr) {
		std::vector<std::uint32_t> out;
		if (list.kind != Item::Kind::List) {
			messages_.error(list.place, "words in [ ]");
			return out;
		}
		for (const auto &element : list.elements) {
			for (const Item &item : element) {
				if (blanks != nullptr && item.is("_")) {
					blanks->insert(out.size());
					out.push_back(0);
					continue;
				}
				out.push_back(number(item).value_or(0));
			}
		}
		return out;
	}

	// The names of records, by section, with their numbers: a record may be named before its first use.
	void nameRecords(const Mission &mission) {
		for (const Form &form : mission.forms) {
			const auto &items = form.items;
			const auto section = items.size() == 2 && items[1].kind == Item::Kind::Block
									 ? std::ranges::find_if(kSectionWords, [&](std::string_view w) { return !w.empty() && items[0].is(w); })
									 : kSectionWords.end();
			if (section == kSectionWords.end()) {
				continue;
			}
			const auto number = static_cast<std::size_t>(section - kSectionWords.begin());
			std::size_t index = 0;
			for (const Form &record : items[1].forms) {
				if (record.items.size() >= 3 && record.items[1].kind == Item::Kind::Word && !record.items[1].is("like") &&
					!recordNames_[number].emplace(record.items[1].text, index).second) {
					messages_.error(record.items[1].place, "a second " + std::string(kRecordWords[number]) + " of that name");
				}
				++index;
			}
		}
	}

	std::optional<Msnd> run(const Mission &mission) {
		Msnd out;
		nameRecords(mission);
		std::array<bool, kSections> seen{};
		for (const Form &form : mission.forms) {
			const auto &items = form.items;
			if (items.empty() || items[0].is("socom") || items[0].is("game") || items[0].is("base") || items[0].is("pin") || items[0].is("names") || items[0].is("text")) {
				continue;
			}
			if (items.size() == 2 && items[0].is("head")) {
				const auto head = words(items[1]);
				if (head.size() != out.head.size()) {
					messages_.error(items[1].place, "the head has 7 words");
				} else {
					std::ranges::copy(head, out.head.begin());
				}
				continue;
			}
			if (items.size() == 2 && items[0].is("after")) {
				const auto after = words(items[1]);
				out.afterTable = after.size() == 1 ? after[0] : 0;
				if (after.size() != 1) {
					messages_.error(items[1].place, "after the table is one word");
				}
				continue;
			}
			const auto named = items.size() == 2 && items[1].kind == Item::Kind::Block ? std::ranges::find_if(kSectionWords, [&](std::string_view w) { return !w.empty() && items[0].is(w); })
																						: kSectionWords.end();
			if (named != kSectionWords.end() || (items.size() == 3 && items[0].is("section") && items[2].kind == Item::Kind::Block)) {
				const auto number = named != kSectionWords.end() ? std::optional(static_cast<std::uint32_t>(named - kSectionWords.begin())) : this->number(items[1]);
				if (!number || *number >= kSections || seen[*number] || (named == kSectionWords.end() && !kSectionWords[*number].empty())) {
					messages_.error(items[1].place, "a section is 0 to 6, and once; 1 to 4 are objectives, tasks, areas and groups");
					continue;
				}
				seen[*number] = true;
				section(*number, items.back(), out.sections[*number]);
				continue;
			}
			messages_.error(form.place, "head, after, objectives, tasks, areas, groups, or section N { record { ... } }");
		}
		// follows [NAME]: the variable of the objective of that name.
		for (const Follow &follow : follows_) {
			auto &objectives = out.sections[1];
			const auto vector = follow.record < objectives.size() ? objectives[follow.record].vectors.find(0x84) : std::map<std::uint32_t, MsndVector>::iterator{};
			if (follow.record < objectives.size() && vector != objectives[follow.record].vectors.end() && follow.at < vector->second.words.size() && follow.named < objectives.size() &&
				objectives[follow.named].words.size() > 0x30 / 4) {
				vector->second.words[follow.at] = objectives[follow.named].words[0x30 / 4];
			}
		}
		if (messages_.failed()) {
			return std::nullopt;
		}
		return out;
	}

private:
	void section(std::size_t number, const Item &block, std::vector<MsndRecord> &out) {
		const Layout &layout = layouts()[number];
		const std::string_view recordWord = kRecordWords[number].empty() ? "record" : kRecordWords[number];
		for (const Form &form : block.forms) {
			// A record, with a name or not, or one like an earlier record of its section, @N from @0 or by its name, which the lines
			// given change.
			const auto &head = form.items;
			const std::size_t at = head.size() >= 3 && head[1].kind == Item::Kind::Word && !head[1].is("like") && !kRecordWords[number].empty() ? 2 : 1;
			const bool like = head.size() == at + 3 && head[at].is("like") && (head[at + 1].kind == Item::Kind::Record || head[at + 1].kind == Item::Kind::Word);
			if ((head.size() != at + 1 && !like) || !head[0].is(recordWord) || head.back().kind != Item::Kind::Block) {
				messages_.error(form.place, std::string(recordWord) + " [NAME] { words [...] and a line for each vector }, or " + std::string(recordWord) +
												" [NAME] like @N or like NAME { what is other }");
				continue;
			}
			MsndRecord record;
			record_ = out.size();
			std::optional<std::size_t> model;
			if (like && head[at + 1].kind == Item::Kind::Record) {
				model = static_cast<std::size_t>(head[at + 1].number);
			} else if (like) {
				const auto found = recordNames_[number].find(head[at + 1].text);
				model = found != recordNames_[number].end() ? std::optional(found->second) : std::nullopt;
			}
			if (like && (!model || *model >= out.size())) {
				messages_.error(head[at + 1].place, "like a record that comes before it in its section, @N from @0 or by its name");
				continue;
			}
			if (like) {
				record = out[*model];
			}
			bool wordsGiven = false;
			std::set<std::uint32_t> given;  // vectors
			std::set<std::size_t> blanks;
			std::map<std::size_t, std::uint32_t> named;  // by word
			for (const Form &part : head.back().forms) {
				const auto &items = part.items;
				const auto known = std::ranges::find_if(kFields, [&](const Field &f) { return f.section == number && !items.empty() && items[0].is(f.word); });
				if (known != kFields.end()) {
					const auto value = field(*known, items);
					if (value && !named.emplace(known->offset / 4, *value).second) {
						messages_.error(items[0].place, std::string(known->word) + " twice");
					} else if (!value && items.size() < 2) {
						messages_.error(items[0].place, std::string(known->word) + " and its value");
					}
					continue;
				}
				if (items.size() == 2 && items[0].is("words") && !wordsGiven) {
					wordsGiven = true;
					record.words = words(items[1], &blanks);
					if (record.words.size() != layout.size / 4) {
						messages_.error(items[1].place, "a record of section " + std::to_string(number) + " has " + std::to_string(layout.size / 4) + " words");
					}
					continue;
				}
				const auto ofName = std::ranges::find_if(kVectors, [&](const NamedVector &v) { return v.section == number && !items.empty() && items[0].is(v.word); });
				if (ofName != kVectors.end()) {
					const NamedVector *vector = &*ofName;
					const auto deep = std::ranges::find(layout.vectors, vector->offset, &std::pair<std::uint32_t, bool>::first)->second;
					if (items.size() != 2 || !given.insert(vector->offset).second || items[1].kind != Item::Kind::List) {
						messages_.error(items[0].place, std::string(vector->word) + " [...], once");
						continue;
					}
					MsndVector made;
					if (deep) {
						made.inner.emplace();
						for (const auto &element : items[1].elements) {
							if (element.size() != 1) {
								messages_.error(items[1].place, std::string(vector->word) + " [[...], [...]]");
								break;
							}
							made.inner->push_back(words(*vector, element[0]));
						}
					} else {
						made.words = words(*vector, items[1]);
					}
					record.vectors[vector->offset] = std::move(made);
					continue;
				}
				if (items.size() == 3 && items[0].is("at")) {
					const auto place = this->number(items[1]);
					const auto found = place ? std::ranges::find(layout.vectors, *place, &std::pair<std::uint32_t, bool>::first) : layout.vectors.end();
					if (found == layout.vectors.end() || !given.insert(*place).second || items[2].kind != Item::Kind::List || vectorNamed(number, *place) != nullptr) {
						messages_.error(items[1].place, "at the place of one of the record's vectors without a name, once, and its words in [ ]");
						continue;
					}
					MsndVector vector;
					if (found->second) {
						vector.inner.emplace();
						for (const auto &element : items[2].elements) {
							if (element.size() != 1) {
								messages_.error(items[2].place, "the vectors that a vector holds: [[...], [...]]");
								break;
							}
							vector.inner->push_back(words(element[0]));
						}
					} else {
						vector.words = words(items[2]);
					}
					record.vectors[*place] = std::move(vector);
					continue;
				}
				messages_.error(part.place, "words [...], or at PLACE [...]");
			}
			if (!wordsGiven) {
				// Like another: a field's line sets its word.
				for (const auto &[place, value] : named) {
					if (place < record.words.size()) {
						record.words[place] = value;
					}
				}
				named.clear();
				if (!like) {
					messages_.error(form.place, "a record has its words");
				}
			}
			// A _ takes its field's line, and a field's line needs its _.
			for (const std::size_t blank : blanks) {
				const auto value = named.find(blank);
				if (value == named.end() || fieldAt(number, static_cast<std::uint32_t>(4 * blank)) == nullptr) {
					messages_.error(form.place, "a _ among the words where no line of a field says it");
				} else {
					record.words[blank] = value->second;
				}
			}
			for (const auto &[place, value] : named) {
				if (!blanks.contains(place)) {
					messages_.error(form.place, "a field's line where its word is no _");
				}
			}
			for (const auto &[offset, deep] : layout.vectors) {
				if (offset / 4 + 4 <= record.words.size()) {
					std::fill_n(record.words.begin() + offset / 4, 4, 0u);
				}
			}
			out.push_back(std::move(record));
		}
	}

	const Mission &mission_;
	Messages &messages_;
	std::array<std::map<std::string, std::size_t>, kSections> recordNames_;
	const std::map<std::uint32_t, std::string> &regions_;
	// Objectives named in follows: which objective's vector, where in it, and the one named, whose variable it gets.
	struct Follow {
		std::size_t record, at, named;
	};
	std::vector<Follow> follows_;
	std::size_t record_ = 0;  // the number of the record being read
};

}  // namespace

std::optional<Msnd> compileMsnd(const Mission &mission, Messages &messages, const std::map<std::uint32_t, std::string> &regions) {
	return Reader(mission, messages, regions).run(mission);
}

std::vector<std::uint32_t> hashesOf(const Msnd &msnd) {
	std::vector<std::uint32_t> out;
	for (const Field &field : kFields) {
		if (field.shape != Shape::Hash) {
			continue;
		}
		for (const MsndRecord &record : msnd.sections[field.section]) {
			if (field.offset / 4 < record.words.size()) {
				out.push_back(record.words[field.offset / 4]);
			}
		}
	}
	return out;
}

}  // namespace socom::dsl
