#include <zlib.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <functional>
#include <random>

#include "formats/zar.h"
#include "formats/zdb.h"

using namespace socom::formats;
using Bytes = std::vector<std::byte>;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

class MemorySource final : public Source {
public:
	explicit MemorySource(Bytes data) : data_(std::move(data)) {}
	std::uint64_t size() const override { return data_.size(); }
	std::expected<void, Error> read(std::uint64_t offset, std::span<std::byte> out) override {
		if (offset > data_.size() || out.size() > data_.size() - offset) {
			return std::unexpected(Error{ErrorCode::OutOfRange, "test source range"});
		}
		std::copy_n(data_.begin() + static_cast<std::ptrdiff_t>(offset), out.size(), out.begin());
		return {};
	}

private:
	Bytes data_;
};

void put(Bytes &bytes, std::size_t at, std::uint32_t value) {
	for (std::size_t i = 0; i < 4; ++i) {
		bytes[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

void text(Bytes &bytes, std::size_t at, std::string_view value) { std::memcpy(bytes.data() + at, value.data(), value.size()); }

std::size_t up(std::size_t n, std::size_t align) { return (n + align - 1) / align * align; }

Bytes payload(std::size_t size, unsigned seed) {
	std::mt19937 random(seed);
	Bytes out(size);
	std::ranges::generate(out, [&] { return static_cast<std::byte>(random()); });
	return out;
}

const Bytes kFirst = payload(100, 1);
const Bytes kSecond = payload(64, 2);
constexpr std::size_t kTable = 0xC8;

// Entries: ONE (100 bytes), a dependency, TWO (64 bytes, stored before ONE), NONE (empty).
Bytes makeZdb(std::size_t align, std::uint32_t kind) {
	const std::size_t start = up(kTable + 4 * 0x58, align);
	const std::size_t span = 64 + up(100, align);
	Bytes out(start + span);
	put(out, 0x00, 0xC8);
	put(out, 0x04, 0x58);
	put(out, 0x08, 7);
	put(out, 0x0C, kind);
	put(out, 0x10, static_cast<std::uint32_t>(start));
	put(out, 0x14, static_cast<std::uint32_t>(span));
	put(out, 0xC4, 4);
	const auto entry = [&](std::size_t i, std::string_view name, std::string_view type, std::uint32_t offset, const Bytes &data) {
		const std::size_t at = kTable + i * 0x58;
		text(out, at, name);
		text(out, at + 0x40, type);
		put(out, at + 0x44, 9);
		put(out, at + 0x48, offset);
		put(out, at + 0x4C, static_cast<std::uint32_t>(data.size()));
		put(out, at + 0x50, static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(data.data()), data.size())));
		std::ranges::copy(data, out.begin() + static_cast<std::ptrdiff_t>(start + offset));
	};
	entry(0, "one", "AAAA", 64, kFirst);
	entry(1, "other", "DEP_", 0, {});
	put(out, kTable + 0x58 + 0x4C, 0xFFFFFFFF);
	entry(2, std::string(63, 'n'), "BBBB", 0, kSecond);
	entry(3, "none", "CCCC", 0, {});
	return out;
}

constexpr std::uint32_t kAddress = 0x8001000;
constexpr std::size_t kZarTable = 0x64 + 12;

// Strings "", "a", "bcd", "x" (12 bytes with padding). Entries: root, "a" (100 bytes), "bcd" (64 bytes).
Bytes makeZar() {
	Bytes out(0x800 + 256, std::byte{0xAF});
	std::fill_n(out.begin(), kZarTable + 3 * 16, std::byte{0});
	put(out, 0x04, 3);
	put(out, 0x08, 12);
	put(out, 0x0C, kAddress);
	put(out, 0x10, 0x800);
	put(out, 0x60, 0x20002);
	text(out, 0x64 + 1, "a");
	text(out, 0x64 + 3, "bcd");
	text(out, 0x64 + 7, "x");
	const auto entry = [&](std::size_t i, std::uint32_t name, std::uint32_t offset, std::uint32_t size, std::uint32_t children) {
		put(out, kZarTable + i * 16, name);
		put(out, kZarTable + i * 16 + 4, offset);
		put(out, kZarTable + i * 16 + 8, size);
		put(out, kZarTable + i * 16 + 12, children);
	};
	entry(0, 0, 0, 0, 2);
	entry(1, kAddress + 1, 0, 100, 0);
	entry(2, kAddress + 3, 128, 64, 0);
	std::ranges::copy(kFirst, out.begin() + 0x800);
	std::ranges::copy(kSecond, out.begin() + 0x800 + 128);
	return out;
}

void testZdb() {
	for (const std::size_t align : {std::size_t{64}, std::size_t{16}}) {
		for (const std::uint32_t kind : {1u, 10u}) {
			MemorySource source(makeZdb(align, kind));
			const auto zdb = Zdb::open(source);
			check(zdb.has_value() && zdb->entries().size() == 4, "zdb opens");
			if (!zdb) {
				continue;
			}
			const auto &e = zdb->entries();
			check(e[0].name == "one" && e[0].typeName() == "AAAA" && e[0].typeValue == 9 && !e[0].dependency, "zdb entry");
			check(e[1].dependency && e[1].name == "other" && e[1].size == 0, "zdb dependency");
			check(e[2].name == std::string(63, 'n'), "zdb longest name");
			check(zdb->load(e[0]) == kFirst && zdb->load(e[2]) == kSecond && zdb->load(e[3]) == Bytes(), "zdb data");
			const auto none = zdb->load(e[1]);
			check(!none && none.error().code == ErrorCode::Unsupported, "zdb dependency has no data");
		}
	}
}

void testZar() {
	MemorySource source(makeZar());
	const auto zar = Zar::open(source);
	check(zar.has_value() && zar->entries().size() == 2, "zar opens");
	if (!zar) {
		return;
	}
	const auto &e = zar->entries();
	check(e[0].name == "a" && e[0].offset == 0x800 && e[0].size == 100, "zar entry");
	check(e[1].name == "bcd" && e[1].offset == 0x880 && e[1].size == 64, "zar second entry");
	Bytes data(64);
	check(source.read(e[1].offset, data).has_value() && data == kSecond, "zar data");
	Bytes lone = makeZar();
	put(lone, 0x04, 1);
	put(lone, kZarTable + 12, 0);
	MemorySource loneSource(lone);
	check(Zar::open(loneSource).has_value(), "zar with only a root");
}

using Damage = std::function<void(Bytes &)>;

void rejectZdb(const std::string &what, ErrorCode code, const std::string &reason, const Damage &damage) {
	Bytes bytes = makeZdb(64, 1);
	damage(bytes);
	MemorySource source(std::move(bytes));
	const auto zdb = Zdb::open(source);
	check(!zdb && zdb.error().code == code && zdb.error().message.contains(reason),
		  "zdb " + what + (zdb ? "" : ": " + zdb.error().message));
}

void rejectZar(const std::string &what, ErrorCode code, const std::string &reason, const Damage &damage) {
	Bytes bytes = makeZar();
	damage(bytes);
	MemorySource source(std::move(bytes));
	const auto zar = Zar::open(source);
	check(!zar && zar.error().code == code && zar.error().message.contains(reason),
		  "zar " + what + (zar ? "" : ": " + zar.error().message));
}

void testRejects() {
	const auto corrupt = ErrorCode::Corrupt;
	const auto unsupported = ErrorCode::Unsupported;
	rejectZdb("short", corrupt, "shorter", [](Bytes &b) { b.resize(0xC7); });
	rejectZdb("header size", corrupt, "not a ZDB", [](Bytes &b) { put(b, 0, 0xC0); });
	rejectZdb("entry size", corrupt, "not a ZDB", [](Bytes &b) { put(b, 4, 0x60); });
	rejectZdb("version", unsupported, "8/1", [](Bytes &b) { put(b, 8, 8); });
	rejectZdb("kind", unsupported, "7/2", [](Bytes &b) { put(b, 0xC, 2); });
	for (const std::uint32_t count : {200u, 0x01000000u, 0xFFFFFFFFu}) {
		rejectZdb("count", corrupt, "table does not fit", [&](Bytes &b) { put(b, 0xC4, count); });
	}
	rejectZdb("data inside the table", corrupt, "ZDB: data area", [](Bytes &b) {
		put(b, 0x10, 0x200);
		put(b, 0x14, static_cast<std::uint32_t>(b.size() - 0x200));
	});
	rejectZdb("data too short", corrupt, "ZDB: data area", [](Bytes &b) { put(b, 0x14, 64); });
	rejectZdb("data too long", corrupt, "ZDB: data area", [](Bytes &b) { put(b, 0x14, 0xFFFFFFFF); });
	rejectZdb("empty name", corrupt, "name", [](Bytes &b) { b[kTable] = std::byte{0}; });
	rejectZdb("unterminated name", corrupt, "name", [](Bytes &b) { text(b, kTable, std::string(64, 'x')); });
	rejectZdb("offset", corrupt, "outside", [](Bytes &b) { put(b, kTable + 0x48, 0xFFFFFFC0); });
	rejectZdb("size", corrupt, "outside", [](Bytes &b) { put(b, kTable + 0x4C, 129); });
	{
		Bytes bytes = makeZdb(64, 1);
		bytes[bytes.size() - 128] ^= std::byte{1};
		MemorySource source(std::move(bytes));
		const auto zdb = Zdb::open(source);
		check(zdb.has_value(), "zdb with damaged data opens");
		const auto data = zdb ? zdb->load(zdb->entries()[0]) : std::unexpected(Error{ErrorCode::Io, ""});
		check(!data && data.error().code == corrupt && data.error().message.contains("CRC"), "zdb CRC");
	}
	rejectZar("short", corrupt, "shorter", [](Bytes &b) { b.resize(0x63); });
	for (const std::size_t at : {0x00u, 0x10u, 0x60u}) {
		rejectZar("header", unsupported, "header", [&](Bytes &b) { put(b, at, 1); });
	}
	for (const std::uint32_t count : {0u, 1000u, 0xFFFFFFFFu}) {
		rejectZar("count", corrupt, "table does not fit", [&](Bytes &b) { put(b, 4, count); });
	}
	rejectZar("strings", corrupt, "table does not fit", [](Bytes &b) { put(b, 8, 0xFFFFFFFF); });
	rejectZar("root children", unsupported, "nested", [](Bytes &b) { put(b, kZarTable + 12, 1); });
	rejectZar("nested", unsupported, "nested", [](Bytes &b) { put(b, kZarTable + 16 + 12, 1); });
	rejectZar("name before the strings", corrupt, "outside the strings", [](Bytes &b) { put(b, kZarTable + 16, kAddress - 1); });
	rejectZar("name after the strings", corrupt, "outside the strings", [](Bytes &b) { put(b, kZarTable + 16, kAddress + 12); });
	rejectZar("empty name", corrupt, "entry name", [](Bytes &b) { put(b, kZarTable + 16, kAddress); });
	rejectZar("unterminated name", corrupt, "entry name", [](Bytes &b) { text(b, 0x64 + 1, "aaaaaaaaaaa"); });
	rejectZar("offset", corrupt, "outside the file", [](Bytes &b) { put(b, kZarTable + 16 + 4, 0xFFFFFFFF); });
	rejectZar("size", corrupt, "outside the file", [](Bytes &b) { put(b, kZarTable + 32 + 8, 129); });
}

void exercise(Bytes bytes) {
	MemorySource source(std::move(bytes));
	if (const auto zdb = Zdb::open(source)) {
		for (const auto &entry : zdb->entries()) {
			const auto data = zdb->load(entry);
			check(data || entry.dependency || data.error().message.contains("CRC"), "opened zdb is readable");
		}
	}
	if (const auto zar = Zar::open(source)) {
		for (const auto &entry : zar->entries()) {
			Bytes data(entry.size);
			check(source.read(entry.offset, data).has_value(), "opened zar is readable");
		}
	}
}

void testDamage() {
	std::mt19937 random(9);
	for (const Bytes &good : {makeZdb(64, 1), makeZdb(16, 10), makeZar()}) {
		for (std::size_t size = 0; size < good.size(); ++size) {
			exercise(Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size)));
		}
		for (int n = 0; n < 20000; ++n) {
			Bytes bytes = good;
			for (int k = 0; k < 2; ++k) {
				bytes[random() % 0x240] = static_cast<std::byte>(random());
			}
			exercise(std::move(bytes));
		}
	}
}

}  // namespace

int main() {
	testZdb();
	testZar();
	testRejects();
	testDamage();
	return failures == 0 ? 0 : 1;
}
