#include <algorithm>
#include <cstdio>
#include <cstring>
#include <functional>
#include <random>
#include <vector>

#include "vfs/iso9660.h"

using namespace socom;
using vfs::Error;
using vfs::ErrorCode;
using vfs::IsoTree;
using Bytes = std::vector<std::byte>;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

class MemoryDisc final : public disc::Disc {
public:
	explicit MemoryDisc(Bytes data) : data_(std::move(data)) {}
	std::uint64_t size() const override { return data_.size(); }

private:
	std::expected<void, Error> readInRange(std::uint64_t offset, std::span<std::byte> out) override {
		std::copy_n(data_.begin() + static_cast<std::ptrdiff_t>(offset), out.size(), out.begin());
		return {};
	}
	Bytes data_;
};

// A small disc built by hand. Sector numbers are fixed so tests can damage exact places:
// 16 descriptor, 17 terminator, 20 root (2 sectors), 22 SUB, 23 SUB/DEEP, 30.. file data.
struct Image {
	Bytes bytes = Bytes(40 * 2048);
	std::vector<std::size_t> recordAt;  // where each record was put, in order
	std::size_t cursor = 0;

	void put(std::size_t at, std::uint64_t value, int count) {
		for (int i = 0; i < count; ++i) {
			bytes[at + static_cast<std::size_t>(i)] = static_cast<std::byte>(value >> (8 * i));
		}
	}
	void text(std::size_t at, std::string_view value) { std::memcpy(bytes.data() + at, value.data(), value.size()); }

	void record(std::string_view name, std::uint32_t sector, std::uint32_t size, unsigned flags) {
		std::size_t length = 33 + name.size();
		length += length % 2;
		recordAt.push_back(cursor);
		put(cursor, length, 1);
		put(cursor + 2, sector, 4);
		put(cursor + 10, size, 4);
		put(cursor + 25, flags, 1);
		put(cursor + 32, name.size(), 1);
		text(cursor + 33, name);
		cursor += length;
	}
	void begin(std::uint32_t sector, std::uint32_t size, std::uint32_t parent) {
		cursor = sector * std::size_t{2048};
		record(std::string_view("\0", 1), sector, size, 2);
		record("\1", parent, 2048, 2);
	}
};

// Records 0-7: root ".", "..", A.BIN, EMPTY, SUB, (next sector) Z.TXT; then SUB ".", "..", DEEP ...
Image makeImage() {
	Image image;
	for (std::size_t sector : {16u, 17u}) {
		image.put(sector * 2048, sector == 16 ? 1 : 255, 1);
		image.text(sector * 2048 + 1, "CD001");
	}
	image.put(16 * 2048 + 128, 2048, 2);
	image.cursor = 16 * 2048 + 156;
	image.record(std::string_view("\0", 1), 20, 4096, 2);
	image.recordAt.clear();
	image.begin(20, 4096, 20);
	image.record("A.BIN;1", 30, 5000, 0);
	image.record("EMPTY.;1", 0xFFFFFFFF, 0, 0);
	image.record("SUB", 22, 2048, 2);
	image.cursor = 21 * 2048;
	image.record("Z.TXT;1", 33, 3, 0);
	image.begin(22, 2048, 20);
	image.record("DEEP", 23, 2048, 2);
	image.begin(23, 2048, 22);
	image.record("a.bin;1", 34, 2048, 0);
	for (std::size_t i = 30 * 2048; i < image.bytes.size(); ++i) {
		image.bytes[i] = static_cast<std::byte>(i * 7 + i / 2048);
	}
	return image;
}

enum Record { kRootSelf, kRootParent, kA, kEmpty, kSub, kZ, kSubSelf, kSubParent, kDeep };

std::expected<IsoTree, Error> open(Bytes bytes) { return IsoTree::open(std::make_unique<MemoryDisc>(std::move(bytes))); }

// reason: text the error must contain, where another check would refuse the same image later.
void expectError(const std::string &what, ErrorCode code, const std::function<void(Image &)> &damage,
				 const std::string &reason = "") {
	Image image = makeImage();
	damage(image);
	const auto tree = open(std::move(image.bytes));
	check(!tree && tree.error().code == code && tree.error().message.contains(reason), what + (tree ? " (opened)" : " (" + tree.error().message + ")"));
}

