// Opens every ZDB and ZAR on a disc and prints a CRC-32 of each entry's data.
#include <zlib.h>

#include <cstdio>

#include "formats/zar.h"
#include "formats/zdb.h"

using namespace socom;

namespace {

int fail(const std::string &path, const disc::Error &error) {
	std::fprintf(stderr, "%s: %s\n", path.c_str(), error.message.c_str());
	return 1;
}

int zdb(const std::string &path, formats::Source &source) {
	const auto file = formats::Zdb::open(source);
	if (!file) {
		return fail(path, file.error());
	}
	for (const auto &entry : file->entries()) {
		if (entry.dependency) {
			std::printf("zdb %s DEP_ %s\n", path.c_str(), entry.name.c_str());
			continue;
		}
		const auto data = file->load(entry);
		if (!data) {
			return fail(path, data.error());
		}
		std::printf("zdb %s %s %08x %u %s\n", path.c_str(), std::string(entry.typeName()).c_str(), entry.crc,
					entry.size, entry.name.c_str());
	}
	return 0;
}

int zar(const std::string &path, formats::Source &source) {
	const auto file = formats::Zar::open(source);
	if (!file) {
		return fail(path, file.error());
	}
	std::vector<std::byte> data;
	for (const auto &entry : file->entries()) {
		data.resize(entry.size);
		if (auto done = source.read(entry.offset, data); !done) {
			return fail(path, done.error());
		}
		std::printf("zar %s %08lx %u %s\n", path.c_str(),
					crc32_z(0, reinterpret_cast<const Bytef *>(data.data()), data.size()), entry.size,
					entry.name.c_str());
	}
	return 0;
}

}  // namespace

int main(int argc, char **argv) {
	if (argc != 2) {
		std::fprintf(stderr, "usage: disc_containers IMAGE\n");
		return 2;
	}
	auto image = disc::openDisc(argv[1]);
	if (!image) {
		return fail(argv[1], image.error());
	}
	auto tree = vfs::IsoTree::open(std::move(*image));
	if (!tree) {
		return fail(argv[1], tree.error());
	}
	int failures = 0;
	for (const auto &[key, entry] : tree->entries()) {
		formats::FileSource source(*tree, entry);
		if (key.ends_with(".zdb")) {
			failures += zdb(entry.path, source);
		} else if (key.ends_with(".zar")) {
			failures += zar(entry.path, source);
		}
	}
	return failures == 0 ? 0 : 1;
}
