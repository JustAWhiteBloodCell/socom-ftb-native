#include "formats/script.h"

#include <cmath>
#include <string>

#include "formats/node.h"
#include "formats/scenes.h"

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

std::expected<std::optional<Placing>, Error> findPlacing(std::span<const std::byte> entry, std::uint32_t name, const std::function<bool(std::uint32_t, std::size_t)> &counts) {
	if (entry.size() < kHeader) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	const auto shift = headerShift(entry);
	if (!shift) {
		return std::unexpected(corrupt("size of its header"));
	}
	const std::size_t symbolList = le32(entry, 0x20 + *shift);
	if (!node::fits(entry, symbolList, 8)) {
		return std::unexpected(corrupt("symbols"));
	}
	const std::size_t symbols = le32(entry, symbolList), symbolCount = le32(entry, symbolList + 4);
	if (symbolCount > entry.size() / 4 || !node::fits(entry, symbols, 4 * symbolCount)) {
		return std::unexpected(corrupt("symbols"));
	}
	const auto animations = node::readList(entry, 0x40 + *shift);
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
		// The low byte of its first word says which of its symbols is its name.
		const std::size_t named = le32(entry, animation) & 0xFF, entryNumber = named < ownCount ? le16(entry, own + 2 * named) : symbolCount;
		const std::uint32_t scriptName = entryNumber < symbolCount ? le32(entry, symbols + 4 * entryNumber) : 0;
		std::size_t blockNumber = 0;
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
			// Of a block that does not run, nothing counts.
			if (counts && !counts(scriptName, blockNumber++)) {
				block += size;
				continue;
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

}  // namespace socom::formats
