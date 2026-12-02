#include "dsl/zrdr.h"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cstdio>
#include <map>
#include <set>

namespace socom::dsl {

namespace {

constexpr std::size_t kTable = 0x40, kMostDepth = 64, kAlignment = 16;
constexpr std::uint32_t kStrings = 0x10, kStringsAgain = 0x14;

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
	std::optional<std::uint16_t> half(std::size_t at) const {
		if (at > bytes_.size() || bytes_.size() - at < 2) {
			return std::nullopt;
		}
		return static_cast<std::uint16_t>(static_cast<std::uint32_t>(bytes_[at]) | static_cast<std::uint32_t>(bytes_[at + 1]) << 8);
	}
	std::size_t size() const { return bytes_.size(); }
	std::span<const std::byte> bytes() const { return bytes_; }

private:
	std::span<const std::byte> bytes_;
};

class Reader {
public:
	Reader(const In &in, const std::map<std::uint32_t, std::uint32_t> &strings) : in_(in), strings_(strings), budget_(in.size() / 8) {}

	std::expected<std::vector<ZrdrNode>, std::string> array(std::size_t at, std::size_t count, std::size_t depth) {
		if (depth > kMostDepth || count > budget_ || at > in_.size() || (in_.size() - at) / 8 < count) {
			return std::unexpected("a list outside, or nested too deep");
		}
		budget_ -= count;
		std::vector<ZrdrNode> out;
		for (std::size_t i = 0; i < count; ++i) {
			const std::size_t place = at + 8 * i;
			ZrdrNode node;
			node.type = *in_.half(place);
			const std::uint16_t children = *in_.half(place + 2);
			const std::uint32_t value = *in_.word(place + 4);
			switch (node.kind()) {
			case ZrdrNode::Kind::List:
				if (children > 0) {
					auto kids = array(value, children, depth + 1);
					if (!kids) {
						return std::unexpected(kids.error());
					}
					node.children = std::move(*kids);
				}
				break;
			case ZrdrNode::Kind::String: {
				const auto found = strings_.find(value);
				if (found == strings_.end() || children != 0) {
					return std::unexpected("a string that is not in the table");
				}
				node.string = found->second;
				break;
			}
			case ZrdrNode::Kind::Integer:
			case ZrdrNode::Kind::Float:
				if (children != 0) {
					return std::unexpected("a number with children");
				}
				node.value = value;
				break;
			default: return std::unexpected("a node of no kind that is known");
			}
			out.push_back(std::move(node));
		}
		return out;
	}

private:
	const In &in_;
	const std::map<std::uint32_t, std::uint32_t> &strings_;
	std::size_t budget_;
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
	void node(std::size_t at, std::uint16_t type, std::uint16_t count, std::uint32_t value) {
		bytes_[at] = static_cast<std::byte>(type);
		bytes_[at + 1] = static_cast<std::byte>(type >> 8);
		bytes_[at + 2] = static_cast<std::byte>(count);
		bytes_[at + 3] = static_cast<std::byte>(count >> 8);
		put(at + 4, value);
	}
	void grow(std::size_t count) { bytes_.resize(bytes_.size() + count); }
	void text(const std::string &text) {
		std::ranges::transform(text, std::back_inserter(bytes_), [](char c) { return static_cast<std::byte>(c); });
		bytes_.push_back(std::byte{0});
	}
	std::vector<std::byte> take() { return std::move(bytes_); }

private:
	std::vector<std::byte> bytes_;
};

// A list's children are placed when the list is reached, node by node, depth first; an empty one points where the next would be.
void lay(const std::vector<ZrdrNode> &nodes, std::size_t at, const std::vector<std::uint32_t> &places, Out &out) {
	for (std::size_t i = 0; i < nodes.size(); ++i) {
		const ZrdrNode &node = nodes[i];
		const std::size_t place = at + 8 * i;
		switch (node.kind()) {
		case ZrdrNode::Kind::List: {
			const std::size_t children = out.size();
			out.node(place, node.type, static_cast<std::uint16_t>(node.children.size()), static_cast<std::uint32_t>(children));
			if (!node.children.empty()) {
				out.grow(8 * node.children.size());
				lay(node.children, children, places, out);
			}
			break;
		}
		case ZrdrNode::Kind::String: out.node(place, node.type, 0, node.string < places.size() ? places[node.string] : 0); break;
		default: out.node(place, node.type, 0, node.value); break;
		}
	}
}

}  // namespace

