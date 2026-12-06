#include "formats/effects.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <string>

#include "formats/node.h"

namespace socom::formats {

namespace {

constexpr std::uint16_t kParticleSource = 0x1E;
constexpr std::size_t kOperands = 58, kBox = 6, kMostKeys = 16, kMaterial = 92;
constexpr std::uint32_t kRoundToo = 21, kMostAtOnce = 64, kBarrelSort = 0x6B0C6607;
constexpr float kMost = 100'000, kLongest = 60;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "effects: " + what}; }

std::expected<std::vector<std::size_t>, Error> list(std::span<const std::byte> entry, std::size_t at) {
	if (!node::fits(entry, at, 8)) {
		return std::unexpected(corrupt("list outside the entry"));
	}
	return node::readList(entry, at);
}

}  // namespace

std::expected<WeaponEffects, Error> parseWeaponEffects(std::span<const std::byte> entry, const EffectsLayout &layout) {
	const auto effects = list(entry, 0xB4), weapons = list(entry, 0x64), attachments = list(entry, 0x94);
	if (!effects || !weapons || !attachments) {
		return std::unexpected(!effects ? effects.error() : !weapons ? weapons.error() : attachments.error());
	}
	WeaponEffects out;
	out.quietSmokes = layout.quietSmokes;
	out.ownFlash = layout.ownFlash;
	for (const std::size_t at : *effects) {
		if (!node::fits(entry, at, 0x34) || le32(entry, at) != at) {
			return std::unexpected(corrupt("effect of a weapon"));
		}
		const std::uint32_t range = le32(entry, at + 4);
		out.effects.push_back({static_cast<float>(range & 0xFFFF), static_cast<float>(range >> 16), le32(entry, at + 0x18) & 0x3FF, le32(entry, at + 0x20), le32(entry, at + 0x30)});
	}
	for (const std::size_t at : *weapons) {
		const std::size_t p = node::fits(entry, at, layout.weapon) ? le32(entry, at + layout.parameters) : entry.size();
		const auto own = list(entry, p + layout.list);
		if (!own || std::ranges::any_of(*own, [&](std::size_t i) { return i >= out.effects.size(); })) {
			return std::unexpected(corrupt("list of a weapon"));
		}
		out.weapons.push_back({le32(entry, at + layout.name), *own});
	}
	for (const std::size_t at : *attachments) {
		if (!node::fits(entry, at, layout.attachment)) {
			return std::unexpected(corrupt("attachment"));
		}
		if (le32(entry, at + layout.attachmentSort) == kBarrelSort) {
			out.barrels.push_back(le32(entry, at + layout.attachmentName));
		}
	}
	return out;
}

std::expected<WeaponEffects, Error> parseFtb2WeaponEffects(std::span<const std::byte> entry) { return parseWeaponEffects(entry, kEffects190); }

std::expected<std::vector<std::uint32_t>, Error> parseMaterials(std::span<const std::byte> entry) {
	if (!node::fits(entry, 0x1C, 4)) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	const std::size_t begin = le32(entry, 0x1C);
	std::vector<std::uint32_t> out;
	// The offsets of the records come right before them.
	for (std::size_t at = 0x28; at + 4 <= begin; at += 4) {
		const std::size_t record = node::fits(entry, at, 4) ? le32(entry, at) : 0;
		if (record != begin + kMaterial * out.size() || !node::fits(entry, record, kMaterial)) {
			return std::unexpected(corrupt("material"));
		}
		out.push_back(le32(entry, record));
	}
	return out;
}

bool emits(const Command &command) { return command.number == kParticleSource; }

std::expected<Emitter, Error> parseEmitter(const Script &script, const Command &command) {
	const auto &words = command.operands;
	if (!emits(command) || words.size() < kOperands) {
		return std::unexpected(corrupt("particles"));
	}
	bool good = true;
	const auto number = [&](std::size_t i) {
		const float value = i < words.size() ? std::bit_cast<float>(words[i]) : std::bit_cast<float>(0x7FC00000u);
		good &= std::abs(value) <= kMost;
		return value;
	};
	const auto range = [&](std::size_t i) {
		const float a = number(i), b = number(i + 1);
		return Emitter::Range{std::min(a, b), std::max(a, b)};
	};
	// Places of lists are in bytes from the start of the command, which is a word before its operands.
	const auto place = [](std::size_t bytes) { return bytes / 4 - 1; };
	const std::size_t texture = words[3] & 0xFF, colors = words[3] >> 16 & 0xFF, scales = words[3] >> 24;
	const std::uint32_t colorsAt = words[51] >> 16, scalesAt = words[52] & 0xFFFF, ownAt = words[52] >> 16, streakAt = words[53] & 0xFFFF;
	const std::uint32_t shape = words[4];
	if (texture >= script.symbols.size() || colors > kMostKeys || scales > kMostKeys || (shape != 1 && shape != 2 && shape != 3 && shape != 5 && shape != kRoundToo)) {
		return std::unexpected(corrupt("sort of particles"));
	}
	Emitter out;
	// A box in the world that they begin in, if there is one.
	if (const std::uint32_t boxAt = words[50] & 0xFFFF; boxAt >= 4 && words[50] >> 16 == 1) {
		for (std::size_t k = 0; k < kBox / 2; ++k) {
			out.box[k] = {number(place(boxAt) + k), number(place(boxAt) + k) + number(place(boxAt) + kBox / 2 + k)};
		}
	}
	out.texture = script.symbols[texture];
	out.shape = static_cast<Emitter::Shape>(shape == kRoundToo ? 5 : shape);
	out.count = std::min(words[2] >> 16, kMostAtOnce);
	for (std::size_t k = 0; k < 3; ++k) {
		out.offset[k] = number(5 + k);
		out.velocity[k] = number(8 + k);
		out.rising[k] = number(11 + k);
		out.spread[k] = range(14 + 2 * k);
		out.around[k] = range(20 + 2 * k);
		out.pull[k] = number(33 + k);
	}
	out.interval = std::clamp(number(32), 0.0f, 1.0f);
	out.drag = number(36);
	out.size = range(40);
	out.life = range(44);
	out.seen = range(48);
	if (out.shape == Emitter::Shape::Streak && streakAt >= 4) {
		out.longest = number(place(streakAt));
	} else if (out.shape == Emitter::Shape::Facing && ownAt >= 4) {
		out.spin = range(place(ownAt));
	}
	for (std::size_t i = 0; colorsAt >= 4 && i < colors; ++i) {
		const std::size_t at = place(colorsAt) + 5 * i;
		out.colors.push_back({number(at), {number(at + 1), number(at + 2), number(at + 3), number(at + 4)}});
	}
	for (std::size_t i = 0; scalesAt >= 4 && i < scales; ++i) {
		const std::size_t at = place(scalesAt) + 2 * i;
		out.scales.push_back({number(at), number(at + 1)});
	}
	const auto later = [](const auto &a, const auto &b) { return a.at < b.at; };
	// Comparing what is not a number is no order.
	if (!good || !(out.life[0] > 0) || out.life[1] > kLongest || out.size[0] < 0 || out.drag < 0 || !std::ranges::is_sorted(out.colors, later) || !std::ranges::is_sorted(out.scales, later)) {
		return std::unexpected(corrupt("numbers of particles"));
	}
	return out;
}

}  // namespace socom::formats
