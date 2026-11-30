#include "formats/script.h"

#include <cmath>
#include <string>

#include "formats/node.h"

namespace socom::formats {

namespace {

constexpr std::size_t kHeader = 0x50, kAnimation = 0x68, kBlock = 0x1C, kObject = 8;
constexpr std::uint32_t kPosition = 0x15, kRotation = 0x16;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "script: " + what}; }

std::uint32_t le16(std::span<const std::byte> bytes, std::size_t at) { return std::to_integer<std::uint32_t>(bytes[at]) | std::to_integer<std::uint32_t>(bytes[at + 1]) << 8; }

std::optional<std::array<float, 3>> vector(std::span<const std::byte> bytes, std::size_t at) {
	std::array<float, 3> out{};
	for (std::size_t k = 0; k < 3; ++k) {
		out[k] = std::bit_cast<float>(le32(bytes, at + 4 * k));
		if (!(std::abs(out[k]) < 1e6f)) {
			return std::nullopt;
		}
	}
	return out;
}

}  // namespace

std::expected<std::optional<Placing>, Error> findPlacing(std::span<const std::byte> entry, std::uint32_t name) {
	if (entry.size() < kHeader) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	// Some have a word more.
	const std::size_t shift = le32(entry, 4) == 0x18 ? 4 : 0;
	const std::size_t symbolList = le32(entry, 0x20 + shift);
	if (!node::fits(entry, symbolList, 8)) {
		return std::unexpected(corrupt("symbols"));
	}
	const std::size_t symbols = le32(entry, symbolList), symbolCount = le32(entry, symbolList + 4);
	if (symbolCount > entry.size() / 4 || !node::fits(entry, symbols, 4 * symbolCount)) {
		return std::unexpected(corrupt("symbols"));
	}
	const auto animations = node::readList(entry, 0x40 + shift);
	if (!animations) {
		return std::unexpected(animations.error());
	}
	// Hostile scripts could share their code.
	std::size_t budget = entry.size();
	for (const std::size_t animation : *animations) {
		if (!node::fits(entry, animation, kAnimation)) {
			return std::unexpected(corrupt("animation outside the entry"));
		}
		const std::size_t own = le32(entry, animation + 0x28), ownCount = le32(entry, animation + 0x2C);
		const std::size_t objects = le32(entry, animation + 0x44), objectCount = std::to_integer<std::size_t>(entry[animation + 0x3A]);
		const std::size_t code = le32(entry, animation + 0x60), length = le32(entry, animation + 0x64);
		if (ownCount > entry.size() / 2 || !node::fits(entry, own, 2 * ownCount) || (objectCount != 0 && !node::fits(entry, objects, kObject * objectCount)) ||
			!node::fits(entry, code, length) || length > budget) {
			return std::unexpected(corrupt("animation"));
		}
		budget -= length;
		// Which object of the script has the name.
		std::optional<std::size_t> wanted;
		for (std::size_t i = 0; i < objectCount && !wanted; ++i) {
			const std::size_t symbol = le32(entry, objects + kObject * i) >> 8 & 0xFF;
			const std::size_t number = symbol < ownCount ? le16(entry, own + 2 * symbol) : symbolCount;
			wanted = number < symbolCount && le32(entry, symbols + 4 * number) == name ? std::optional(i) : std::nullopt;
		}
		std::optional<std::array<float, 3>> position, rotation;
		for (std::size_t block = code; wanted && block < code + length;) {
			const std::size_t size = node::fits(entry, block, kBlock) ? le32(entry, block + 0xC) : 0;
			if (size < kBlock || size > code + length - block) {
				return std::unexpected(corrupt("block"));
			}
			for (std::size_t at = block + kBlock; at < block + size;) {
				const std::size_t words = block + size - at >= 4 ? le16(entry, at + 2) >> 4 : 0;
				if (words == 0 || 4 * words > block + size - at) {
					return std::unexpected(corrupt("command"));
				}
				const std::uint32_t command = le16(entry, at);
				if ((command == kPosition || command == kRotation) && words >= 5 && le32(entry, at + 4) >> 16 == *wanted) {
					(command == kPosition ? position : rotation) = vector(entry, at + 8);
				}
				at += 4 * words;
			}
			block += size;
		}
		if (position && rotation) {
			// They look along their own -z.
			constexpr float kHalf = 3.14159265f;
			return Placing{*position, std::remainder((*rotation)[1] + kHalf, 2 * kHalf)};
		}
	}
	return std::nullopt;
}

