// Lists a disc's files with a CRC-32 of each, or writes one file to standard output.
#include <zlib.h>

#include <algorithm>
#include <cstdio>
#include <vector>

#include "vfs/iso9660.h"

using namespace socom;

int main(int argc, char **argv) {
	if (argc != 2 && argc != 3) {
		std::fprintf(stderr, "usage: disc_files IMAGE [FILE]\n");
		return 2;
	}
	auto image = disc::openDisc(argv[1]);
	if (!image) {
		std::fprintf(stderr, "%s\n", image.error().message.c_str());
		return 1;
	}
	auto tree = vfs::IsoTree::open(std::move(*image));
	if (!tree) {
		std::fprintf(stderr, "%s\n", tree.error().message.c_str());
		return 1;
	}
	const vfs::Entry *wanted = argc == 3 ? tree->find(argv[2]) : nullptr;
	if (argc == 3 && wanted == nullptr) {
		std::fprintf(stderr, "no such file\n");
		return 1;
	}
	std::vector<std::byte> buffer;
	for (const auto &[key, entry] : tree->entries()) {
		if ((wanted != nullptr && wanted != &entry) || entry.directory) {
			continue;
		}
		uLong crc = crc32(0, nullptr, 0);
		for (std::uint64_t at = 0; at < entry.size; at += buffer.size()) {
			buffer.resize(static_cast<std::size_t>(std::min<std::uint64_t>(1u << 20, entry.size - at)));
			if (auto done = tree->read(entry, at, buffer); !done) {
				std::fprintf(stderr, "%s: %s\n", entry.path.c_str(), done.error().message.c_str());
				return 1;
			}
			crc = crc32(crc, reinterpret_cast<const Bytef *>(buffer.data()), static_cast<uInt>(buffer.size()));
			if (wanted != nullptr && std::fwrite(buffer.data(), 1, buffer.size(), stdout) != buffer.size()) {
				return 1;
			}
		}
		if (wanted == nullptr) {
			std::printf("%08lx %10llu %s\n", crc, static_cast<unsigned long long>(entry.size), entry.path.c_str());
		}
	}
	return 0;
}
