#include <zlib.h>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <random>
#include <vector>

#include "disc/disc.h"

using namespace socom::disc;
using Bytes = std::vector<std::byte>;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

void put(Bytes &out, std::uint64_t value, int bytes) {
	for (int i = 0; i < bytes; ++i) {
		out.push_back(static_cast<std::byte>(value >> (8 * i)));
	}
}

void patch(Bytes &bytes, std::size_t at, std::uint64_t value, int count) {
	Bytes le;
	put(le, value, count);
	std::copy(le.begin(), le.end(), bytes.begin() + static_cast<std::ptrdiff_t>(at));
}

Bytes deflateRaw(std::span<const std::byte> in) {
	z_stream s{};
	deflateInit2(&s, 9, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
	Bytes out(deflateBound(&s, static_cast<uLong>(in.size())) + 16);
	Bytes copy(in.begin(), in.end());
	s.next_in = reinterpret_cast<Bytef *>(copy.data());
	s.avail_in = static_cast<uInt>(copy.size());
	s.next_out = reinterpret_cast<Bytef *>(out.data());
	s.avail_out = static_cast<uInt>(out.size());
	check(deflate(&s, Z_FINISH) == Z_STREAM_END, "deflate");
	out.resize(s.total_out);
	deflateEnd(&s);
	return out;
}

// Alternates compressible and random sectors, so a CSO of it has both kinds of block.
Bytes makeDisc(std::size_t sectors) {
	std::mt19937 random(7);
	Bytes disc(sectors * kSectorSize);
	for (std::size_t i = 0; i < disc.size(); ++i) {
		const std::size_t sector = i / kSectorSize;
		disc[i] = static_cast<std::byte>(sector % 2 == 0 ? sector : random());
	}
	return disc;
}

Bytes makeCso(const Bytes &disc, std::uint32_t blockSize, unsigned align, std::uint32_t headerSize) {
	const std::size_t blocks = (disc.size() + blockSize - 1) / blockSize;
	Bytes out;
	for (char c : {'C', 'I', 'S', 'O'}) {
		out.push_back(static_cast<std::byte>(c));
	}
	put(out, headerSize, 4);
	put(out, disc.size(), 8);
	put(out, blockSize, 4);
	put(out, 1, 1);
	put(out, align, 1);
	put(out, 0, 2);
	out.resize(out.size() + (blocks + 1) * 4);
	const auto pad = [&] {
		while (out.size() % (std::size_t{1} << align) != 0) {
			out.push_back(std::byte{0});
		}
	};
	for (std::size_t i = 0; i <= blocks; ++i) {
		pad();
		std::uint64_t entry = out.size() >> align;
		if (i < blocks) {
			const std::span<const std::byte> all(disc);
			const auto block = all.subspan(i * blockSize, std::min<std::size_t>(blockSize, disc.size() - i * blockSize));
			Bytes packed = deflateRaw(block);
			if (packed.size() >= block.size()) {
				entry |= 0x80000000u;
				packed.assign(block.begin(), block.end());
			}
			out.insert(out.end(), packed.begin(), packed.end());
		}
		patch(out, 24 + i * 4, entry, 4);
	}
	return out;
}

std::filesystem::path write(const Bytes &bytes) {
	const std::filesystem::path path = "disc_test.tmp";
	std::ofstream file(path, std::ios::binary | std::ios::trunc);
	file.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	return path;
}

// Reads the whole disc. Any answer is fine for damaged input as long as nothing is out of bounds.
std::expected<Bytes, Error> readAll(const Bytes &image) {
	auto disc = openDisc(write(image));
	if (!disc) {
		return std::unexpected(disc.error());
	}
	Bytes out(static_cast<std::size_t>((*disc)->size()));
	if (auto done = (*disc)->read(0, out); !done) {
		return std::unexpected(done.error());
	}
	return out;
}

void expectError(const Bytes &image, ErrorCode code, const std::string &what) {
	const auto result = readAll(image);
	check(!result && result.error().code == code, what);
}

void testRoundTrip() {
	const Bytes disc = makeDisc(37);
	check(readAll(disc) == disc, "iso");
	for (const std::uint32_t blockSize : {2048u, 4096u, 16384u}) {
		for (const unsigned align : {0u, 2u, 11u}) {
			for (const std::uint32_t headerSize : {0u, 24u}) {
				check(readAll(makeCso(disc, blockSize, align, headerSize)) == disc,
					  "cso " + std::to_string(blockSize) + "/" + std::to_string(align));
			}
		}
	}
}

void testRanges() {
	const Bytes data = makeDisc(9);
	for (const Bytes &image : {data, makeCso(data, 4096, 0, 0)}) {
		auto disc = openDisc(write(image));
		check(disc.has_value(), "open for ranges");
		if (!disc) {
			continue;
		}
		std::mt19937 random(3);
		for (int i = 0; i < 500; ++i) {
			const std::size_t at = random() % data.size();
			Bytes out(random() % (data.size() - at + 1));
			check((*disc)->read(at, out).has_value() && std::equal(out.begin(), out.end(), data.begin() + static_cast<std::ptrdiff_t>(at)),
				  "scattered read");
		}
		Bytes two(2);
		check((*disc)->read(data.size(), std::span<std::byte>()).has_value(), "empty read at the end");
		for (const std::uint64_t at : {std::uint64_t{data.size() - 1}, std::uint64_t{data.size()}, ~std::uint64_t{0}}) {
			const auto result = (*disc)->read(at, two);
			check(!result && result.error().code == ErrorCode::OutOfRange, "read past the end");
		}
		// A refused read must not break the next one.
		check((*disc)->read(0, two).has_value() && two[0] == data[0], "read after a refused read");
	}
}

void testRejects() {
	const Bytes good = makeCso(makeDisc(8), 2048, 0, 0);
	const auto with = [&](std::size_t at, std::uint64_t value, int count) {
		Bytes bytes = good;
		patch(bytes, at, value, count);
		return bytes;
	};
	expectError({}, ErrorCode::Corrupt, "empty file");
	expectError(Bytes(2049), ErrorCode::Corrupt, "partial sector");
	expectError(with(0, 0x4F53495A, 4), ErrorCode::Unsupported, "ZISO");
	expectError(with(20, 2, 1), ErrorCode::Unsupported, "CSO version 2");
	expectError(with(4, 99, 4), ErrorCode::Corrupt, "header size");
	for (const std::uint64_t size : {0ull, 2047ull, 1ull << 40, 0xFFFFFFFFFFFFF800ull}) {
		expectError(with(8, size, 8), ErrorCode::Corrupt, "disc size");
	}
	for (const std::uint64_t size : {0ull, 1ull, 1024ull, 3000ull, 1ull << 31}) {
		expectError(with(16, size, 4), ErrorCode::Corrupt, "block size");
	}
	expectError(with(21, 40, 1), ErrorCode::Corrupt, "alignment");
	expectError(with(24, 0, 4), ErrorCode::Corrupt, "block inside the header");
	expectError(with(28, 0x7FFFFFFF, 4), ErrorCode::Corrupt, "block past the end");
	expectError(with(24 + 9 * 4, 0x600DF00D, 4), ErrorCode::Corrupt, "first block data");
	check(!openDisc("no-such-file"), "missing file");
	check(!openDisc("."), "directory");
}

// Each of these is only wrong in one place, so only the check meant for it can refuse it.
void testBlockChecks() {
	const Bytes data = makeDisc(4);
	const Bytes good = makeCso(data, 2048, 0, 0);
	const auto entry = [&](std::size_t i) {
		std::uint32_t value = 0;
		std::memcpy(&value, good.data() + 24 + i * 4, 4);
		return value;
	};
	check((entry(1) >> 31) == 1 && (entry(0) >> 31) == 0, "fixture has both kinds of block");

	Bytes shortPlain = good;
	patch(shortPlain, 24 + 2 * 4, (entry(1) & 0x7FFFFFFFu) + 10, 4);
	if (auto disc = openDisc(write(shortPlain))) {
		Bytes sector(kSectorSize);
		const auto result = (*disc)->read(kSectorSize, sector);
		check(!result && result.error().code == ErrorCode::Corrupt, "short plain block");
	} else {
		check(false, "short plain block opens");
	}

	Bytes descending = good;
	patch(descending, 24 + 1 * 4, entry(2), 4);
	patch(descending, 24 + 2 * 4, entry(1), 4);
	check(!openDisc(write(descending)), "descending index is refused at open");

	// A valid deflate stream that ends before the block is full.
	Bytes underfull = makeCso(makeDisc(1), 2048, 0, 0);
	underfull.resize(24 + 2 * 4);
	const Bytes packed = deflateRaw(Bytes(100));
	underfull.insert(underfull.end(), packed.begin(), packed.end());
	patch(underfull, 24 + 4, underfull.size(), 4);
	expectError(underfull, ErrorCode::Corrupt, "underfull block");
}

void testDamage() {
	const Bytes good = makeCso(makeDisc(6), 2048, 0, 0);
	for (std::size_t size = 0; size < good.size(); ++size) {
		check(!readAll(Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size))), "truncated to " + std::to_string(size));
	}
	std::mt19937 random(11);
	for (int i = 0; i < 4000; ++i) {
		Bytes bytes = good;
		const std::size_t limit = i % 2 == 0 ? 24 + 7 * 4 : bytes.size();
		bytes[random() % limit] = static_cast<std::byte>(random());
		(void)readAll(bytes);
	}
}

}  // namespace

int main() {
	testRoundTrip();
	testRanges();
	testRejects();
	testBlockChecks();
	testDamage();
	std::filesystem::remove("disc_test.tmp");
	return failures == 0 ? 0 : 1;
}