namespace {

// Whether commands use up the words from one place to another, with whole conditions, and nest.
bool wellFormed(std::span<const std::uint32_t> words, std::size_t begin, std::size_t end, bool conditions) {
	std::vector<std::uint32_t> open;
	for (std::size_t at = begin; at < end;) {
		const std::uint32_t number = command::number(words[at]);
		const std::size_t length = command::length(words[at]), inside = command::conditions(number);
		if (length == 0 || length > end - at || length < inside) {
			return false;
		}
		if (conditions && (inside != 0 || number == command::kElse || number == command::kEndIf || number == command::kEndWhile)) {
			return false;
		}
		if (inside != 0 && !wellFormed(words, at + inside, at + length, true)) {
			return false;
		}
		if (number == command::kIf || number == command::kWhile) {
			open.push_back(number);
		} else if (number == command::kElseIf || number == command::kElse) {
			if (open.empty() || open.back() != command::kIf) {
				return false;
			}
		} else if (number == command::kEndIf || number == command::kEndWhile) {
			if (open.empty() || open.back() != (number == command::kEndIf ? command::kIf : command::kWhile)) {
				return false;
			}
			open.pop_back();
		}
		at += length;
	}
	return open.empty();
}

}  // namespace

std::expected<std::vector<Script>, Error> parseScripts(std::span<const std::byte> entry) {
	constexpr std::uint32_t kAutomatic = 1, kCalled = 0x104;
	if (entry.size() < kHeader + 4) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	const std::size_t shift = le32(entry, 4) == 0x18 ? 4 : 0;
	const std::size_t symbolList = le32(entry, 0x20 + shift);
	// Some have no scripts, and then no symbols either.
	const std::size_t begin = le32(entry, 0x40 + shift), end = le32(entry, 0x44 + shift);
	if (begin == end) {
		return std::vector<Script>{};
	}
	if (!node::fits(entry, symbolList, 8)) {
		return std::unexpected(corrupt("symbols"));
	}
	const std::size_t symbols = le32(entry, symbolList), symbolCount = le32(entry, symbolList + 4);
	if (!node::fits(entry, symbols, 4 * symbolCount)) {
		return std::unexpected(corrupt("symbols"));
	}
	const auto animations = node::readList(entry, 0x40 + shift);
	if (!animations) {
		return std::unexpected(animations.error());
	}
	std::vector<Script> out;
	// Hostile scripts could share their code and their symbols.
	std::size_t budget = 2 * entry.size();
	for (const std::size_t at : *animations) {
		if (!node::fits(entry, at, kAnimation)) {
			return std::unexpected(corrupt("animation outside the entry"));
		}
		const std::size_t own = le32(entry, at + 0x28), ownCount = le32(entry, at + 0x2C), code = le32(entry, at + 0x60), length = le32(entry, at + 0x64);
		if (!node::fits(entry, own, 2 * ownCount) || !node::fits(entry, code, length) || length + 2 * ownCount > budget) {
			return std::unexpected(corrupt("animation"));
		}
		budget -= length + 2 * ownCount;
		Script script;
		for (std::size_t i = 0; i < ownCount; ++i) {
			const std::size_t number = le16(entry, own + 2 * i);
			if (number >= symbolCount) {
				return std::unexpected(corrupt("symbol that is not there"));
			}
			script.symbols.push_back(le32(entry, symbols + 4 * number));
		}
		// The low byte says which of its symbols is its name.
		const std::size_t name = le32(entry, at) & 0xFF;
		if (name >= ownCount) {
			return std::unexpected(corrupt("script without a name"));
		}
		script.name = script.symbols[name];
		script.automatic = (le32(entry, at + 4) & 0xF) == kAutomatic;
		for (std::size_t block = code; block < code + length;) {
			const std::size_t size = code + length - block >= kBlock ? le32(entry, block + 0xC) : 0;
			if (size < kBlock || size > code + length - block || size % 4 != 0) {
				return std::unexpected(corrupt("block"));
			}
			Script::Block &made = script.blocks.emplace_back();
			made.symbol = le32(entry, block);
			made.called = le32(entry, block + 4) == kCalled;
			for (std::size_t i = block + kBlock; i < block + size; i += 4) {
				made.words.push_back(le32(entry, i));
			}
			if (made.symbol >= ownCount || !wellFormed(made.words, 0, made.words.size(), false)) {
				return std::unexpected(corrupt("commands of a block"));
			}
			block += size;
		}
		out.push_back(std::move(script));
	}
	return out;
}

std::expected<std::vector<std::pair<std::uint32_t, std::uint32_t>>, Error> parseVariables(std::span<const std::byte> entry) {
	if (entry.size() % 8 != 0) {
		return std::unexpected(corrupt("variables"));
	}
	std::vector<std::pair<std::uint32_t, std::uint32_t>> out;
	for (std::size_t at = 0; at < entry.size(); at += 8) {
		out.emplace_back(le32(entry, at), le32(entry, at + 4) & 0xFFFFFF);
	}
	return out;
}

}  // namespace socom::formats
