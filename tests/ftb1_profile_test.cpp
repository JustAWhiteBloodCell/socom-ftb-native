// Fireteam Bravo 1's kept profile: written and read back, and refused when it is cut short, damaged, of another version or of another disc.
#include <zlib.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>

#include "apps/ftb1_profile.h"

using namespace socom;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

const std::string kDisc = "TEST-00001";

apps::Ftb1Profile made() {
	apps::Ftb1Profile out;
	out.lines = {{0x1234, "NAME"}, {0xABCD0000, ""}, {0xFFFFFFFF, std::string(apps::Ftb1Profile::kLongestLine, 'z')}};
	return out;
}

}  // namespace

int main() {
	const auto bytes = apps::saveFtb1Profile(made(), kDisc);
	const auto back = apps::loadFtb1Profile(bytes, kDisc);
	check(back && *back == made(), "read back as written: " + (back ? std::string() : back.error()));
	check(apps::loadFtb1Profile(apps::saveFtb1Profile({}, kDisc), kDisc).has_value(), "one without lines");
	check(!apps::loadFtb1Profile(bytes, "TEST-00002"), "of another disc");

	for (std::size_t size = 0; size < bytes.size(); ++size) {
		if (apps::loadFtb1Profile(std::span(bytes).first(size), kDisc)) {
			check(false, "cut short to " + std::to_string(size) + " bytes");
		}
	}
	for (std::size_t at = 0; at < bytes.size(); ++at) {
		auto damaged = bytes;
		damaged[at] ^= std::byte{0x41};
		if (apps::loadFtb1Profile(damaged, kDisc)) {
			check(false, "a byte changed at " + std::to_string(at));
		}
	}
	auto newer = bytes;
	newer[4] = std::byte{2};
	const auto refused = apps::loadFtb1Profile(newer, kDisc);
	check(!refused && refused.error().find("version 2") != std::string::npos, "of another version, said so");

	// Lines out of order, with a checksum that fits them, are not as they are written.
	auto swapped = apps::saveFtb1Profile({{{1, "a"}, {2, "b"}}}, kDisc);
	const std::size_t first = 8 + 2 + kDisc.size() + 2;
	swapped[first] = std::byte{3};
	swapped.resize(swapped.size() - 4);
	const auto sum = static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(swapped.data()), swapped.size()));
	for (int i = 0; i < 4; ++i) {
		swapped.push_back(static_cast<std::byte>(sum >> (8 * i)));
	}
	check(!apps::loadFtb1Profile(swapped, kDisc), "lines out of order");

	const auto directory = std::filesystem::temp_directory_path() / ("ftb1_profile_test_" + std::to_string(std::hash<std::string>{}(__FILE__)));
	std::filesystem::remove_all(directory);
	const auto file = directory / "inner" / "profile";
	const auto none = apps::readFtb1Profile(file, kDisc);
	check(none && !*none, "no file, no profile");
	check(apps::writeFtb1Profile(file, made(), kDisc).has_value(), "written, its directory made");
	const auto read = apps::readFtb1Profile(file, kDisc);
	check(read && *read && **read == made(), "read from its file");
	apps::Ftb1Profile tooLong;
	tooLong.lines[1] = std::string(apps::Ftb1Profile::kLongestLine + 1, 'z');
	check(!apps::writeFtb1Profile(file, tooLong, kDisc), "a line too long, refused");
	{
		std::ofstream out(file, std::ios::binary | std::ios::trunc);
		out << "SOF1 and then nothing of the kind";
	}
	check(!apps::readFtb1Profile(file, kDisc), "a corrupt file");
	std::filesystem::remove_all(directory);

	if (failures == 0) {
		std::printf("ftb1_profile: all passed\n");
	}
	return failures == 0 ? 0 : 1;
}