void testTree() {
	const Image image = makeImage();
	auto tree = open(image.bytes);
	check(tree.has_value(), "opens");
	if (!tree) {
		return;
	}
	check(tree->entries().size() == 6, "entry count");
	const auto *a = tree->find("a.bin");
	const auto *deep = tree->find("//SUB/deep/A.BIN");
	check(a != nullptr && a->path == "A.BIN" && a->size == 5000 && !a->directory, "file");
	check(deep != nullptr && deep->path == "SUB/DEEP/a.bin", "nested file, any case");
	check(tree->find("z.txt") != nullptr, "record in a directory's second sector");
	check(tree->find("sub") != nullptr && tree->find("sub")->directory, "directory");
	check(tree->find("") == nullptr && tree->find("/") == nullptr && tree->find("nope") == nullptr, "absent");
	if (a == nullptr) {
		return;
	}
	Bytes out(5000);
	check(tree->read(*a, 0, out).has_value() && std::equal(out.begin(), out.end(), image.bytes.begin() + 30 * 2048), "contents");
	Bytes tail(10);
	check(tree->read(*a, 4990, tail).has_value() && std::equal(tail.begin(), tail.end(), out.begin() + 4990), "tail");
	for (const std::uint64_t at : {std::uint64_t{4991}, std::uint64_t{5001}, ~std::uint64_t{0}}) {
		const auto result = tree->read(*a, at, tail);
		check(!result && result.error().code == ErrorCode::OutOfRange, "read past the end of a file");
	}
	check(tree->read(*tree->find("empty."), 0, {}).has_value(), "empty file");
	check(!tree->read(*tree->find("sub"), 0, {}), "directory is not readable");
}

void testRejects() {
	const auto corrupt = ErrorCode::Corrupt;
	const auto at = [](Image &i, Record r, std::size_t field) { return i.recordAt[r] + field; };
	check(!open({}), "empty disc");
	check(!open(Bytes(2048 * 16)), "no descriptors");
	expectError("magic", corrupt, [](Image &i) { i.text(16 * 2048 + 1, "XXXXX"); });
	expectError("no primary descriptor", corrupt, [](Image &i) { i.put(16 * 2048, 2, 1); });
	expectError("no terminator", corrupt, [](Image &i) {
		for (std::size_t s = 16; s < 40; ++s) {
			i.put(s * 2048, 2, 1);
			i.text(s * 2048 + 1, "CD001");
		}
	});
	expectError("block size", ErrorCode::Unsupported, [](Image &i) { i.put(16 * 2048 + 128, 512, 2); });
	expectError("root flag", corrupt, [](Image &i) { i.put(16 * 2048 + 156 + 25, 0, 1); });
	expectError("root size 0", corrupt, [](Image &i) { i.put(16 * 2048 + 156 + 10, 0, 4); });
	expectError("root part sector", corrupt, [](Image &i) { i.put(16 * 2048 + 156 + 10, 2049, 4); });
	expectError("root past the end", corrupt, [](Image &i) { i.put(16 * 2048 + 156 + 2, 39, 4); });
	expectError("file past the end", corrupt, [&](Image &i) { i.put(at(i, kA, 10), 11 * 2048, 4); });
	expectError("file far past the end", corrupt, [&](Image &i) { i.put(at(i, kA, 2), 0xFFFFFFFF, 4); });
	expectError("record too short", corrupt, [&](Image &i) { i.put(at(i, kA, 0), 33, 1); });
	expectError("record crosses a sector", corrupt, [](Image &i) {
		// SUB has ".", ".." and DEEP. Pad to 40 bytes from the end of the sector, then claim 60.
		std::size_t left = 2048 - 34 - 34 - 38;
		for (int n = 0; left > 40; ++n) {
			const std::size_t length = left - 40 >= 34 + 250 ? 250 : left - 40;
			i.cursor = 23 * 2048 - left;
			i.record("F" + std::to_string(n), 30, 1, 0);
			i.put(i.recordAt.back(), length, 1);
			left -= length;
		}
		i.cursor = 23 * 2048 - 40;
		i.record("X", 30, 1, 0);
		i.put(i.recordAt.back(), 60, 1);
	}, "record length");
	expectError("name length 0", corrupt, [&](Image &i) { i.put(at(i, kA, 32), 0, 1); }, "name length");
	expectError("name longer than its record", corrupt, [&](Image &i) { i.put(at(i, kA, 32), 9, 1); });
	for (const std::string_view name : {"../.BIN", "A\\B.BIN", "A\nB.BIN", ";1;1;1;", "..;1   "}) {
		expectError("name", corrupt, [&](Image &i) { i.text(at(i, kA, 33), name); });
	}
	expectError("same name twice", corrupt, [&](Image &i) { i.text(at(i, kZ, 33), "A.BIN;1"); });
	expectError("same name, other case", corrupt, [&](Image &i) { i.text(at(i, kZ, 33), "a.bin;1"); });
	expectError("multi-extent", ErrorCode::Unsupported, [&](Image &i) { i.put(at(i, kA, 25), 0x80, 1); });
	expectError("extended attributes", ErrorCode::Unsupported, [&](Image &i) { i.put(at(i, kA, 1), 1, 1); });
	expectError("interleaved", ErrorCode::Unsupported, [&](Image &i) { i.put(at(i, kA, 26), 1, 1); });
	expectError("interleave gap", ErrorCode::Unsupported, [&](Image &i) { i.put(at(i, kA, 27), 1, 1); });
	expectError("primary descriptor after the terminator", corrupt, [](Image &i) {
		for (std::size_t n = 0; n < 2048; ++n) {
			std::swap(i.bytes[16 * 2048 + n], i.bytes[17 * 2048 + n]);
		}
	}, "no primary");
	expectError("cycle to the root", corrupt, [&](Image &i) {
		i.put(at(i, kDeep, 2), 20, 4);
		i.put(at(i, kDeep, 10), 4096, 4);
	}, "reached twice");
	expectError("cycle to itself", corrupt, [&](Image &i) { i.put(at(i, kDeep, 2), 22, 4); }, "reached twice");
}