std::expected<Zrdr, std::string> readZrdr(std::span<const std::byte> entry) {
	const In in(entry);
	if (entry.size() < kTable) {
		return std::unexpected("shorter than its head");
	}
	Zrdr out;
	for (std::size_t at = 8; at < kTable; at += 4) {
		out.head.push_back(*in.word(at));
	}
	const std::uint32_t first = *in.word(kStrings);
	if (first < kTable || (first - kTable) % 4 != 0 || first > entry.size() || *in.word(kStringsAgain) != first) {
		return std::unexpected("the table of strings");
	}
	out.head[(kStrings - 8) / 4] = out.head[(kStringsAgain - 8) / 4] = 0;
	std::map<std::uint32_t, std::uint32_t> strings;
	for (std::size_t at = kTable; at < first; at += 4) {
		const std::uint32_t place = *in.word(at);
		const auto begin = entry.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(place, entry.size()));
		const auto end = std::find(begin, entry.end(), std::byte{0});
		if (place >= entry.size() || end == entry.end()) {
			return std::unexpected("a string outside");
		}
		std::string text;
		std::transform(begin, end, std::back_inserter(text), [](std::byte b) { return static_cast<char>(b); });
		strings.emplace(place, static_cast<std::uint32_t>(out.strings.size()));
		out.strings.push_back(std::move(text));
	}
	out.top.type = *in.half(0);
	const std::uint16_t count = *in.half(2);
	Reader reader(in, strings);
	auto children = count > 0 ? reader.array(*in.word(4), count, 0) : std::expected<std::vector<ZrdrNode>, std::string>(std::vector<ZrdrNode>{});
	if (!children) {
		return std::unexpected(children.error());
	}
	out.top.children = std::move(*children);
	return out;
}

std::vector<std::byte> writeZrdr(const Zrdr &zrdr) {
	Out out;
	out.add(0);
	out.add(0);
	for (std::size_t i = 0; i < (kTable - 8) / 4; ++i) {
		out.add(i < zrdr.head.size() ? zrdr.head[i] : 0);
	}
	const auto first = static_cast<std::uint32_t>(kTable + 4 * zrdr.strings.size());
	out.put(kStrings, first);
	out.put(kStringsAgain, first);
	out.grow(4 * zrdr.strings.size());
	std::vector<std::uint32_t> places;
	for (std::size_t i = 0; i < zrdr.strings.size(); ++i) {
		places.push_back(static_cast<std::uint32_t>(out.size()));
		out.put(kTable + 4 * i, places.back());
		out.text(zrdr.strings[i]);
	}
	out.grow((kAlignment - out.size() % kAlignment) % kAlignment);
	const std::size_t top = out.size();
	out.node(0, zrdr.top.type, static_cast<std::uint16_t>(zrdr.top.children.size()), static_cast<std::uint32_t>(top));
	out.grow(8 * zrdr.top.children.size());
	lay(zrdr.top.children, top, places, out);
	return out.take();
}

namespace {

std::string quoted(const std::string &text) {
	std::string out = "\"";
	for (const char c : text) {
		if (c == '"' || c == '\\') {
			out += '\\';
		}
		out += c == '\n' ? std::string("\\n") : std::string(1, c);
	}
	return out + "\"";
}

std::string real(std::uint32_t bits) {
	const float value = std::bit_cast<float>(bits);
	std::array<char, 64> text{};
	const auto [end, error] = std::to_chars(text.data(), text.data() + text.size(), value, std::chars_format::fixed);
	std::string out = error == std::errc{} ? std::string(text.data(), end) : "nan";
	if (!out.contains('.')) {
		out += ".0";
	}
	return out;
}

// Whether the table is in the order of first use, which the source keeps without saying it.
void firstUse(const std::vector<ZrdrNode> &nodes, std::vector<std::uint32_t> &order, std::set<std::uint32_t> &seen) {
	for (const ZrdrNode &node : nodes) {
		if (node.kind() == ZrdrNode::Kind::String && seen.insert(node.string).second) {
			order.push_back(node.string);
		}
		if (node.kind() == ZrdrNode::Kind::List) {
			firstUse(node.children, order, seen);
		}
	}
}

class Writer {
public:
	Writer(const Zrdr &zrdr, bool inOrder) : zrdr_(zrdr), inOrder_(inOrder) {}

