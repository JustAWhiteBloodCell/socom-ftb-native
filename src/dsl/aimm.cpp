#include "dsl/aimm.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>

namespace socom::dsl {

namespace {

constexpr std::size_t kHead = 0x48, kRecord = 0x168, kMostMaps = 64, kBox = 0x20;  // the box of a map, in the head's vector at 28
// A map's regions, of 20 bytes each, whose number has the map in its low six bits.
constexpr std::uint32_t kRegions = 0x50, kRegion = 0x20, kMapBits = 63;
constexpr std::array<std::uint32_t, 3> kHeadVectors{0x28, 0x38, 0x18};  // in the order of their data
// A map's vectors in the order of their data (all 135 entries of FTB2 that have maps, tools/re/check_dsl_aimm.py).
constexpr std::array<std::uint32_t, 9> kMapVectors{0x20, 0x30, 0x40, 0x50, 0xD4, 0x94, 0x64, 0xC4, 0x84};
// Vectors whose items hold a vector: the size of an item, and where in it.
struct Items {
	std::uint32_t field, size, inner;
};
constexpr std::array<Items, 2> kItems{{{0x84, 0x20, 0x10}, {0xC4, 0x18, 0x00}}};

const Items *itemsOf(std::uint32_t field) {
	const auto found = std::ranges::find(kItems, field, &Items::field);
	return found == kItems.end() ? nullptr : &*found;
}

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
	std::size_t size() const { return bytes_.size(); }
	std::span<const std::byte> bytes() const { return bytes_; }

	// begin, end, end again, size: the words between.
	std::expected<std::vector<std::uint32_t>, std::string> vector(std::size_t at) const {
		const auto begin = word(at), end = word(at + 4), again = word(at + 8), size = word(at + 12);
		if (!begin || !end || !again || !size || *begin > *end || *end != *again || *end > bytes_.size() || *size != *end - *begin || (*end - *begin) % 4 != 0) {
			return std::unexpected("not a vector at " + std::to_string(at));
		}
		std::vector<std::uint32_t> out;
		for (std::size_t i = *begin; i < *end; i += 4) {
			out.push_back(*word(i));
		}
		return out;
	}

