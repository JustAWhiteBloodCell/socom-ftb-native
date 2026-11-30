#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <random>
#include <string_view>
#include <system_error>
#include <thread>

#include "cache/sha256.h"
#include "cache/store.h"
#include "convert/texture.h"

using namespace socom;
using cache::Bytes;
using cache::CacheKey;
using cache::Store;
namespace fs = std::filesystem;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

Bytes bytes(std::string_view text) {
	const auto raw = std::as_bytes(std::span(text));
	return {raw.begin(), raw.end()};
}

// A fresh directory under the build directory, removed at the end.
struct Scratch {
	fs::path path;
	explicit Scratch(const std::string &name) : path(fs::current_path() / ("store_test_" + name)) {
		fs::remove_all(path);
	}
	~Scratch() { fs::remove_all(path); }
};

std::size_t files(const fs::path &path) {
	std::size_t n = 0;
	for ([[maybe_unused]] const auto &entry : fs::directory_iterator(path)) {
		++n;
	}
	return n;
}

Bytes readFile(const fs::path &path) {
	std::ifstream file(path, std::ios::binary);
	const std::string text((std::istreambuf_iterator<char>(file)), {});
	return bytes(text);
}

void writeFile(const fs::path &path, const Bytes &data) {
	std::ofstream file(path, std::ios::binary | std::ios::trunc);
	file.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
}