	std::string run() {
		nodes(zrdr_.top.children, 1);
		if (inOrder_) {
			comments(static_cast<std::uint32_t>(zrdr_.strings.size()), 1);
		}
		return std::move(out_);
	}

private:
	// Strings that no node names, before the one whose first use comes now.
	void comments(std::uint32_t upTo, int depth) {
		for (; next_ < upTo; ++next_) {
			if (!used_.contains(next_)) {
				out_ += std::string(static_cast<std::size_t>(depth), '\t') + "comment " + quoted(zrdr_.strings[next_]) + "\n";
			}
		}
	}

	void nodes(const std::vector<ZrdrNode> &all, int depth) {
		const std::string indent(static_cast<std::size_t>(depth), '\t');
		for (const ZrdrNode &node : all) {
			// A type with flags comes after the value, where a minus can only be a sign.
			const std::string type = (node.type & 0xFF80) != 0 ? " as " + std::to_string(node.type) : "";
			switch (node.kind()) {
			case ZrdrNode::Kind::String:
				if (inOrder_ && node.string >= next_) {
					comments(node.string, depth);
					next_ = node.string + 1;
				}
				out_ += indent + quoted(zrdr_.strings[node.string]) + type + "\n";
				break;
			case ZrdrNode::Kind::Integer: out_ += indent + std::to_string(static_cast<std::int32_t>(node.value)) + type + "\n"; break;
			case ZrdrNode::Kind::Float: out_ += indent + real(node.value) + type + "\n"; break;
			case ZrdrNode::Kind::List:
				out_ += indent + "{\n";
				nodes(node.children, depth + 1);
				out_ += indent + "}" + type + "\n";
				break;
			}
		}
	}

public:
	std::set<std::uint32_t> used_;

private:
	const Zrdr &zrdr_;
	bool inOrder_;
	std::uint32_t next_ = 0;
	std::string out_;
};

}  // namespace

std::string decompileZrdr(const Zrdr &zrdr, const std::string &game, const std::string &base, const Pin &pin) {
	std::vector<std::uint32_t> order;
	std::set<std::uint32_t> seen;
	firstUse(zrdr.top.children, order, seen);
	const bool inOrder = std::ranges::is_sorted(order);
	std::string out = "socom-mission 1\ngame " + game + "\nbase \"" + base + "\"\npin " + pin.file + " " + pin.entry + " " + pin.type + " " + pin.hash + "\n\n";
	std::string head = "[";
	for (std::size_t i = 0; i < zrdr.head.size(); ++i) {
		std::array<char, 16> text{};
		std::snprintf(text.data(), text.size(), "0x%08X", zrdr.head[i]);
		head += (i == 0 ? "" : " ") + std::string(text.data());
	}
	out += "head " + head + "]\n";
	if (!inOrder) {
		// Strings in an order of their own, said here.
		out += "strings [";
		for (std::size_t i = 0; i < zrdr.strings.size(); ++i) {
			out += (i == 0 ? "\n\t" : ",\n\t") + quoted(zrdr.strings[i]);
		}
		out += "]\n";
	}
	Writer writer(zrdr, inOrder);
	writer.used_ = seen;
	out += "tree " + std::to_string(zrdr.top.type) + " {\n" + writer.run() + "}\n";
	return out;
}

namespace {

class Compiler {
public:
	Compiler(Messages &messages) : messages_(messages) {}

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

	std::uint32_t string(const std::string &text, const Place &place) {
		if (const auto found = index_.find(text); found != index_.end()) {
			return found->second;
		}
		if (fixed_) {
			messages_.error(place, "a string that the list of strings does not have");
			return 0;
		}
		index_.emplace(text, static_cast<std::uint32_t>(table_.size()));
		table_.push_back(text);
		return static_cast<std::uint32_t>(table_.size() - 1);
	}

