#include "dsl/characters.h"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <set>

#include "formats/names.h"

namespace socom::dsl {

namespace {

constexpr std::size_t kHead = 0x70, kCharacter = 0x4D4, kGear = 0x24, kRecord = 0x10, kItem = 0x14, kMostRecords = 4096;
constexpr std::uint32_t kCharacters = 0x24, kGearTable = 0x38, kRecords = 0x4C, kMounts = 0x60, kTail = 0x68, kTailSize = 0x6C;
// A character's vectors in the order of their data, then the table at 4B8 with its own place at 4CC, the end at 368, its own at 4D0.
constexpr std::array<std::uint32_t, 7> kVectors{0x32C, 0x2C4, 0x340, 0x300, 0x314, 0x2EC, 0x2D8};
constexpr std::uint32_t kWeapons = 0x300, kItems = 0x4B8, kItemsOwn = 0x4CC, kEnd = 0x368, kSelf = 0x4D0, kItemOwn = 0x10, kGearOwn = 0x20;
// What docs/re/characters.md knows of a character, by name: words that have a line of their own, with _ in their place, and vectors.
constexpr std::uint32_t kName = 0x00, kModel = 0x04, kConcealment = 0x3B8, kTextures = 0x2D8, kTeam = 0x2EC, kGearNumbers = 0x32C;

class In {
public:
	explicit In(std::span<const std::byte> bytes) : bytes_(bytes) {}
	std::optional<std::uint32_t> word(std::size_t at) const {
		if (at > bytes_.size() || bytes_.size() - at < 4) {
			return std::nullopt;
		}
		return static_cast<std::uint32_t>(bytes_[at]) | static_cast<std::uint32_t>(bytes_[at + 1]) << 8 | static_cast<std::uint32_t>(bytes_[at + 2]) << 16 |
			   static_cast<std::uint32_t>(bytes_[at + 3]) << 24;
	}
	std::optional<std::vector<std::uint32_t>> words(std::size_t from, std::size_t to) const {
		if (from > to || to > bytes_.size() || (to - from) % 4 != 0) {
			return std::nullopt;
		}
		std::vector<std::uint32_t> out;
		for (std::size_t at = from; at < to; at += 4) {
			out.push_back(*word(at));
		}
		return out;
	}
	std::size_t size() const { return bytes_.size(); }
	std::span<const std::byte> bytes() const { return bytes_; }

private:
	std::span<const std::byte> bytes_;
};

class Out {
public:
	std::size_t size() const { return bytes_.size(); }
	void add(std::uint32_t value) {
		for (int i = 0; i < 4; ++i) {
			bytes_.push_back(static_cast<std::byte>(value >> (8 * i)));
		}
	}
	void words(const std::vector<std::uint32_t> &words) {
		for (const std::uint32_t one : words) {
			add(one);
		}
	}
	void put(std::size_t at, std::uint32_t value) {
		for (std::size_t i = 0; i < 4; ++i) {
			bytes_[at + i] = static_cast<std::byte>(value >> (8 * i));
		}
	}
	void align(std::size_t to) { bytes_.resize((bytes_.size() + to - 1) / to * to); }
	void bytes(std::span<const std::byte> more) { bytes_.insert(bytes_.end(), more.begin(), more.end()); }
	std::vector<std::byte> take() { return std::move(bytes_); }

private:
	std::vector<std::byte> bytes_;
};

// A table at a place of the head: places, then records of a size. Its records, or why not.
std::expected<std::vector<std::size_t>, std::string> table(const In &in, std::uint32_t at, std::size_t size) {
	const auto begin = in.word(at), end = in.word(at + 4), room = in.word(at + 8), total = in.word(at + 12), own = in.word(at + 16);
	if (!begin || !end || !room || !total || !own || *own != at || *end != *room || *end < *begin || (*end - *begin) % 4 != 0 || (*end - *begin) / 4 > kMostRecords) {
		return std::unexpected("the table at " + std::to_string(at));
	}
	const std::size_t count = (*end - *begin) / 4;
	if (*total != count * (4 + size) || *begin + std::size_t{*total} > in.size()) {
		return std::unexpected("the size of the table at " + std::to_string(at));
	}
	std::vector<std::size_t> out;
	for (std::size_t i = 0; i < count; ++i) {
		const std::size_t place = *begin + 4 * count + size * i;
		if (in.word(*begin + 4 * i) != place) {
			return std::unexpected("the places of the table at " + std::to_string(at));
		}
		out.push_back(place);
	}
	return out;
}

}  // namespace

std::expected<Characters, std::string> readCharacters(std::span<const std::byte> entry) {
	const In in(entry);
	if (entry.size() < kHead) {
		return std::unexpected("shorter than its head");
	}
	Characters out;
	out.head = *in.words(0, kHead);
	const auto characters = table(in, kCharacters, kCharacter);
	const auto gear = table(in, kGearTable, kGear);
	const auto records = table(in, kRecords, kRecord);
	if (!characters || !gear || !records) {
		return std::unexpected(!characters ? characters.error() : !gear ? gear.error() : records.error());
	}
	for (const std::size_t place : *characters) {
		Character one;
		one.words = *in.words(place, place + kCharacter);
		for (const std::uint32_t field : kVectors) {
			const auto begin = in.word(place + field), end = in.word(place + field + 4), room = in.word(place + field + 8);
			auto words = begin && end ? in.words(*begin, *end) : std::nullopt;
			if (!words || !room || *room < *end) {
				return std::unexpected("a character's vector at " + std::to_string(field));
			}
			one.vectors[field] = {std::move(*words), *room - *end};
			std::fill_n(one.words.begin() + field / 4, 5, 0u);
		}
		const auto begin = *in.word(place + kItems), end = *in.word(place + kItems + 4), room = *in.word(place + kItems + 8), total = *in.word(place + kItems + 12);
		if (end < begin || room < end || (end - begin) % 4 != 0 || total != (end - begin) / 4 * (4 + kItem) || begin + std::size_t{total} > entry.size()) {
			return std::unexpected("a character's table at 4B8");
		}
		one.itemsRoom = room - end;
		const std::size_t count = (end - begin) / 4;
		for (std::size_t i = 0; i < count; ++i) {
			auto item = *in.words(begin + 4 * count + kItem * i, begin + 4 * count + kItem * (i + 1));
			item[kItemOwn / 4] = 0;
			one.items.push_back(std::move(item));
		}
		std::fill_n(one.words.begin() + kItems / 4, 4, 0u);
		one.words[kItemsOwn / 4] = one.words[kSelf / 4] = 0;
		std::fill_n(one.words.begin() + kEnd / 4, 3, 0u);
		out.characters.push_back(std::move(one));
	}
	for (const std::size_t place : *gear) {
		auto one = *in.words(place, place + kGear);
		one[kGearOwn / 4] = 0;
		out.gear.push_back(std::move(one));
	}
	for (const std::size_t place : *records) {
		out.records.push_back(*in.words(place, place + kRecord));
	}
	const std::uint32_t mounts = out.head[kMounts / 4], tail = out.head[kTail / 4], tailSize = out.head[kTailSize / 4];
	auto mountWords = in.words(mounts, tail);
	if (!mountWords || tail > entry.size() || tailSize != entry.size() - tail) {
		return std::unexpected("the mounts and the tail");
	}
	out.mounts = std::move(*mountWords);
	out.tail.assign(entry.begin() + tail, entry.end());
	for (const std::uint32_t at : {kCharacters, kGearTable, kRecords}) {
		std::fill_n(out.head.begin() + at / 4, 5, 0u);
	}
	out.head[kMounts / 4] = out.head[kTail / 4] = out.head[kTailSize / 4] = 0;
	return out;
}

std::vector<std::byte> writeCharacters(const Characters &characters) {
	Out out;
	out.words(characters.head);
	out.bytes(std::vector<std::byte>(kHead - std::min(kHead, out.size())));
	const auto table = [&](std::uint32_t at, std::size_t count, std::size_t size, const auto &each) {
		const std::size_t begin = out.size();
		for (std::size_t i = 0; i < count; ++i) {
			out.add(0);
		}
		std::vector<std::size_t> places;
		for (std::size_t i = 0; i < count; ++i) {
			places.push_back(out.size());
			out.put(begin + 4 * i, static_cast<std::uint32_t>(out.size()));
			each(i);
		}
		const auto end = static_cast<std::uint32_t>(begin + 4 * count);
		out.put(at, static_cast<std::uint32_t>(begin));
		out.put(at + 4, end);
		out.put(at + 8, end);
		out.put(at + 12, static_cast<std::uint32_t>(count * (4 + size)));
		out.put(at + 16, at);
		return places;
	};
	const auto record = [&](const std::vector<std::uint32_t> &words, std::size_t size) {
		for (std::size_t i = 0; i < size / 4; ++i) {
			out.add(i < words.size() ? words[i] : 0);
		}
	};
	const auto places = table(kCharacters, characters.characters.size(), kCharacter, [&](std::size_t i) { record(characters.characters[i].words, kCharacter); });
	for (std::size_t i = 0; i < characters.characters.size(); ++i) {
		const Character &one = characters.characters[i];
		const std::size_t place = places[i];
		for (const std::uint32_t field : kVectors) {
			const auto found = one.vectors.find(field);
			const CharVector &vector = found != one.vectors.end() ? found->second : CharVector{};
			const auto begin = static_cast<std::uint32_t>(out.size());
			out.words(vector.words);
			const auto end = static_cast<std::uint32_t>(out.size());
			out.put(place + field, begin);
			out.put(place + field + 4, end);
			out.put(place + field + 8, end + vector.room);
			out.put(place + field + 12, end - begin);
			out.put(place + field + 16, static_cast<std::uint32_t>(place + field));
		}
		const auto begin = static_cast<std::uint32_t>(out.size());
		for (std::size_t k = 0; k < one.items.size(); ++k) {
			out.add(0);
		}
		for (std::size_t k = 0; k < one.items.size(); ++k) {
			const auto at = static_cast<std::uint32_t>(out.size());
			out.put(begin + 4 * k, at);
			record(one.items[k], kItem);
			out.put(at + kItemOwn, at);
		}
		const auto end = static_cast<std::uint32_t>(begin + 4 * one.items.size());
		out.put(place + kItems, begin);
		out.put(place + kItems + 4, end);
		out.put(place + kItems + 8, end + one.itemsRoom);
		out.put(place + kItems + 12, static_cast<std::uint32_t>(out.size()) - begin);
		out.put(place + kItemsOwn, static_cast<std::uint32_t>(place + kItems));
		out.put(place + kSelf, static_cast<std::uint32_t>(place));
		for (std::size_t k = 0; k < 3; ++k) {
			out.put(place + kEnd + 4 * k, static_cast<std::uint32_t>(place + kCharacter));
		}
	}
	const auto gear = table(kGearTable, characters.gear.size(), kGear, [&](std::size_t i) { record(characters.gear[i], kGear); });
	for (const std::size_t place : gear) {
		out.put(place + kGearOwn, static_cast<std::uint32_t>(place));
	}
	out.align(16);
	(void)table(kRecords, characters.records.size(), kRecord, [&](std::size_t i) { record(characters.records[i], kRecord); });
	out.align(16);
	out.put(kMounts, static_cast<std::uint32_t>(out.size()));
	out.words(characters.mounts);
	out.put(kTail, static_cast<std::uint32_t>(out.size()));
	out.put(kTailSize, static_cast<std::uint32_t>(characters.tail.size()));
	out.bytes(characters.tail);
	return out.take();
}

namespace {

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

// A float as the language writes it: as few digits as read back the same, with a point; its bits where it has no such form.
std::string real(std::uint32_t bits) {
	const float value = std::bit_cast<float>(bits);
	std::array<char, 64> text{};
	const auto [end, error] = std::to_chars(text.data(), text.data() + text.size(), value, std::chars_format::fixed);
	float back = 0;
	if (!std::isfinite(value) || error != std::errc{} || std::from_chars(text.data(), end, back).ec != std::errc{} || std::bit_cast<std::uint32_t>(back) != bits) {
		return hex(bits);
	}
	std::string out(text.data(), end);
	return out.contains('.') ? out : out + ".0";
}

}  // namespace

std::string decompileCharacters(const Characters &characters, const std::string &game, const std::string &base, const Pin &pin, const std::map<std::uint32_t, std::string> &known) {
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
	std::string body = "head " + list(characters.head, 0) + "\n";
	for (const Character &one : characters.characters) {
		std::string words = "[";
		for (std::size_t i = 0; i < one.words.size(); ++i) {
			const bool own = 4 * i == kName || 4 * i == kModel || 4 * i == kConcealment;
			words += (i == 0 ? "" : i % 8 == 0 ? "\n\t\t" : " ") + (own ? std::string("_") : hex(one.words[i]));
		}
		body += "\ncharacter {\n\twords " + words + "]\n";
		if (one.words.size() == kCharacter / 4) {
			body += "\tname " + name(one.words[kName / 4]) + "\n\tmodel " + name(one.words[kModel / 4]) + "\n\tconcealment " + real(one.words[kConcealment / 4]) + "\n";
		}
		for (const auto &[field, vector] : one.vectors) {
			std::string text;
			if (field == kTextures && vector.words.size() % 2 == 0) {
				text = "\ttextures [";
				for (std::size_t i = 0; i < vector.words.size(); i += 2) {
					text += (i == 0 ? "(" : ", (") + name(vector.words[i]) + ", " + name(vector.words[i + 1]) + ")";
				}
				text += "]";
			} else if (field == kTeam || field == kGearNumbers) {
				text = field == kTeam ? "\tteam [" : "\tgear [";
				for (std::size_t i = 0; i < vector.words.size(); ++i) {
					text += (i == 0 ? "" : " ") + (field == kTeam ? name(vector.words[i]) : std::to_string(vector.words[i]));
				}
				text += "]";
			} else if (field == kWeapons) {
				text = "\tcarries [";
				for (std::size_t i = 0; i < vector.words.size(); ++i) {
					text += (i == 0 ? "" : " ") + name(vector.words[i]);
				}
				text += "]";
			} else {
				std::array<char, 8> place{};
				std::snprintf(place.data(), place.size(), "0x%03X", field);
				text = std::string("\tat ") + place.data() + " " + list(vector.words, 1);
			}
			body += text + (vector.room != 0 ? " room +" + std::to_string(vector.room) : "") + "\n";
		}
		body += "\titems [";
		for (std::size_t i = 0; i < one.items.size(); ++i) {
			body += (i == 0 ? "" : ",\n\t\t") + list(one.items[i], 2);
		}
		body += "]" + (one.itemsRoom != 0 ? " room +" + std::to_string(one.itemsRoom) : std::string()) + "\n}\n";
	}
	body += "\n";
	for (const auto &one : characters.gear) {
		body += "gear " + list(one, 0) + "\n";
	}
	for (const auto &one : characters.records) {
		body += "record " + list(one, 0) + "\n";
	}
	body += "mounts " + list(characters.mounts, 0) + "\n";
	std::vector<std::uint32_t> tail;
	for (std::size_t i = 0; i < characters.tail.size(); i += 4) {
		std::uint32_t value = 0;
		for (std::size_t k = 0; k < 4 && i + k < characters.tail.size(); ++k) {
			value |= static_cast<std::uint32_t>(characters.tail[i + k]) << (8 * k);
		}
		tail.push_back(value);
	}
	body += "tail bytes " + std::to_string(characters.tail.size()) + " " + list(tail, 0) + "\n";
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
	Reader(const Mission &mission, Messages &messages) : mission_(mission), messages_(messages) {}

	std::optional<std::uint32_t> number(const Item &item) {
		std::uint64_t value = 0;
		const bool hexadecimal = item.text.starts_with("0x");
		const char *begin = item.text.data() + (hexadecimal ? 2 : 0), *end = item.text.data() + item.text.size();
		const auto [stop, error] = std::from_chars(begin, end, value, hexadecimal ? 16 : 10);
		if (item.kind != Item::Kind::Number || error != std::errc{} || stop != end || value > 0xFFFFFFFF) {
			messages_.error(item.place, "a whole number of 32 bits, as 12 or 0x0000001E");
			return std::nullopt;
		}
		return static_cast<std::uint32_t>(value);
	}

	std::vector<std::uint32_t> words(const Item &list, std::size_t count = 0) {
		std::vector<std::uint32_t> out;
		if (list.kind != Item::Kind::List) {
			messages_.error(list.place, "words in [ ]");
			return out;
		}
		for (const auto &element : list.elements) {
			for (const Item &item : element) {
				out.push_back(number(item).value_or(0));
			}
		}
		if (count != 0 && out.size() != count) {
			messages_.error(list.place, std::to_string(count) + " words");
		}
		return out;
	}

	// Words with _ where a line of its own says the word: those places in blanks.
	std::vector<std::uint32_t> blanked(const Item &list, std::set<std::size_t> &blanks) {
		std::vector<std::uint32_t> out;
		if (list.kind != Item::Kind::List) {
			messages_.error(list.place, "words in [ ]");
			return out;
		}
		for (const auto &element : list.elements) {
			for (const Item &item : element) {
				if (item.is("_")) {
					blanks.insert(out.size());
				}
				out.push_back(item.is("_") ? 0 : number(item).value_or(0));
			}
		}
		if (out.size() != kCharacter / 4) {
			messages_.error(list.place, std::to_string(kCharacter / 4) + " words");
		}
		return out;
	}

	// A number with a point, or the bits of a float as 0x3F000000.
	std::optional<std::uint32_t> real(const Item &item) {
		if (item.text.starts_with("0x")) {
			return number(item);
		}
		float value = 0;
		const char *begin = item.text.data(), *end = item.text.data() + item.text.size();
		const auto [stop, error] = std::from_chars(begin, end, value);
		if (item.kind != Item::Kind::Number || error != std::errc{} || stop != end) {
			messages_.error(item.place, "a number, as 0.5, or its bits as 0x3F000000");
			return std::nullopt;
		}
		return std::bit_cast<std::uint32_t>(value);
	}

	std::vector<std::uint32_t> hashes(const Item &list) {
		std::vector<std::uint32_t> out;
		for (const auto &element : list.elements) {
			for (const Item &item : element) {
				out.push_back(hash(item));
			}
		}
		return out;
	}

	std::uint32_t hash(const Item &item) {
		if (item.kind == Item::Kind::Hash) {
			return static_cast<std::uint32_t>(item.number);
		}
		if (const auto found = mission_.names.byText.find(item.text); item.kind == Item::Kind::Word && found != mission_.names.byText.end()) {
			return found->second.hash;
		}
		messages_.error(item.place, "a name, or a hash as #7A3F1C22");
		return 0;
	}

	// room +N after a list, or nothing.
	std::uint32_t room(const std::vector<Item> &items, std::size_t at) {
		if (at == items.size()) {
			return 0;
		}
		if (at + 3 != items.size() || !items[at].is("room") || !items[at + 1].is("+")) {
			messages_.error(items[at].place, "then nothing, or room +BYTES");
			return 0;
		}
		const auto value = number(items[at + 2]);
		if (value && *value % 4 != 0) {
			messages_.error(items[at + 2].place, "room in whole words");
		}
		return value.value_or(0);
	}

	std::optional<Characters> run() {
		Characters out;
		for (const Form &form : mission_.forms) {
			const auto &items = form.items;
			if (items.empty() || items[0].is("socom") || items[0].is("game") || items[0].is("base") || items[0].is("pin") || items[0].is("names") || items[0].is("text")) {
				continue;
			}
			if (items.size() == 2 && items[0].is("head")) {
				out.head = words(items[1], kHead / 4);
			} else if (items.size() == 2 && items[0].is("character") && items[1].kind == Item::Kind::Block) {
				out.characters.push_back(character(items[1], nullptr));
			} else if (items.size() == 4 && items[0].is("character") && items[1].is("like") && items[2].kind == Item::Kind::Record && items[3].kind == Item::Kind::Block) {
				// One like an earlier character, @0 the first, with what the lines given change.
				if (items[2].number >= out.characters.size()) {
					messages_.error(items[2].place, "like a character that comes before it, from @0");
					continue;
				}
				const Character base = out.characters[items[2].number];
				out.characters.push_back(character(items[3], &base));
			} else if (items.size() == 2 && items[0].is("gear")) {
				out.gear.push_back(words(items[1], kGear / 4));
			} else if (items.size() == 2 && items[0].is("record")) {
				out.records.push_back(words(items[1], kRecord / 4));
			} else if (items.size() == 2 && items[0].is("mounts")) {
				out.mounts = words(items[1]);
			} else if (items.size() == 4 && items[0].is("tail") && items[1].is("bytes")) {
				const auto size = number(items[2]);
				const auto all = words(items[3]);
				if (!size || all.size() != (*size + 3) / 4) {
					messages_.error(items[0].place, "tail bytes COUNT, and as many bytes in words");
					continue;
				}
				for (std::size_t i = 0; i < *size; ++i) {
					out.tail.push_back(static_cast<std::byte>(all[i / 4] >> (8 * (i % 4))));
				}
			} else {
				messages_.error(form.place, "head, character { ... }, gear, record, mounts, or tail");
			}
		}
		if (out.characters.size() > kMostRecords || out.gear.size() > kMostRecords || out.records.size() > kMostRecords) {
			messages_.error({}, "too many records");
		}
		if (messages_.failed()) {
			return std::nullopt;
		}
		return out;
	}

private:
	Character character(const Item &block, const Character *like) {
		Character out = like != nullptr ? *like : Character{};
		bool wordsGiven = false;
		std::set<std::uint32_t> given;  // vectors
		std::set<std::size_t> blanks;
		std::map<std::size_t, std::uint32_t> own;  // by word
		const auto line = [&](const Item &at, std::uint32_t field, std::optional<std::uint32_t> value) {
			if (value && !own.emplace(field / 4, *value).second) {
				messages_.error(at.place, "a line twice");
			}
		};
		for (const Form &part : block.forms) {
			const auto &items = part.items;
			if (items.size() == 2 && items[0].is("words") && !wordsGiven) {
				wordsGiven = true;
				out.words = blanked(items[1], blanks);
			} else if (items.size() == 2 && (items[0].is("name") || items[0].is("model"))) {
				line(items[0], items[0].is("name") ? kName : kModel, hash(items[1]));
			} else if (items.size() == 2 && items[0].is("concealment")) {
				line(items[0], kConcealment, real(items[1]));
			} else if (items.size() >= 2 && (items[0].is("team") || items[0].is("gear") || items[0].is("textures")) && items[1].kind == Item::Kind::List) {
				const std::uint32_t field = items[0].is("team") ? kTeam : items[0].is("gear") ? kGearNumbers : kTextures;
				if (!given.insert(field).second) {
					messages_.error(items[0].place, items[0].text + " twice");
					continue;
				}
				CharVector vector;
				if (field == kGearNumbers) {
					vector.words = words(items[1]);
				} else if (field == kTeam) {
					vector.words = hashes(items[1]);
				} else {
					for (const auto &element : items[1].elements) {
						if (element.size() != 1 || element[0].kind != Item::Kind::Tuple || element[0].elements.size() != 2 || element[0].elements[0].size() != 1 ||
							element[0].elements[1].size() != 1) {
							messages_.error(items[1].place, "textures [(DRAWN, IN ITS PLACE), ...]");
							break;
						}
						vector.words.push_back(hash(element[0].elements[0][0]));
						vector.words.push_back(hash(element[0].elements[1][0]));
					}
				}
				vector.room = room(items, 2);
				out.vectors[field] = std::move(vector);
			} else if (items.size() >= 2 && items[0].is("carries") && items[1].kind == Item::Kind::List && given.insert(kWeapons).second) {
				CharVector vector;
				for (const auto &element : items[1].elements) {
					for (const Item &item : element) {
						vector.words.push_back(hash(item));
					}
				}
				vector.room = room(items, 2);
				out.vectors[kWeapons] = std::move(vector);
			} else if (items.size() >= 3 && items[0].is("at") && items[2].kind == Item::Kind::List) {
				const auto field = number(items[1]);
				if (!field || !std::ranges::contains(kVectors, *field) || *field == kWeapons || !given.insert(*field).second) {
					messages_.error(items[1].place, "at the place of one of a character's vectors, once; its weapons are carries");
					continue;
				}
				out.vectors[*field] = {words(items[2]), room(items, 3)};
			} else if (items.size() >= 2 && items[0].is("items") && items[1].kind == Item::Kind::List && given.insert(kItems).second) {
				out.items.clear();
				for (const auto &element : items[1].elements) {
					if (element.size() != 1) {
						messages_.error(items[1].place, "items: [[5 words], ...]");
						break;
					}
					out.items.push_back(words(element[0], kItem / 4));
				}
				out.itemsRoom = room(items, 2);
			} else {
				messages_.error(part.place, "words, name, model, concealment, textures, team, carries, gear, at PLACE, or items");
			}
		}
		if (!wordsGiven) {
			// Like another: a line sets its word.
			for (const auto &[place, value] : own) {
				if (place < out.words.size()) {
					out.words[place] = value;
				}
			}
			own.clear();
			if (like == nullptr) {
				messages_.error(block.place, "a character has its words");
			}
		}
		// A _ takes its line, and a line needs its _.
		for (const std::size_t blank : blanks) {
			const auto value = own.find(blank);
			if (value == own.end()) {
				messages_.error(block.place, "a _ among the words where no line says it");
			} else if (blank < out.words.size()) {
				out.words[blank] = value->second;
			}
		}
		for (const auto &[place, value] : own) {
			if (!blanks.contains(place)) {
				messages_.error(block.place, "a line of a word that is no _");
			}
		}
		// What is worked out is zero, whatever the source has there.
		if (out.words.size() == kCharacter / 4) {
			for (const std::uint32_t field : kVectors) {
				std::fill_n(out.words.begin() + field / 4, 5, 0u);
			}
			std::fill_n(out.words.begin() + kItems / 4, 4, 0u);
			out.words[kItemsOwn / 4] = out.words[kSelf / 4] = 0;
			std::fill_n(out.words.begin() + kEnd / 4, 3, 0u);
		}
		for (auto &item : out.items) {
			if (item.size() == kItem / 4) {
				item[kItemOwn / 4] = 0;
			}
		}
		for (const std::uint32_t field : kVectors) {
			out.vectors.try_emplace(field);
		}
		return out;
	}

	const Mission &mission_;
	Messages &messages_;
};

}  // namespace

std::optional<Characters> compileCharacters(const Mission &mission, Messages &messages) { return Reader(mission, messages).run(); }

std::vector<std::uint32_t> carriedOf(const Characters &characters) {
	std::vector<std::uint32_t> out;
	for (const Character &one : characters.characters) {
		for (const std::uint32_t field : {kWeapons, kTextures, kTeam}) {
			if (const auto found = one.vectors.find(field); found != one.vectors.end()) {
				out.insert(out.end(), found->second.words.begin(), found->second.words.end());
			}
		}
		if (one.words.size() == kCharacter / 4) {
			out.push_back(one.words[kName / 4]);
			out.push_back(one.words[kModel / 4]);
		}
	}
	return out;
}

}  // namespace socom::dsl
