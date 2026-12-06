#include "formats/scenes.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <string>

#include "formats/node.h"

namespace socom::formats {

namespace {

constexpr std::size_t kHeader = 0x50, kHead = 0x28, kPadding = 16, kKey = 12;
constexpr std::uint32_t kPlaces = 1, kTurns = 2;
constexpr float kLongest = 600, kFarthest = 1e6f;

disc::Error corrupt(const std::string &what) { return {disc::ErrorCode::Corrupt, "motion: " + what}; }

// The sizes of the two sorts of keys, in floats.
constexpr std::size_t kLine = 6, kLineTurn = 8, kCurve = 18, kCurveTurn = 20;

struct Reader {
	std::span<const std::byte> bytes;
	std::size_t at = 0;
	bool good = true;
	float next() {
		const float out = std::bit_cast<float>(le32(bytes, at));
		at += 4;
		good = good && std::isfinite(out);
		return out;
	}
};

// A curve's powers may be large where its key is short (a cubic of 1/30 s has some over a million), so what bounds them is how far
// each reaches over its key's own length, which is all a key is read over.
bool reaches(const Motion::Curve &curve, float length) {
	return std::ranges::all_of(curve, [&](const std::array<float, 4> &powers) {
		return std::abs(powers[0]) + length * (std::abs(powers[1]) + length * (std::abs(powers[2]) + length * std::abs(powers[3]))) <= kFarthest;
	});
}

Motion::Place placeOf(Reader &in, std::size_t floats) {
	Motion::Place out;
	std::array<float, 3> from{}, speed{};
	std::ranges::generate(from, [&] { return in.next(); });
	std::ranges::generate(speed, [&] { return in.next(); });
	for (std::size_t i = 0; i < 3; ++i) {
		if (floats == kLine) {
			out.curve[i] = {from[i], speed[i], 0, 0};
		} else {
			std::ranges::generate(out.curve[i], [&] { return in.next(); });
		}
	}
	return out;
}

Motion::Turn turnOf(Reader &in, std::size_t floats) {
	Motion::Turn out;
	std::ranges::generate(out.from, [&] { return in.next(); });
	std::array<float, 4> speed{};
	std::ranges::generate(speed, [&] { return in.next(); });
	for (std::size_t i = 0; i < 3; ++i) {
		if (floats == kLineTurn) {
			out.curve[i] = {0, speed[i], 0, 0};
		} else {
			std::ranges::generate(out.curve[i], [&] { return in.next(); });
		}
	}
	return out;
}

Motion::Vector along(const Motion::Curve &curve, float time) {
	Motion::Vector out{};
	for (std::size_t i = 0; i < 3; ++i) {
		out[i] = curve[i][0] + time * (curve[i][1] + time * (curve[i][2] + time * curve[i][3]));
	}
	return out;
}

// The last that has begun, or the first.
template <typename Key>
const Key *keyAt(const std::vector<Key> &keys, float time) {
	const auto after = std::ranges::upper_bound(keys, time, {}, &Key::begin);
	return keys.empty() ? nullptr : after == keys.begin() ? &keys.front() : &*std::prev(after);
}

template <typename Key>
float since(const Key &key, float time) {
	return std::clamp(time, key.begin, std::max(key.begin, key.end)) - key.begin;
}

}  // namespace

float Motion::length() const {
	float out = 0;
	for (const Place &key : places) {
		out = std::max(out, key.end);
	}
	for (const Turn &key : turns) {
		out = std::max(out, key.end);
	}
	return out;
}

std::optional<Motion::Vector> Motion::placeAt(float time) const {
	const Place *key = keyAt(places, time);
	return key == nullptr ? std::nullopt : std::optional(along(key->curve, since(*key, time)));
}

std::optional<Motion::Quaternion> Motion::turnAt(float time) const {
	const Turn *key = keyAt(turns, time);
	if (key == nullptr) {
		return std::nullopt;
	}
	const Vector by = along(key->curve, since(*key, time));
	const float angle = std::hypot(by[0], by[1], by[2]), s = angle > 1e-9f ? std::sin(angle) / angle : 1, w = std::cos(angle);
	const float x = by[0] * s, y = by[1] * s, z = by[2] * s;
	const auto &[a, b, c, d] = key->from;
	return Quaternion{w * a + x * d + y * c - z * b, w * b - x * c + y * d + z * a, w * c + x * b - y * a + z * d, w * d - x * a - y * b - z * c};
}

std::optional<std::size_t> headerShift(std::span<const std::byte> entry) {
	constexpr std::size_t kPlain = 0x14, kMost = 0x40;
	const std::size_t size = entry.size() >= 8 ? le32(entry, 4) : 0;
	if (size < kPlain || size > kPlain + kMost || size % 4 != 0 || entry.size() < kHeader + 4 + (size - kPlain)) {
		return std::nullopt;
	}
	return size - kPlain;
}

std::expected<std::vector<Motion>, disc::Error> parseMotions(std::span<const std::byte> entry) {
	if (entry.size() < kHeader + 4) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	const auto shift = headerShift(entry);
	if (!shift) {
		return std::unexpected(corrupt("size of its header"));
	}
	const std::size_t begin = le32(entry, 0x24 + *shift), end = le32(entry, 0x28 + *shift);
	if (begin > end || end > entry.size() || (end - begin) % 4 != 0) {
		return std::unexpected(corrupt("list of tracks"));
	}
	std::vector<Motion> out;
	// Hostile tracks could share their keys.
	std::size_t budget = entry.size();
	for (std::size_t item = begin; item < end; item += 4) {
		const std::size_t at = le32(entry, item);
		if (!node::fits(entry, at, kHead)) {
			return std::unexpected(corrupt("a track outside the entry"));
		}
		const std::size_t moves = le32(entry, at + 0x10) / 4, turns = le32(entry, at + 0x14) / 4, count = le32(entry, at + 0x1C), size = le32(entry, at + 0x20), keys = le32(entry, at + 0x24);
		if (!((moves == kLine && turns == kLineTurn) || (moves == kCurve && turns == kCurveTurn)) || le32(entry, at + 0x10) % 4 != 0 || le32(entry, at + 0x14) % 4 != 0) {
			return std::unexpected(corrupt("sizes of keys"));
		}
		if (keys < at + kHead || keys - at >= kHead + kPadding || !node::fits(entry, keys, size) || size > budget || count > size / kKey) {
			return std::unexpected(corrupt("keys outside the entry"));
		}
		budget -= size;
		Motion track;
		Reader in{entry, keys};
		for (std::size_t i = 0; i < count; ++i) {
			const std::size_t left = keys + size - in.at;
			const std::uint32_t flags = left >= kKey ? le32(entry, in.at) : kPlaces | kTurns | 4;
			const std::size_t wants = kKey + 4 * (((flags & kPlaces) != 0 ? moves : 0) + ((flags & kTurns) != 0 ? turns : 0));
			if (flags > (kPlaces | kTurns) || wants > left) {
				return std::unexpected(corrupt("keys"));
			}
			in.at += 4;
			const float from = in.next(), until = in.next();
			if ((flags & kPlaces) != 0) {
				Motion::Place &key = track.places.emplace_back(placeOf(in, moves));
				key.begin = from;
				key.end = until;
			}
			if ((flags & kTurns) != 0) {
				Motion::Turn &key = track.turns.emplace_back(turnOf(in, turns));
				key.begin = from;
				key.end = until;
			}
			if (!in.good || !(from >= 0 && from <= until && until <= kLongest)) {
				return std::unexpected(corrupt("numbers of a key"));
			}
			if (((flags & kPlaces) != 0 && !reaches(track.places.back().curve, until - from)) ||
			    ((flags & kTurns) != 0 && (!reaches(track.turns.back().curve, until - from) ||
			                               !std::ranges::all_of(track.turns.back().from, [](float x) { return std::abs(x) <= kFarthest; })))) {
				return std::unexpected(corrupt("a key that goes too far"));
			}
		}
		if (in.at != keys + size) {
			return std::unexpected(corrupt("more keys than it says"));
		}
		if (!std::ranges::is_sorted(track.places, {}, &Motion::Place::begin) || !std::ranges::is_sorted(track.turns, {}, &Motion::Turn::begin)) {
			return std::unexpected(corrupt("the order of keys"));
		}
		out.push_back(std::move(track));
	}
	return out;
}

}  // namespace socom::formats