	std::expected<AimmVector, std::string> vectorWithItems(std::size_t at, std::uint32_t field) const {
		auto words = vector(at);
		if (!words) {
			return std::unexpected(words.error());
		}
		AimmVector out{std::move(*words), {}};
		if (const Items *items = itemsOf(field)) {
			if ((4 * out.words.size()) % items->size != 0) {
				return std::unexpected("items of a vector at " + std::to_string(at));
			}
			const std::size_t begin = *word(at);
			for (std::size_t item = 0; item < 4 * out.words.size(); item += items->size) {
				auto inner = vector(begin + item + items->inner);
				if (!inner) {
					return std::unexpected(inner.error());
				}
				out.inner.push_back(std::move(*inner));
				std::fill_n(out.words.begin() + static_cast<std::ptrdiff_t>((item + items->inner) / 4), 4, 0u);
			}
		}
		return out;
	}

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
	void put(std::size_t at, std::uint32_t value) {
		for (std::size_t i = 0; i < 4; ++i) {
			bytes_[at + i] = static_cast<std::byte>(value >> (8 * i));
		}
	}
	// An empty one is all zeros.
	void quad(std::size_t at, std::size_t begin, std::size_t end) {
		if (begin == end) {
			begin = end = 0;
		}
		put(at, static_cast<std::uint32_t>(begin));
		put(at + 4, static_cast<std::uint32_t>(end));
		put(at + 8, static_cast<std::uint32_t>(end));
		put(at + 12, static_cast<std::uint32_t>(end - begin));
	}
	void words(const std::vector<std::uint32_t> &words) {
		for (const std::uint32_t one : words) {
			add(one);
		}
	}
	// Its words here, those of its items' vectors after them, each at its place in its item; the vector itself at holder.
	void vector(const AimmVector &vector, std::size_t holder, std::uint32_t field) {
		const std::size_t begin = size();
		words(vector.words);
		const std::size_t end = size();
		quad(holder, begin, end);
		if (const Items *items = itemsOf(field)) {
			for (std::size_t i = 0; i < vector.inner.size(); ++i) {
				const std::size_t inner = size();
				words(vector.inner[i]);
				quad(begin + i * items->size + items->inner, inner, size());
			}
		}
	}
	void bytes(std::span<const std::byte> more) { bytes_.insert(bytes_.end(), more.begin(), more.end()); }
	std::vector<std::byte> take() { return std::move(bytes_); }

private:
	std::vector<std::byte> bytes_;
};

std::string hex(std::uint32_t value, int digits = 8) {
	std::array<char, 16> text{};
	std::snprintf(text.data(), text.size(), "0x%0*X", digits, value);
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

std::expected<Aimm, std::string> readAimm(std::span<const std::byte> entry) {
	const In in(entry);
	if (entry.size() < kHead || in.word(0x28) != kHead) {
		return std::unexpected("not of the form with the boxes of its maps at 48");
	}
	Aimm out;
	for (std::size_t i = 0; i < kHead; i += 4) {
		out.head.push_back(*in.word(i));
	}
	for (const std::uint32_t at : kHeadVectors) {
		auto vector = in.vector(at);
		if (!vector) {
			return std::unexpected(vector.error());
		}
		out.headVectors.emplace(at, AimmVector{std::move(*vector), {}});
		std::fill_n(out.head.begin() + at / 4, 4, 0u);
	}
	const std::uint32_t top = out.head[0], tree = out.head[1];
	out.head[0] = out.head[1] = 0;
	const auto count = in.word(top);
	if (!count || *count > kMostMaps || top + 0x14 + 4 * std::size_t{*count} > entry.size()) {
		return std::unexpected("the list of maps");
	}
	if (tree != 0) {
		if (tree < kHead || tree > top) {
			return std::unexpected("the tree is not before the list of maps");
		}
		// It ends at the list, or where the head's vectors begin that the writer put after it.
		std::uint32_t end = top;
		for (const std::uint32_t at : kHeadVectors) {
			if (const std::uint32_t begin = *in.word(at); begin > tree && begin < end) {
				end = begin;
			}
		}
		out.treeAt = tree;
		out.tree.assign(entry.begin() + tree, entry.begin() + end);
	}
	auto list = in.vector(top + 4);
	if (!list) {
		return std::unexpected(list.error());
	}
	out.list = {std::move(*list), {}};
	for (std::uint32_t i = 0; i < *count; ++i) {
		const std::uint32_t place = *in.word(top + 0x14 + 4 * i);
		if (place > entry.size() || entry.size() - place < kRecord) {
			return std::unexpected("a map's record is outside");
		}
		AimmMap map;
		for (std::size_t at = 0; at < kRecord; at += 4) {
			map.words.push_back(*in.word(place + at));
		}
		for (const std::uint32_t field : kMapVectors) {
			auto vector = in.vectorWithItems(place + field, field);
			if (!vector) {
				return std::unexpected(vector.error());
			}
			map.vectors.emplace(field, std::move(*vector));
			std::fill_n(map.words.begin() + field / 4, 4, 0u);
		}
		out.maps.push_back(std::move(map));
	}
	return out;
}

std::map<std::uint32_t, std::string> regionNames(const Aimm &aimm) {
	std::map<std::uint32_t, std::string> out;
	std::map<std::string, int> seen;
	for (const AimmMap &map : aimm.maps) {
		const auto found = map.vectors.find(kRegions);
		const auto &words = found != map.vectors.end() ? found->second.words : std::vector<std::uint32_t>{};
		for (std::size_t at = 0; at + kRegion / 4 <= words.size(); at += kRegion / 4) {
			std::string name;
			for (std::size_t i = 0; i < 12; ++i) {
				const auto c = static_cast<char>((words[at + 4 + i / 4] >> (8 * (i % 4))) & 0xFF);
				if (c == '\0') {
					break;
				}
				name += c;
			}
			if (!name.empty() && std::ranges::all_of(name, [](char c) { return c >= ' ' && c <= '~' && c != '"' && c != '\\'; })) {
				++seen[name];
				out.emplace(words[at], name);
			}
		}
	}
	std::erase_if(out, [&](const auto &one) { return seen[one.second] != 1; });
	return out;
}

std::expected<std::vector<std::byte>, std::string> writeAimm(const Aimm &aimm) {
	if (aimm.head.size() != kHead / 4) {
		return std::unexpected("a head of 18 words");
	}
	Out out;
	out.words(aimm.head);
	const auto headVector = [&](std::uint32_t at) {
		const auto found = aimm.headVectors.find(at);
		out.vector(found != aimm.headVectors.end() ? found->second : AimmVector{}, at, 0);
	};
	std::size_t data = kHead;
	for (const auto &[at, vector] : aimm.headVectors) {
		data += 4 * (vector.words.size() + std::ranges::fold_left(vector.inner, std::size_t{0}, [](std::size_t n, const auto &v) { return n + v.size(); }));
	}
	// The tree is not read, so it stays where it was. Where the head's vectors fill what is before it, they are there, as on the
	// disc; else the boxes of the maps stay at 48, as readers ask, and the others go after the tree.
	const bool before = !aimm.treeAt || data == *aimm.treeAt;
	headVector(kHeadVectors[0]);
	if (before) {
		for (std::size_t i = 1; i < kHeadVectors.size(); ++i) {
			headVector(kHeadVectors[i]);
		}
	}
	if (aimm.treeAt) {
		if (out.size() > *aimm.treeAt) {
			return std::unexpected("no room for the boxes of so many maps before the tree, which is not read and stays where it is");
		}
		while (out.size() < *aimm.treeAt) {
			out.bytes(std::array{std::byte{0}});
		}
		out.put(4, *aimm.treeAt);
		out.bytes(aimm.tree);
	}
	if (!before) {
		for (std::size_t i = 1; i < kHeadVectors.size(); ++i) {
			headVector(kHeadVectors[i]);
		}
	}
	const std::size_t top = out.size();
	out.put(0, static_cast<std::uint32_t>(top));
	out.add(static_cast<std::uint32_t>(aimm.maps.size()));
	for (std::size_t i = 0; i < 4 + aimm.maps.size(); ++i) {
		out.add(0);
	}
	out.vector(aimm.list, top + 4, 0);
	for (std::size_t i = 0; i < aimm.maps.size(); ++i) {
		const AimmMap &map = aimm.maps[i];
		const std::size_t place = out.size();
		out.put(top + 0x14 + 4 * i, static_cast<std::uint32_t>(place));
		for (std::size_t at = 0; at < kRecord / 4; ++at) {
			out.add(at < map.words.size() ? map.words[at] : 0);
		}
		for (const std::uint32_t field : kMapVectors) {
			const auto found = map.vectors.find(field);
			out.vector(found != map.vectors.end() ? found->second : AimmVector{}, place + field, field);
		}
	}
	return out.take();
}

std::string decompileAimm(const Aimm &aimm, const std::string &game, const std::string &base, const Pin &pin) {
	std::string out = "socom-mission 1\ngame " + game + "\nbase \"" + base + "\"\npin " + pin.file + " " + pin.entry + " " + pin.type + " " + pin.hash + "\n\n";
	const auto vectors = [&](const std::map<std::uint32_t, AimmVector> &all, int depth) {
		std::string text;
		for (const auto &[field, vector] : all) {
			text += std::string(static_cast<std::size_t>(depth), '\t') + "at " + hex(field, 2) + " ";
			if (!itemsOf(field) || vector.inner.empty()) {
				text += list(vector.words, depth) + "\n";
				continue;
			}
			// Each item's words, then the words of its vector.
			const Items *items = itemsOf(field);
			text += "[";
			for (std::size_t i = 0; i < vector.inner.size(); ++i) {
				const auto first = vector.words.begin() + static_cast<std::ptrdiff_t>(i * items->size / 4);
				text += (i == 0 ? "" : ",\n" + std::string(static_cast<std::size_t>(depth + 1), '\t')) + list({first, first + items->size / 4}, depth + 1) + " " +
						list(vector.inner[i], depth + 1);
			}
			text += "]\n";
		}
		return text;
	};
	out += "head " + list(aimm.head, 0) + "\n" + vectors(aimm.headVectors, 0);
	if (aimm.treeAt) {
		// Bytes as words, little-endian, with what is left over as one word more.
		std::vector<std::uint32_t> words;
		for (std::size_t i = 0; i < aimm.tree.size(); i += 4) {
			std::uint32_t value = 0;
			for (std::size_t k = 0; k < 4 && i + k < aimm.tree.size(); ++k) {
				value |= static_cast<std::uint32_t>(aimm.tree[i + k]) << (8 * k);
			}
			words.push_back(value);
		}
		out += "tree at " + hex(*aimm.treeAt) + " bytes " + std::to_string(aimm.tree.size()) + " " + list(words, 0) + "\n";
	}
	out += "list " + list(aimm.list.words, 0) + "\n";
	for (const AimmMap &map : aimm.maps) {
		out += "\nmap {\n\twords " + list(map.words, 1) + "\n" + vectors(map.vectors, 1) + "}\n";
	}
	return out;
}

namespace {

class Reader {
public:
	explicit Reader(Messages &messages) : messages_(messages) {}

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

	// at FIELD [...], or for routes and lines at FIELD [[item] [its vector], ...]
	bool vector(const std::vector<Item> &items, std::map<std::uint32_t, AimmVector> &into, bool ofMap) {
		if (items.size() != 3 || !items[0].is("at") || items[2].kind != Item::Kind::List) {
			return false;
		}
		const auto field = number(items[1]);
		if (!field || (ofMap ? !std::ranges::contains(kMapVectors, *field) : !std::ranges::contains(kHeadVectors, *field)) || into.contains(*field)) {
			messages_.error(items[1].place, "at the place of one of its vectors, once");
			return true;
		}
		AimmVector vector;
		const Items *kind = itemsOf(*field);
		const bool held = kind && !items[2].elements.empty() && items[2].elements.front().size() == 2 && items[2].elements.front()[0].kind == Item::Kind::List;
		if (ofMap && held) {
			for (const auto &element : items[2].elements) {
				if (element.size() != 2) {
					messages_.error(items[2].place, "each item: its words in [ ], then those of its vector in [ ]");
					return true;
				}
				auto item = words(element[0]);
				if (item.size() != kind->size / 4) {
					messages_.error(element[0].place, "an item of " + std::to_string(kind->size / 4) + " words");
					return true;
				}
				std::fill_n(item.begin() + kind->inner / 4, 4, 0u);
				vector.words.insert(vector.words.end(), item.begin(), item.end());
				vector.inner.push_back(words(element[1]));
			}
		} else {
			vector.words = words(items[2]);
			if (kind && !vector.words.empty()) {
				messages_.error(items[2].place, "the items of routes and lines have vectors: [[item] [its vector], ...]");
			}
		}
		into.emplace(*field, std::move(vector));
		return true;
	}

	std::optional<Aimm> run(const Mission &mission) {
		Aimm out;
		for (const Form &form : mission.forms) {
			const auto &items = form.items;
			if (items.empty() || items[0].is("socom") || items[0].is("game") || items[0].is("base") || items[0].is("pin") || items[0].is("names") || items[0].is("text")) {
				continue;
			}
			if (items.size() == 2 && items[0].is("head")) {
				out.head = words(items[1]);
				if (out.head.size() != kHead / 4) {
					messages_.error(items[1].place, "the head has 18 words");
				}
				continue;
			}
			if (vector(items, out.headVectors, false)) {
				continue;
			}
			// tree at PLACE bytes COUNT [words]
			if (items.size() == 6 && items[0].is("tree") && items[1].is("at") && items[3].is("bytes")) {
				const auto at = number(items[2]), size = number(items[4]);
				const auto all = words(items[5]);
				if (at && size && all.size() == (*size + 3) / 4) {
					out.treeAt = *at;
					for (std::size_t i = 0; i < *size; ++i) {
						out.tree.push_back(static_cast<std::byte>(all[i / 4] >> (8 * (i % 4))));
					}
				} else {
					messages_.error(items[0].place, "tree at PLACE bytes COUNT, and as many bytes in words");
				}
				continue;
			}
			if (items.size() == 2 && items[0].is("list")) {
				out.list.words = words(items[1]);
				continue;
			}
			const bool like = items.size() == 4 && items[0].is("map") && items[1].is("like") && items[2].kind == Item::Kind::Record && items[3].kind == Item::Kind::Block;
			if ((items.size() == 2 && items[0].is("map") && items[1].kind == Item::Kind::Block) || like) {
				// map like @N { ... }: a map that is the Nth before it, from @0, with its box, but for what the lines change.
				AimmMap map;
				if (like) {
					auto &boxes = out.headVectors[kHeadVectors[0]].words;
					const std::size_t number = items[2].number;
					if (number >= out.maps.size() || boxes.size() < kBox / 4 * (number + 1)) {
						messages_.error(items[2].place, "like a map that comes before it, from @0, with its box in at 0x28");
						continue;
					}
					map = out.maps[number];
					const std::vector<std::uint32_t> box(boxes.begin() + static_cast<std::ptrdiff_t>(kBox / 4 * number), boxes.begin() + static_cast<std::ptrdiff_t>(kBox / 4 * (number + 1)));
					boxes.insert(boxes.end(), box.begin(), box.end());
				}
				std::map<std::uint32_t, AimmVector> lines;
				bool wordsGiven = false;
				for (const Form &part : items.back().forms) {
					if (part.items.size() == 2 && part.items[0].is("words") && !wordsGiven) {
						wordsGiven = true;
						map.words = words(part.items[1]);
						if (map.words.size() != kRecord / 4) {
							messages_.error(part.items[1].place, "a map's record has 90 words");
						}
						for (const std::uint32_t field : kMapVectors) {
							if (field / 4 + 4 <= map.words.size()) {
								std::fill_n(map.words.begin() + field / 4, 4, 0u);
							}
						}
					} else if (!vector(part.items, lines, true)) {
						messages_.error(part.place, "words [...], or at PLACE [...]");
					}
				}
				if (!wordsGiven && !like) {
					messages_.error(items[0].place, "a map has its words");
				}
				const bool regionsGiven = lines.contains(kRegions);
				for (auto &[field, vector] : lines) {
					map.vectors[field] = std::move(vector);
				}
				// The low six bits of a region's number are its map (docs/re/gameplay-missions.md): those copied are this one's.
				const auto index = static_cast<std::uint32_t>(out.maps.size());
				if (auto found = map.vectors.find(kRegions); found != map.vectors.end()) {
					for (std::size_t at = 0; at < found->second.words.size(); at += kRegion / 4) {
						if (like && !regionsGiven) {
							found->second.words[at] = (found->second.words[at] & ~kMapBits) | index;
						} else if ((found->second.words[at] & kMapBits) != index) {
							messages_.error(items[0].place, "a region of map " + std::to_string(index) + " whose number says another map in its low six bits");
							break;
						}
					}
				}
				out.maps.push_back(std::move(map));
				continue;
			}
			messages_.error(form.place, "head, at, tree, list, or map { ... }");
		}
		for (const std::uint32_t at : kHeadVectors) {
			if (at / 4 + 4 <= out.head.size()) {
				std::fill_n(out.head.begin() + at / 4, 4, 0u);
			}
		}
		if (out.head.size() >= 2) {
			out.head[0] = out.head[1] = 0;
		}
		if (out.maps.size() > kMostMaps) {
			messages_.error({}, "at most 64 maps");
		}
		if (messages_.failed()) {
			return std::nullopt;
		}
		return out;
	}

private:
	Messages &messages_;
};

}  // namespace

std::optional<Aimm> compileAimm(const Mission &mission, Messages &messages) { return Reader(messages).run(mission); }

}  // namespace socom::dsl