	std::vector<ZrdrNode> nodes(const std::vector<Form> &forms, std::size_t depth) {
		std::vector<ZrdrNode> out;
		if (depth > kMostDepth) {
			messages_.error({}, "nested too deep");
			return out;
		}
		for (const Form &form : forms) {
			auto items = form.items;
			if (items.size() == 2 && items[0].is("comment") && items[1].kind == Item::Kind::Text) {
				(void)string(items[1].text, items[1].place);
				continue;
			}
			std::optional<std::uint16_t> type;
			if (items.size() == 3 && items[1].is("as")) {
				if (const auto value = whole(items[2], 0, 0xFFFF)) {
					type = static_cast<std::uint16_t>(*value);
				}
				items.resize(1);
			}
			if (items.size() != 1) {
				messages_.error(form.place, "a node: a text, a number, or { }, one to a line");
				continue;
			}
			const Item &item = items[0];
			ZrdrNode node;
			if (item.kind == Item::Kind::Text) {
				node.type = static_cast<std::uint16_t>(ZrdrNode::Kind::String);
				node.string = string(item.text, item.place);
			} else if (item.kind == Item::Kind::Block) {
				node.type = static_cast<std::uint16_t>(ZrdrNode::Kind::List);
				node.children = nodes(item.forms, depth + 1);
			} else if (item.kind == Item::Kind::Number && item.text.contains('.')) {
				float value = 0;
				const auto [stop, error] = std::from_chars(item.text.data(), item.text.data() + item.text.size(), value);
				if (error != std::errc{} || stop != item.text.data() + item.text.size()) {
					messages_.error(item.place, "a number with a point");
				}
				node.type = static_cast<std::uint16_t>(ZrdrNode::Kind::Float);
				node.value = std::bit_cast<std::uint32_t>(value);
			} else if (const auto value = whole(item, -2147483648LL, 2147483647LL)) {
				node.type = static_cast<std::uint16_t>(ZrdrNode::Kind::Integer);
				node.value = static_cast<std::uint32_t>(static_cast<std::int32_t>(*value));
			}
			if (type) {
				if ((*type & 0x7F) != (node.type & 0x7F)) {
					messages_.error(form.place, "as a type of another kind");
				}
				node.type = *type;
			}
			out.push_back(std::move(node));
		}
		if (out.size() > 0xFFFF) {
			messages_.error(forms.back().place, "more than 65535 nodes in one list");
		}
		return out;
	}

	std::optional<Zrdr> run(const Mission &mission) {
		Zrdr out;
		for (const Form &form : mission.forms) {
			const auto &items = form.items;
			if (items.empty() || items[0].is("socom") || items[0].is("game") || items[0].is("base") || items[0].is("pin") || items[0].is("names") || items[0].is("text")) {
				continue;
			}
			if (items.size() == 2 && items[0].is("head") && items[1].kind == Item::Kind::List) {
				for (const auto &element : items[1].elements) {
					for (const Item &item : element) {
						out.head.push_back(static_cast<std::uint32_t>(whole(item, 0, 0xFFFFFFFF).value_or(0)));
					}
				}
				if (out.head.size() != (kTable - 8) / 4) {
					messages_.error(items[1].place, "the head has 14 words");
				}
				continue;
			}
			if (items.size() == 2 && items[0].is("strings") && items[1].kind == Item::Kind::List) {
				for (const auto &element : items[1].elements) {
					if (element.size() != 1 || element[0].kind != Item::Kind::Text) {
						messages_.error(items[1].place, "strings: texts in quotes");
						break;
					}
					(void)string(element[0].text, element[0].place);
				}
				fixed_ = true;
				continue;
			}
			if (items.size() == 3 && items[0].is("tree") && items[2].kind == Item::Kind::Block) {
				out.top.type = static_cast<std::uint16_t>(whole(items[1], 0, 0xFFFF).value_or(4));
				out.top.children = nodes(items[2].forms, 1);
				continue;
			}
			messages_.error(form.place, "head, strings, or tree TYPE { ... }");
		}
		if (out.head.size() >= 4) {
			out.head[(kStrings - 8) / 4] = out.head[(kStringsAgain - 8) / 4] = 0;
		}
		out.strings = std::move(table_);
		if (messages_.failed()) {
			return std::nullopt;
		}
		return out;
	}

private:
	Messages &messages_;
	std::vector<std::string> table_;
	std::map<std::string, std::uint32_t> index_;
	bool fixed_ = false;
};

}  // namespace

std::optional<Zrdr> compileZrdr(const Mission &mission, Messages &messages) { return Compiler(messages).run(mission); }

}  // namespace socom::dsl
