#include "dsl/zanm.h"

#include <algorithm>
#include <set>

namespace socom::dsl {

namespace {

constexpr std::size_t kBlockHead = 0x1C, kRecord = 0x70, kLongRecord = 0x88;
constexpr std::uint16_t kIf = 0x04, kElseIf = 0x05, kElse = 0x06, kEndIf = 0x07, kWaitUntil = 0x12, kWhile = 0x2C, kEndWhile = 0x2D;
constexpr std::array<std::uint32_t, 5> kListFields{0x44, 0x48, 0x50, 0x54, 0x58};
// Commands that nest deeper than this are refused: the disc's go a few deep.
constexpr std::size_t kMostDepth = 64;

std::unexpected<ZanmError> bad(std::string what) { return std::unexpected(ZanmError{std::move(what)}); }

class In {
public:
	explicit In(std::span<const std::byte> data) : data_(data) {}

	std::optional<std::uint32_t> word(std::size_t at) const {
		if (at > data_.size() || data_.size() - at < 4) {
			return std::nullopt;
		}
		return static_cast<std::uint32_t>(data_[at]) | static_cast<std::uint32_t>(data_[at + 1]) << 8 | static_cast<std::uint32_t>(data_[at + 2]) << 16 |
			   static_cast<std::uint32_t>(data_[at + 3]) << 24;
	}
	std::optional<std::uint16_t> half(std::size_t at) const {
		if (at > data_.size() || data_.size() - at < 2) {
			return std::nullopt;
		}
		return static_cast<std::uint16_t>(static_cast<std::uint32_t>(data_[at]) | static_cast<std::uint32_t>(data_[at + 1]) << 8);
	}
	std::optional<std::vector<std::byte>> bytes(std::size_t from, std::size_t to) const {
		if (from > to || to > data_.size()) {
			return std::nullopt;
		}
		return std::vector<std::byte>(data_.begin() + static_cast<std::ptrdiff_t>(from), data_.begin() + static_cast<std::ptrdiff_t>(to));
	}
	std::size_t size() const { return data_.size(); }

private:
	std::span<const std::byte> data_;
};

// The part after the symbols begins with the list of the tracks of things that move (docs/re/scenes.md), each with the place
// of its keys at 24: places in the entry, held here from the part's start, so that they move with it.
constexpr std::size_t kTrackKeys = 0x24, kTrackHead = 0x28;

std::uint32_t partWord(const std::vector<std::byte> &part, std::size_t at) {
	return static_cast<std::uint32_t>(part[at]) | static_cast<std::uint32_t>(part[at + 1]) << 8 | static_cast<std::uint32_t>(part[at + 2]) << 16 |
		   static_cast<std::uint32_t>(part[at + 3]) << 24;
}

void partPut(std::vector<std::byte> &part, std::size_t at, std::uint32_t value) {
	for (std::size_t i = 0; i < 4; ++i) {
		part[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

// From places in the entry to places in the part, or why not.
std::optional<std::string> tracksFrom(std::vector<std::byte> &part, std::size_t listEnd, std::uint32_t partAt) {
	if (listEnd % 4 != 0 || listEnd > part.size()) {
		return "the list of tracks";
	}
	std::set<std::uint32_t> done;
	for (std::size_t item = 0; item < listEnd; item += 4) {
		const std::uint32_t track = partWord(part, item);
		if (track < partAt || track - partAt < listEnd || track - partAt > part.size() - kTrackHead) {
			return "a track outside the part after the symbols";
		}
		const std::uint32_t own = track - partAt;
		partPut(part, item, own);
		if (!done.insert(own).second) {
			continue;
		}
		const std::uint32_t keys = partWord(part, own + kTrackKeys);
		if (keys < partAt || keys - partAt > part.size()) {
			return "the keys of a track outside the part after the symbols";
		}
		partPut(part, own + kTrackKeys, keys - partAt);
	}
	return std::nullopt;
}

// And back, where the part now is.
std::vector<std::byte> tracksAt(std::vector<std::byte> part, std::size_t listEnd, std::uint32_t partAt) {
	std::set<std::uint32_t> done;
	for (std::size_t item = 0; item + 4 <= std::min(listEnd, part.size()); item += 4) {
		const std::uint32_t own = partWord(part, item);
		partPut(part, item, own + partAt);
		if (own <= part.size() - std::min(part.size(), kTrackHead) && done.insert(own).second) {
			partPut(part, own + kTrackKeys, partWord(part, own + kTrackKeys) + partAt);
		}
	}
	return part;
}

class Out {
public:
	std::size_t size() const { return bytes_.size(); }
	void word(std::uint32_t value) {
		for (int i = 0; i < 4; ++i) {
			bytes_.push_back(static_cast<std::byte>(value >> (8 * i)));
		}
	}
	void half(std::uint16_t value) {
		bytes_.push_back(static_cast<std::byte>(value));
		bytes_.push_back(static_cast<std::byte>(value >> 8));
	}
	void put(std::size_t at, std::uint32_t value) {
		for (std::size_t i = 0; i < 4; ++i) {
			bytes_[at + i] = static_cast<std::byte>(value >> (8 * i));
		}
	}
	std::uint32_t get(std::size_t at) const {
		return static_cast<std::uint32_t>(bytes_[at]) | static_cast<std::uint32_t>(bytes_[at + 1]) << 8 | static_cast<std::uint32_t>(bytes_[at + 2]) << 16 |
			   static_cast<std::uint32_t>(bytes_[at + 3]) << 24;
	}
	void add(std::span<const std::byte> more) { bytes_.insert(bytes_.end(), more.begin(), more.end()); }
	void zeros(std::size_t count) { bytes_.resize(bytes_.size() + count); }
	std::vector<std::byte> take() { return std::move(bytes_); }

private:
	std::vector<std::byte> bytes_;
};

std::expected<std::vector<Command>, ZanmError> readCommands(const In &in, std::size_t at, std::size_t end, std::size_t depth) {
	if (depth > kMostDepth) {
		return bad("commands nested too deep");
	}
	std::vector<Command> out;
	while (at < end) {
		const auto number = in.half(at), size = in.half(at + 2);
		if (!number || !size) {
			return bad("a command is outside");
		}
		const std::size_t words = *size >> 4;
		if (words == 0 || 4 * words > end - at) {
			return bad("a command is outside its block");
		}
		Command command{*number, static_cast<std::uint8_t>(*size & 15), {}, std::nullopt};
		const auto inner = conditionsAt(*number);
		const std::size_t head = inner && 4 * words > *inner ? *inner : 4 * words;
		for (std::size_t i = 4; i < head; i += 4) {
			command.words.push_back(*in.word(at + i));
		}
		if (inner && 4 * words > *inner) {
			auto conditions = readCommands(in, at + *inner, at + 4 * words, depth + 1);
			if (!conditions) {
				return std::unexpected(conditions.error());
			}
			command.conditions = std::move(*conditions);
		}
		out.push_back(std::move(command));
		at += 4 * words;
	}
	return out;
}

void writeCommands(const std::vector<Command> &commands, std::size_t block, Out &out, std::uint32_t &depth) {
	std::vector<std::size_t> whiles;
	for (const Command &command : commands) {
		const std::size_t start = out.size();
		out.word(0);
		for (const std::uint32_t word : command.words) {
			out.word(word);
		}
		if (command.conditions) {
			std::uint32_t own = 0;
			writeCommands(*command.conditions, block, out, own);
		}
		const auto words = static_cast<std::uint32_t>((out.size() - start) / 4);
		out.put(start, command.number | (words << 4 | command.flags) << 16);
		const bool operands = out.size() - start > 4;
		switch (command.number & 0xFF) {
		case kIf:
			++depth;
			if (operands) {
				out.put(start + 4, depth);
			}
			break;
		case kElseIf:
		case kElse:
			if (operands) {
				out.put(start + 4, depth);
			}
			break;
		case kEndIf:
			if (operands) {
				out.put(start + 4, depth);
			}
			depth = depth > 0 ? depth - 1 : 0;
			break;
		case kWhile: whiles.push_back(start); break;
		case kEndWhile:
			if (!whiles.empty() && operands) {
				const std::size_t opening = whiles.back();
				whiles.pop_back();
				if (out.size() - opening > 4) {
					out.put(opening + 4, static_cast<std::uint32_t>(start - block) << 16 | (out.get(opening + 4) & 0xFFFF));
				}
				out.put(start + 4, static_cast<std::uint32_t>(opening - block) << 16 | (out.get(start + 4) & 0xFFFF));
			}
			break;
		default: break;
		}
	}
}

std::expected<Script, ZanmError> readScript(const In &in, std::size_t at, std::size_t following) {
	const auto symbolsAt = in.word(at + 0x28), count = in.word(at + 0x2C), codeAt = in.word(at + 0x60), codeLength = in.word(at + 0x64);
	if (!symbolsAt || !count || !codeAt || !codeLength) {
		return bad("a script's record is outside");
	}
	Script out;
	out.coded = *codeAt != 0 || *codeLength != 0;
	const std::size_t code = out.coded ? *codeAt : following;
	if (!(at < *symbolsAt && *symbolsAt <= code) || *codeLength > following || code > following - *codeLength) {
		return bad("a script's parts are out of order");
	}
	const std::size_t recordSize = *symbolsAt - at;
	if (recordSize != kRecord && recordSize != kLongRecord) {
		return bad("a script's record is neither 70 nor 88 bytes");
	}
	if (*count > (code - *symbolsAt) / 2) {
		return bad("a script's symbols run into its code");
	}
	out.record = *in.bytes(at, *symbolsAt);
	const std::size_t listsAt = *symbolsAt + 2 * *count;
	for (std::uint32_t i = 0; i < *count; ++i) {
		out.symbols.push_back(*in.half(*symbolsAt + 2 * i));
	}
	out.lists = *in.bytes(listsAt, code);
	for (const std::uint32_t field : kListFields) {
		const std::uint32_t value = *in.word(at + field);
		if (value != 0) {
			if (value < *symbolsAt || value > code) {
				return bad("a script's list is not between its symbols and its code");
			}
			out.places[field] = value - *symbolsAt;
		}
	}
	if (recordSize == kLongRecord) {
		if (const std::uint32_t inner = *in.word(at + 0x34); inner != 0) {
			if (inner < at || inner > *symbolsAt) {
				return bad("a script's record points outside itself");
			}
			out.inner = inner - static_cast<std::uint32_t>(at);
		}
	}
	for (std::size_t block = code; block < code + *codeLength;) {
		const auto length = in.word(block + 12);
		if (!length || *length < kBlockHead || *length > code + *codeLength - block) {
			return bad("a block is outside its script's code");
		}
		Block one;
		for (std::size_t i = 0; i < one.head.size(); ++i) {
			one.head[i] = *in.word(block + 4 * i);
		}
		auto commands = readCommands(in, block + kBlockHead, block + *length, 0);
		if (!commands) {
			return std::unexpected(commands.error());
		}
		one.commands = std::move(*commands);
		out.blocks.push_back(std::move(one));
		block += *length;
	}
	out.after = *in.bytes(code + *codeLength, following);
	return out;
}

// Code at a multiple of 4, for its words. Not more: a working entry of gameplay-re's has code off 16, and filling up to 16 would
// lengthen the last list, which the game sizes by where the code begins.
constexpr std::size_t kCodeAlignment = 4;

std::size_t writeScript(const Script &script, Out &out) {
	const std::size_t at = out.size();
	out.add(script.record);
	const std::size_t symbolsAt = out.size();
	for (const std::uint16_t symbol : script.symbols) {
		out.half(symbol);
	}
	out.add(script.lists);
	while (script.coded && out.size() % kCodeAlignment != 0) {
		out.add(std::vector<std::byte>{std::byte{0}});
	}
	const std::size_t code = out.size();
	for (const Block &block : script.blocks) {
		const std::size_t start = out.size();
		for (const std::uint32_t word : block.head) {
			out.word(word);
		}
		std::uint32_t depth = 0;
		writeCommands(block.commands, start, out, depth);
		out.put(start + 12, static_cast<std::uint32_t>(out.size() - start));
	}
	out.put(at + 0x28, static_cast<std::uint32_t>(symbolsAt));
	out.put(at + 0x2C, static_cast<std::uint32_t>(script.symbols.size()));
	for (const auto &[field, offset] : script.places) {
		out.put(at + field, static_cast<std::uint32_t>(symbolsAt + offset));
	}
	if (script.inner) {
		out.put(at + 0x34, static_cast<std::uint32_t>(at + *script.inner));
	}
	out.put(at + 0x60, script.coded ? static_cast<std::uint32_t>(code) : 0);
	out.put(at + 0x64, static_cast<std::uint32_t>(out.size() - code));
	out.add(script.after);
	return at;
}

}  // namespace

std::optional<std::size_t> conditionsAt(std::uint16_t number) {
	switch (number & 0xFF) {
	case kIf:
	case kElseIf:
	case kWhile: return 8;
	case kWaitUntil: return 12;
	default: return std::nullopt;
	}
}

std::expected<Zanm, ZanmError> readZanm(std::span<const std::byte> entry) {
	const In in(entry);
	const auto form = in.word(4);
	if (!form || in.size() < 0x60) {
		return bad("shorter than its header");
	}
	const std::size_t shift = *form == 0x18 ? 4 : 0;
	const auto word = [&](std::size_t i) { return in.word(4 * i + shift); };
	const auto symbolsAt = word(8), symbolsEnd = word(9), middleA = word(10), middleB = word(11), middleSize = word(12);
	const auto listAt = word(16), listEnd = word(17), first = word(18);
	if (!symbolsAt || !symbolsEnd || !middleA || !middleB || !middleSize || !listAt || !listEnd || !first) {
		return bad("shorter than its header");
	}
	Zanm out;
	out.listed = *symbolsAt != 0;
	if (out.listed) {
		const auto self = in.word(*symbolsAt), count = in.word(*symbolsAt + 4);
		if (!self || !count || *self != *symbolsAt + 8 || *count > (in.size() - *symbolsAt - 8) / 4 || *symbolsAt + 8 + 4 * std::size_t{*count} != *symbolsEnd) {
			return bad("the list of symbols");
		}
		for (std::uint32_t i = 0; i < *count; ++i) {
			out.symbols.push_back(*in.word(*symbolsAt + 8 + 4 * i));
		}
	}
	const std::size_t headerEnd = out.listed ? *symbolsAt : *symbolsEnd;
	if (headerEnd < 0x60 + shift || headerEnd > in.size()) {
		return bad("the header");
	}
	out.header = *in.bytes(0, headerEnd);
	auto middle = in.bytes(*symbolsEnd, *listAt);
	if (!middle || *middleA < *symbolsEnd || *middleB < *symbolsEnd || *middleA - *symbolsEnd > middle->size() || *middleB - *symbolsEnd > middle->size() ||
		(*middleSize != 0 && *middleSize != middle->size())) {
		return bad("the part after the symbols");
	}
	out.middle = std::move(*middle);
	out.middlePlaces = {*middleA - *symbolsEnd, *middleB - *symbolsEnd};
	if (const auto wrong = tracksFrom(out.middle, out.middlePlaces[0], *symbolsEnd)) {
		return bad(*wrong);
	}
	if (*listEnd < *listAt || (*listEnd - *listAt) % 4 != 0 || *listEnd > in.size()) {
		return bad("the list of scripts");
	}
	std::vector<std::size_t> starts;
	for (std::size_t at = *listAt; at < *listEnd; at += 4) {
		starts.push_back(*in.word(at));
	}
	if (!starts.empty() && starts.front() != *first) {
		return bad("the first script");
	}
	if (!std::ranges::is_sorted(starts) || std::ranges::adjacent_find(starts) != starts.end() || (!starts.empty() && starts.front() < *listEnd)) {
		return bad("scripts out of order");
	}
	std::size_t tailAt = in.size();
	if (shift != 0) {
		tailAt = *in.word(0x14);
		if (tailAt > in.size() || (!starts.empty() && tailAt < starts.back())) {
			return bad("the tail");
		}
		out.tail = *in.bytes(tailAt, in.size());
	}
	// Every part lies between the list's end and the tail.
	if ((!starts.empty() && starts.back() > tailAt) || *listEnd > (starts.empty() ? tailAt : starts.front())) {
		return bad("scripts outside the entry");
	}
	if (starts.empty()) {
		if (*first < headerEnd) {
			return bad("word 48");
		}
		out.firstAfterHeader = *first - static_cast<std::uint32_t>(headerEnd);
		out.gap = *in.bytes(*listEnd, tailAt);
	} else {
		out.gap = *in.bytes(*listEnd, starts.front());
	}
	for (std::size_t i = 0; i < starts.size(); ++i) {
		auto script = readScript(in, starts[i], i + 1 < starts.size() ? starts[i + 1] : tailAt);
		if (!script) {
			return std::unexpected(script.error());
		}
		out.scripts.push_back(std::move(*script));
	}
	return out;
}

std::vector<std::byte> writeZanm(const Zanm &zanm) {
	Out out;
	out.add(zanm.header);
	const std::size_t shift = zanm.header.size() >= 8 && out.get(4) == 0x18 ? 4 : 0;
	const std::size_t symbolsAt = out.size();
	if (zanm.listed) {
		out.word(static_cast<std::uint32_t>(symbolsAt + 8));
		out.word(static_cast<std::uint32_t>(zanm.symbols.size()));
		for (const std::uint32_t symbol : zanm.symbols) {
			out.word(symbol);
		}
	}
	const std::size_t symbolsEnd = out.size();
	out.add(tracksAt(zanm.middle, zanm.middlePlaces[0], static_cast<std::uint32_t>(symbolsEnd)));
	const std::size_t listAt = out.size();
	out.zeros(4 * zanm.scripts.size());
	const std::size_t listEnd = out.size();
	out.add(zanm.gap);
	std::vector<std::size_t> starts;
	for (const Script &script : zanm.scripts) {
		starts.push_back(writeScript(script, out));
	}
	for (std::size_t i = 0; i < starts.size(); ++i) {
		out.put(listAt + 4 * i, static_cast<std::uint32_t>(starts[i]));
	}
	const std::size_t tailAt = out.size();
	if (zanm.tail) {
		out.add(*zanm.tail);
	}
	const auto put = [&](std::size_t i, std::size_t value) { out.put(4 * i + shift, static_cast<std::uint32_t>(value)); };
	// Words 0 to 3 are the same in both forms; the longer one has the place of its tail at 14.
	out.put(12, static_cast<std::uint32_t>(out.size() - 0x10));
	if (zanm.tail) {
		out.put(0x14, static_cast<std::uint32_t>(tailAt));
	}
	put(8, zanm.listed ? symbolsAt : 0);
	put(9, symbolsEnd);
	put(10, symbolsEnd + zanm.middlePlaces[0]);
	put(11, symbolsEnd + zanm.middlePlaces[1]);
	if (!zanm.middle.empty()) {
		put(12, zanm.middle.size());
	}
	put(16, listAt);
	put(17, listEnd);
	put(18, starts.empty() ? zanm.header.size() + zanm.firstAfterHeader.value_or(0) : starts.front());
	return out.take();
}

}  // namespace socom::dsl
