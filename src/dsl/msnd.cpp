#include "dsl/msnd.h"

#include <algorithm>
#include <charconv>
#include <cstdio>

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

std::string decompileMsnd(const Msnd &msnd, const std::string &game, const std::string &base, const Pin &pin) {
	std::string out = "socom-mission 1\ngame " + game + "\nbase \"" + base + "\"\npin " + pin.file + " " + pin.entry + " " + pin.type + " " + pin.hash + "\n\n";
	out += "head " + list(std::vector<std::uint32_t>(msnd.head.begin(), msnd.head.end()), 0) + "\nafter " + list({msnd.afterTable}, 0) + "\n";
	for (std::size_t number = 0; number < kSections; ++number) {
		out += "\nsection " + std::to_string(number) + " {\n";
		for (const MsndRecord &record : msnd.sections[number]) {
			out += "\trecord {\n\t\twords " + list(record.words, 2) + "\n";
			for (const auto &[offset, vector] : record.vectors) {
				std::array<char, 8> place{};
				std::snprintf(place.data(), place.size(), "0x%02X", offset);
				if (!vector.inner) {
					out += std::string("\t\tat ") + place.data() + " " + list(vector.words, 2) + "\n";
				} else {
					out += std::string("\t\tat ") + place.data() + " [";
					for (std::size_t i = 0; i < vector.inner->size(); ++i) {
						out += (i == 0 ? "" : ",\n\t\t\t") + list((*vector.inner)[i], 3);
					}
					out += "]\n";
				}
			}
			out += "\t}\n";
		}
		out += "}\n";
	}
	return out;
}

namespace {

class Reader {
public:
	Reader(Messages &messages) : messages_(messages) {}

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

	std::vector<std::uint32_t> words(const Item &list) {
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
		return out;
	}

	std::optional<Msnd> run(const Mission &mission) {
		Msnd out;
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
			if (items.size() == 3 && items[0].is("section") && items[2].kind == Item::Kind::Block) {
				const auto number = this->number(items[1]);
				if (!number || *number >= kSections || seen[*number]) {
					messages_.error(items[1].place, "a section is 0 to 6, and once");
					continue;
				}
				seen[*number] = true;
				section(*number, items[2], out.sections[*number]);
				continue;
			}
			messages_.error(form.place, "head, after, or section N { record { ... } }");
		}
		if (messages_.failed()) {
			return std::nullopt;
		}
		return out;
	}

private:
	void section(std::size_t number, const Item &block, std::vector<MsndRecord> &out) {
		const Layout &layout = layouts()[number];
		for (const Form &form : block.forms) {
			if (form.items.size() != 2 || !form.items[0].is("record") || form.items[1].kind != Item::Kind::Block) {
				messages_.error(form.place, "record { words [...] and at PLACE [...] for each vector }");
				continue;
			}
			MsndRecord record;
			for (const Form &part : form.items[1].forms) {
				const auto &items = part.items;
				if (items.size() == 2 && items[0].is("words")) {
					record.words = words(items[1]);
					if (record.words.size() != layout.size / 4) {
						messages_.error(items[1].place, "a record of section " + std::to_string(number) + " has " + std::to_string(layout.size / 4) + " words");
					}
					continue;
				}
				if (items.size() == 3 && items[0].is("at")) {
					const auto place = this->number(items[1]);
					const auto found = place ? std::ranges::find(layout.vectors, *place, &std::pair<std::uint32_t, bool>::first) : layout.vectors.end();
					if (found == layout.vectors.end() || record.vectors.contains(*place) || items[2].kind != Item::Kind::List) {
						messages_.error(items[1].place, "at the place of one of the record's vectors, once, and its words in [ ]");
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
					record.vectors.emplace(*place, std::move(vector));
					continue;
				}
				messages_.error(part.place, "words [...], or at PLACE [...]");
			}
			for (const auto &[offset, deep] : layout.vectors) {
				if (offset / 4 + 4 <= record.words.size()) {
					std::fill_n(record.words.begin() + offset / 4, 4, 0u);
				}
			}
			out.push_back(std::move(record));
		}
	}

	Messages &messages_;
};

}  // namespace

std::optional<Msnd> compileMsnd(const Mission &mission, Messages &messages) { return Reader(messages).run(mission); }

}  // namespace socom::dsl