void testDepth() {
	Image image = makeImage();
	image.bytes.resize(200 * 2048);
	for (std::uint32_t s = 100; s < 150; ++s) {
		image.begin(s, 2048, s);
		image.record("D", s + 1, 2048, 2);
	}
	image.put(image.recordAt[kDeep] + 2, 100, 4);
	const auto tree = open(std::move(image.bytes));
	check(!tree && tree.error().message.find("too deep") != std::string::npos, "depth limit");
}

void testLimits() {
	{
		Image image = makeImage();
		image.bytes.resize(9000 * 2048);
		image.put(image.recordAt[kDeep] + 2, 100, 4);
		image.put(image.recordAt[kDeep] + 10, (1u << 24) + 2048, 4);
		const auto tree = open(std::move(image.bytes));
		check(!tree && tree.error().message.contains("too large"), "directory bytes limit");
	}
	{
		// 7200 sectors of 50 short records is past the entry limit and within the byte limit.
		Image image = makeImage();
		image.bytes.resize(7400 * 2048);
		image.put(image.recordAt[kDeep] + 2, 100, 4);
		image.put(image.recordAt[kDeep] + 10, 7200 * 2048, 4);
		unsigned n = 0;
		for (std::size_t sector = 100; sector < 7300; ++sector) {
			image.cursor = sector * 2048;
			for (int k = 0; k < 50; ++k) {
				std::string name(6, 'A');
				for (std::size_t c = 0, v = n++; c < 6; ++c, v /= 26) {
					name[c] = static_cast<char>('A' + v % 26);
				}
				image.record(name, 30, 1, 0);
			}
		}
		const auto tree = open(std::move(image.bytes));
		check(!tree && tree.error().message.contains("too many"), "entry limit");
	}
}

void testDamage() {
	const Image good = makeImage();
	for (std::size_t sectors = 0; sectors < 34; ++sectors) {
		check(!open(Bytes(good.bytes.begin(), good.bytes.begin() + static_cast<std::ptrdiff_t>(sectors * 2048))), "truncated");
	}
	std::mt19937 random(5);
	for (int n = 0; n < 20000; ++n) {
		Bytes bytes = good.bytes;
		for (int k = 0; k < 3; ++k) {
			const std::size_t sector = std::vector<std::size_t>{16, 20, 21, 22, 23}[random() % 5];
			bytes[sector * 2048 + random() % 260] = static_cast<std::byte>(random());
		}
		auto tree = open(std::move(bytes));
		if (!tree) {
			continue;
		}
		for (const auto &[key, entry] : tree->entries()) {
			Bytes out(static_cast<std::size_t>(std::min<std::uint64_t>(entry.size, 64)));
			check(entry.directory || tree->read(entry, entry.size - out.size(), out).has_value(), "opened tree is readable");
		}
	}
}

}  // namespace

int main() {
	testTree();
	testRejects();
	testDepth();
	testLimits();
	testDamage();
	return failures == 0 ? 0 : 1;
}
