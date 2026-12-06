#include "formats/zrdr.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <optional>

namespace socom::formats {

namespace {

constexpr std::size_t kTable = 0x40, kMostDepth = 64;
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

}  // namespace socom::formats