void testSha256() {
	// The published examples, and lengths around the padding's edge.
	const auto hex = [](const std::string &text) { return cache::toHex(cache::sha256(bytes(text))); };
	check(hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "sha256 empty");
	check(hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "sha256 abc");
	check(hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
			  "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1", "sha256 two blocks");
	check(hex(std::string(1000000, 'a')) == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", "sha256 long");
	check(hex(std::string(64, 'a')) == "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb", "sha256 64");
	check(hex(std::string(55, 'a')) == "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318", "sha256 55");
	check(hex(std::string(56, 'a')) == "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a", "sha256 56");
}

void testRoundTrip() {
	const Scratch scratch("round");
	auto store = Store::open(scratch.path / "a" / "b");
	check(store.has_value(), "open makes directories");
	const CacheKey key{"source", {"tex", 1}, "opt"};
	check(!store->load(key), "empty store");
	check(store->save(key, bytes("hello")) && store->load(key) == bytes("hello"), "save and load");
	check(store->save(key, bytes("other")) && store->load(key) == bytes("other"), "replace");
	check(store->save({"source", {"tex", 1}, "empty"}, {}) && store->load({"source", {"tex", 1}, "empty"}) == Bytes(), "empty data");
	for (const CacheKey &miss : {CacheKey{"sourcf", {"tex", 1}, "opt"}, CacheKey{"source", {"tey", 1}, "opt"},
								 CacheKey{"source", {"tex", 2}, "opt"}, CacheKey{"source", {"tex", 1}, ""}}) {
		check(!store->load(miss), "another key is a miss");
	}
	auto again = Store::open(scratch.path / "a" / "b");
	check(again && again->load(key) == bytes("other"), "a later run");
	check(files(scratch.path / "a" / "b") == 2, "no leftovers");
	writeFile(scratch.path / "plain", {});
	check(!Store::open(scratch.path / "plain") && !Store::open(scratch.path / "plain" / "below"), "not a directory");
}

void testGetOrBuild() {
	const Scratch scratch("build");
	auto store = Store::open(scratch.path);
	int built = 0;
	const std::function<std::expected<Bytes, int>()> build = [&]() -> std::expected<Bytes, int> {
		++built;
		return bytes("made");
	};
	const CacheKey key{"s", {"c", 1}, ""};
	check(store->getOrBuild<int>(key, build) == bytes("made") && store->getOrBuild<int>(key, build) == bytes("made") && built == 1, "built once");
	check(store->hits() == 1 && store->misses() == 1 && store->failedSaves() == 0, "counts");
	check(store->getOrBuild<int>({"s", {"c", 2}, ""}, build) && built == 2, "a new version builds again");
	const std::function<std::expected<Bytes, int>()> fail = []() -> std::expected<Bytes, int> { return std::unexpected(5); };
	const auto failed = store->getOrBuild<int>({"t", {"c", 1}, ""}, fail);
	check(!failed && failed.error() == 5 && !store->load({"t", {"c", 1}, ""}), "a failed build is not cached");
	// The directory is gone: the data still comes back.
	fs::remove_all(scratch.path);
	const auto lost = store->getOrBuild<int>({"u", {"c", 1}, ""}, build);
	check(lost == bytes("made") && store->failedSaves() == 1, "works without a directory");
}

void testDamage() {
	const Scratch scratch("damage");
	auto store = Store::open(scratch.path);
	const CacheKey key{"source", {"tex", 1}, "opt"};
	check(store->save(key, bytes("some data")), "save");
	const fs::path path = store->pathOf(key);
	const Bytes good = readFile(path);
	for (std::size_t size = 0; size < good.size(); ++size) {
		writeFile(path, Bytes(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(size)));
		check(!store->load(key), "truncated to " + std::to_string(size));
	}
	for (std::size_t i = 0; i < good.size(); ++i) {
		for (const int bit : {0, 7}) {
			Bytes bad = good;
			bad[i] ^= static_cast<std::byte>(1 << bit);
			writeFile(path, bad);
			check(!store->load(key), "flipped bit in byte " + std::to_string(i));
		}
	}
	Bytes longer = good;
	longer.push_back(std::byte{0});
	writeFile(path, longer);
	check(!store->load(key), "one byte more");
	// Another entry's file under this name: intact, but not what was asked for.
	const CacheKey other{"other", {"tex", 1}, "opt"};
	check(store->save(other, bytes("not this")), "save other");
	fs::copy_file(store->pathOf(other), path, fs::copy_options::overwrite_existing);
	check(!store->load(key), "another key's file");
	fs::remove(path);
	fs::create_directory(path);
	check(!store->load(key) && !store->save(key, bytes("x")), "a directory in the way");
	check(files(scratch.path) == 2, "a failed save leaves nothing");
	fs::remove(path);
	int built = 0;
	const std::function<std::expected<Bytes, int>()> build = [&]() -> std::expected<Bytes, int> {
		++built;
		return bytes("some data");
	};
	writeFile(path, bytes("junk"));
	check(store->getOrBuild<int>(key, build) == bytes("some data") && built == 1 && store->load(key) == bytes("some data"), "damage is repaired");
}

// The lengths are covered by the digest, so only a file with a right digest reaches their checks.
void testForgedLengths() {
	const Scratch scratch("forged");
	auto store = Store::open(scratch.path);
	const CacheKey key{"source", {"tex", 1}, "opt"};
	check(store->save(key, bytes("some data")), "save");
	const fs::path path = store->pathOf(key);
	const Bytes good = readFile(path);
	for (const std::size_t field : {std::size_t{40}, std::size_t{44}, std::size_t{52}}) {
		for (const std::uint8_t value : {std::uint8_t{0}, std::uint8_t{200}, std::uint8_t{255}}) {
			Bytes bad = good;
			bad[field] = static_cast<std::byte>(value);
			bad[field + 3] = static_cast<std::byte>(value == 255 ? 255 : 0);
			const auto digest = cache::sha256(std::span<const std::byte>(bad).subspan(40));
			std::ranges::copy(std::as_bytes(std::span(digest)), bad.begin() + 8);
			writeFile(path, bad);
			check(!store->load(key), "forged length at " + std::to_string(field));
		}
	}
	// A key length past the end, and the data length that makes the sum come out right by wrapping.
	Bytes wrapped = good;
	const std::uint64_t keySize = 4000, nameSize = 3, dataSize = good.size() - 60 - keySize - nameSize;
	for (std::size_t i = 0; i < 4; ++i) {
		wrapped[40 + i] = static_cast<std::byte>(keySize >> (8 * i));
	}
	for (std::size_t i = 0; i < 8; ++i) {
		wrapped[52 + i] = static_cast<std::byte>(dataSize >> (8 * i));
	}
	const auto digest = cache::sha256(std::span<const std::byte>(wrapped).subspan(40));
	std::ranges::copy(std::as_bytes(std::span(digest)), wrapped.begin() + 8);
	writeFile(path, wrapped);
	check(!store->load(key), "forged lengths that wrap");
}

void testPrune() {
	const Scratch scratch("prune");
	auto store = Store::open(scratch.path);
	const CacheKey oldOne{"s", {"tex", 1}, ""}, newOne{"s", {"tex", 2}, ""}, mesh{"s", {"mesh", 1}, ""};
	for (const CacheKey &key : {oldOne, newOne, mesh}) {
		check(store->save(key, bytes("x")), "save");
	}
	writeFile(scratch.path / "notes.txt", bytes("mine"));
	writeFile(scratch.path / "foreign.asset", bytes("not a cache file at all, but long enough to be read as one, surely so"));
	writeFile(scratch.path / "a.asset.1.tmp", bytes("old"));
	writeFile(scratch.path / "b.asset.2.tmp", bytes("new"));
	writeFile(scratch.path / "unrelated.tmp", bytes("mine"));
	const auto past = fs::file_time_type::clock::now() - std::chrono::hours(2);
	fs::last_write_time(scratch.path / "a.asset.1.tmp", past);
	fs::last_write_time(scratch.path / "unrelated.tmp", past);
	const Scratch outside("outside");
	fs::create_directories(outside.path);
	fs::copy_file(store->pathOf(oldOne), outside.path / "kept.asset");
	// Not all libraries can make links on Windows.
	std::error_code noLink;
	fs::create_symlink(outside.path / "kept.asset", scratch.path / "link.asset", noLink);
#ifndef _WIN32
	check(!noLink, "a link is made");
#endif

	// An old entry in every way but its name, and one in every way but its magic.
	fs::copy_file(store->pathOf(oldOne), scratch.path / "renamed.bin");
	Bytes lookalike = readFile(store->pathOf(oldOne));
	lookalike[0] = std::byte{'X'};
	writeFile(scratch.path / "lookalike.asset", lookalike);

	const cache::ConverterId current[] = {{"tex", 2}};
	check(store->prune(current) == 2, "prunes the old version and the old leftover");
	check(!store->load(oldOne) && store->load(newOne) && store->load(mesh), "keeps current and unknown converters");
	for (const char *name : {"notes.txt", "foreign.asset", "b.asset.2.tmp", "unrelated.tmp", "link.asset", "renamed.bin", "lookalike.asset"}) {
		check(fs::exists(scratch.path / name) || (noLink && std::string_view(name) == "link.asset"), std::string("keeps ") + name);
	}
	check(fs::exists(outside.path / "kept.asset") && !fs::exists(scratch.path / "a.asset.1.tmp"), "outside is untouched");
	check(store->prune(current) == 0 && store->prune({}) == 0, "nothing more to do");
}

void testThreads() {
	const Scratch scratch("threads");
	auto store = Store::open(scratch.path);
	const CacheKey key{"s", {"c", 1}, ""};
	std::atomic<int> wrong = 0, seen = 0, unsaved = 0;
	{
		std::vector<std::jthread> threads;
		for (int t = 0; t < 4; ++t) {
			threads.emplace_back([&, t] {
				const Store mine = *store;
				for (int i = 0; i < 60; ++i) {
					// Every writer writes one repeated letter, so a mixture would show.
					if (!mine.save(key, bytes(std::string(5000 + static_cast<std::size_t>(t), static_cast<char>('a' + t))))) {
						++unsaved;
					}
					if (const auto data = mine.load(key)) {
						++seen;
						const auto letter = std::to_integer<std::size_t>((*data)[0]) - 'a';
						if (letter > 3 || *data != bytes(std::string(5000 + letter, static_cast<char>('a' + letter)))) {
							++wrong;
						}
					}
				}
			});
		}
	}
#ifdef _WIN32
	// Windows does not replace a file that is open, so some are not saved, or not found for a moment.
	const bool enough = unsaved < 240 && seen > 0;
#else
	const bool enough = unsaved == 0 && seen == 240;
#endif
	check(wrong == 0 && enough && files(scratch.path) == 1 && store->load(key).has_value(),
		  "threads: " + std::to_string(wrong) + " wrong, " + std::to_string(unsaved) + " unsaved, " + std::to_string(seen) + " seen, " + std::to_string(files(scratch.path)) + " files");
}

// A 16x8 texture of format 5 with a 5650 palette, all generated here.
Bytes makeRecord(std::uint8_t seed) {
	Bytes out(0x30 + 128 + 512);
	const auto put = [&out](std::size_t at, std::uint32_t value) {
		for (std::size_t i = 0; i < 4; ++i) {
			out[at + i] = static_cast<std::byte>(value >> (8 * i));
		}
	};
	put(0x0C, 0x30);
	put(0x10, 5);
	put(0x14, 16 | 8 << 16);
	put(0x18, 16);
	put(0x1C, 0x30 + 128);
	put(0x24, 16 | 1 << 16);
	for (std::size_t i = 0x30; i < out.size(); ++i) {
		out[i] = static_cast<std::byte>(i * 7 + seed);
	}
	return out;
}

void testTextureConverter() {
	const Scratch scratch("texture");
	auto store = Store::open(scratch.path);
	const Bytes record = makeRecord(1);
	const auto first = convert::convertTexture(*store, record);
	const auto second = convert::convertTexture(*store, record);
	check(first && first->width == 16 && first->height == 8 && first->rgba.size() == 512, "converts");
	check(second && *second == *first && store->hits() == 1 && store->misses() == 1, "from the cache, the same");
	const auto other = convert::convertTexture(*store, makeRecord(2));
	check(other && other->rgba != first->rgba && store->misses() == 2, "another record");
	Bytes bad = record;
	bad[0x10] = std::byte{9};
	check(!convert::convertTexture(*store, bad) && !convert::convertTexture(*store, bad) && files(scratch.path) == 2, "failures are not cached");
	// An intact entry that is not a picture: only a bug could write it, and it must not be used.
	const std::string source = cache::toHex(cache::sha256(record));
	for (const Bytes &shape : {bytes("short"), bytes("0123456789"), Bytes()}) {
		check(store->save({source, convert::kTextureConverter, ""}, shape), "save odd entry");
		check(!convert::convertTexture(*store, record), "odd entry is refused");
	}
}

}  // namespace

int main() {
	testSha256();
	testRoundTrip();
	testGetOrBuild();
	testDamage();
	testForgedLengths();
	testPrune();
	testThreads();
	testTextureConverter();
	return failures == 0 ? 0 : 1;
}
