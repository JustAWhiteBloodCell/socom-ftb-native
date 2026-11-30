#include "sim/save.h"

#include <zlib.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <type_traits>

namespace socom::sim {

namespace {

constexpr std::uint32_t kMagic = 0x53434F53;  // "SOCS"
constexpr std::size_t kMostText = 256;
constexpr std::size_t kMostScripts = 4096, kMostBlocks = 1024, kMostVariables = 65536;
constexpr float kFarthest = 1e6f;  // what a number in a state can be

// Every field of a state, in order: for saving and for loading.
template <typename Archive, typename S>
void fields(Archive &archive, S &state) {
	auto &p = state.player;
	archive(state.tick);
	for (auto &value : p.position) {
		archive(value);
	}
	for (auto &value : p.velocity) {
		archive(value);
	}
	archive(p.fall);
	archive(p.yaw);
	archive(p.pitch);
	archive(p.stance);
	archive(p.next);
	archive(p.change);
	archive(p.grounded);
	archive(p.slide);
	for (auto &value : p.tilt) {
		archive(value);
	}
	archive(p.backing);
	archive(p.across);
	archive(p.freeLook);
	archive(p.heldStance);
	archive(p.heldFreeLook);
	archive(p.health);
	archive.length(state.people, kMostPeople);
	for (auto &person : state.people) {
		archive(person.name);
		archive(person.type);
		for (auto &value : person.position) {
			archive(value);
		}
		archive(person.yaw);
		archive(person.group);
		archive(person.health);
		archive(person.asleep);
		archive(person.restrained);
	}
	archive.pairs(state.variables);
	archive.length(state.scripts, kMostScripts);
	for (auto &script : state.scripts) {
		archive(script.running);
		archive(script.invalid);
		archive(script.self);
		archive.length(script.blocks, kMostBlocks);
		for (auto &block : script.blocks) {
			archive(block.status);
			archive(block.position);
			archive(block.waiting);
			archive(block.waited);
			archive(block.length);
		}
	}
	archive(state.random);
	archive(state.done);
}

class Writer {
public:
	void number(std::uint64_t value, std::size_t size) {
		for (std::size_t i = 0; i < size; ++i) {
			bytes.push_back(static_cast<std::byte>(value >> (8 * i)));
		}
	}
	void text(const std::string &value) {
		number(value.size(), 4);
		for (const char c : value) {
			bytes.push_back(static_cast<std::byte>(c));
		}
	}
	template <typename T>
	void length(const std::vector<T> &list, std::size_t) {
		number(list.size(), 4);
	}
	void pairs(const std::map<std::uint32_t, std::uint32_t> &map) {
		number(map.size(), 4);
		for (const auto &[key, value] : map) {
			number(key, 4);
			number(value, 4);
		}
	}
	template <typename T>
	void operator()(const T &value) {
		if constexpr (std::is_same_v<T, float>) {
			number(std::bit_cast<std::uint32_t>(value), 4);
		} else {
			number(static_cast<std::uint64_t>(value), sizeof(T));
		}
	}
	std::vector<std::byte> bytes;
};

class Reader {
public:
	explicit Reader(std::span<const std::byte> bytes) : bytes_(bytes) {}
	std::uint64_t number(std::size_t size) {
		std::uint64_t value = 0;
		if (size > bytes_.size() - at_) {
			good = false;
			return 0;
		}
		for (std::size_t i = 0; i < size; ++i) {
			value |= std::to_integer<std::uint64_t>(bytes_[at_++]) << (8 * i);
		}
		return value;
	}
	std::string text() {
		const std::uint64_t size = number(4);
		if (size > kMostText || size > bytes_.size() - at_) {
			good = false;
			return {};
		}
		std::string out;
		for (std::uint64_t i = 0; i < size; ++i) {
			out.push_back(static_cast<char>(number(1)));
		}
		return out;
	}
	template <typename T>
	void length(std::vector<T> &list, std::size_t most) {
		const std::uint64_t size = number(4);
		// Each takes a byte at least.
		good = good && size <= most && size <= bytes_.size() - at_;
		list.resize(good ? static_cast<std::size_t>(size) : 0);
	}
	void pairs(std::map<std::uint32_t, std::uint32_t> &map) {
		const std::uint64_t size = number(4);
		good = good && size <= kMostVariables;
		for (std::uint64_t i = 0; good && i < size; ++i) {
			const auto key = static_cast<std::uint32_t>(number(4));
			// In order, as they are saved.
			good = good && (map.empty() || map.rbegin()->first < key);
			map[key] = static_cast<std::uint32_t>(number(4));
		}
	}
	template <typename T>
	void operator()(T &value) {
		if constexpr (std::is_same_v<T, float>) {
			value = std::bit_cast<float>(static_cast<std::uint32_t>(number(4)));
			good = good && std::abs(value) <= kFarthest;  // also refuses what is not a number
		} else if constexpr (std::is_same_v<T, bool>) {
			const std::uint64_t raw = number(1);
			good = good && raw <= 1;
			value = raw != 0;
		} else if constexpr (std::is_same_v<T, Stance>) {
			const std::uint64_t raw = number(1);
			good = good && raw <= static_cast<std::uint64_t>(Stance::Prone);
			value = good ? static_cast<Stance>(raw) : Stance::Standing;
		} else if constexpr (std::is_same_v<T, ScriptState::Status>) {
			const std::uint64_t raw = number(1);
			good = good && raw <= static_cast<std::uint64_t>(ScriptState::Status::Done);
			value = good ? static_cast<ScriptState::Status>(raw) : ScriptState::Status::Waiting;
		} else {
			value = static_cast<T>(number(sizeof(T)));
		}
	}
	bool atEnd() const { return at_ == bytes_.size(); }
	bool good = true;

private:
	std::span<const std::byte> bytes_;
	std::size_t at_ = 0;
};

std::uint32_t checksum(std::span<const std::byte> bytes) {
	return static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(bytes.data()), bytes.size()));
}

}  // namespace

std::vector<std::byte> save(const State &state, const Origin &origin) {
	Writer out;
	out.number(kMagic, 4);
	out.number(kSaveVersion, 4);
	out.text(origin.disc);
	out.text(origin.level);
	fields(out, state);
	out.number(checksum(out.bytes), 4);
	return std::move(out.bytes);
}

std::expected<State, std::string> load(std::span<const std::byte> bytes, const Origin &origin) {
	constexpr std::size_t kLeast = 12;
	if (bytes.size() < kLeast || Reader(bytes).number(4) != kMagic) {
		return std::unexpected("not a saved state");
	}
	// Before the checksum: a state of another version is whole, only not for this program.
	Reader in(bytes.first(bytes.size() - 4));
	in.number(4);
	if (const std::uint64_t version = in.number(4); version != kSaveVersion) {
		return std::unexpected("saved by version " + std::to_string(version) + ", this is " + std::to_string(kSaveVersion));
	}
	if (Reader(bytes.last(4)).number(4) != checksum(bytes.first(bytes.size() - 4))) {
		return std::unexpected("damaged");
	}
	const Origin of{in.text(), in.text()};
	if (!in.good) {
		return std::unexpected("damaged");
	}
	if (of != origin) {
		return std::unexpected("of disc " + of.disc + ", " + of.level + ", not of " + origin.disc + ", " + origin.level);
	}
	State state;
	fields(in, state);
	if (!in.good || !in.atEnd()) {
		return std::unexpected("damaged");
	}
	return state;
}

}  // namespace socom::sim
