// Parses every texture record on a disc and prints its properties, a CRC-32 of its stored bytes
// and one of its decoded pixels (0 if they cannot be decoded).
#include <zlib.h>

#include <cstdio>
#include <map>

#include "formats/parts.h"
#include "formats/pixels.h"
#include "formats/texture.h"
#include "formats/zdb.h"

using namespace socom;

int main(int argc, char **argv) {
	if (argc != 2) {
		std::fprintf(stderr, "usage: disc_textures IMAGE\n");
		return 2;
	}
	auto image = disc::openDisc(argv[1]);
	auto tree = image ? vfs::IsoTree::open(std::move(*image)) : std::unexpected(image.error());
	if (!tree) {
		std::fprintf(stderr, "%s\n", tree.error().message.c_str());
		return 1;
	}
	std::map<std::string, int> refused;
	for (const auto &[key, file] : tree->entries()) {
		if (!key.ends_with(".zdb")) {
			continue;
		}
		formats::FileSource source(*tree, file);
		const auto zdb = formats::Zdb::open(source);
		if (!zdb) {
			++refused[zdb.error().message];
			continue;
		}
		for (std::size_t index = 0; index < zdb->entries().size(); ++index) {
			const auto &entry = zdb->entries()[index];
			if (entry.typeName() != "ASST" && entry.typeName() != "ISLE") {
				continue;
			}
			const auto data = zdb->load(entry);
			const auto parts = data ? formats::parseParts(*data) : std::unexpected(data.error());
			if (!parts) {
				++refused[parts.error().message];
				continue;
			}
			for (const formats::Part &part : *parts) {
				for (const formats::ObjectRange &range : part.textures) {
					const auto record = std::span<const std::byte>(*data).subspan(range.offset, range.size);
					const auto texture = formats::parseTexture(record);
					if (!texture) {
						++refused[texture.error().message];
						continue;
					}
					const uLong crc = crc32_z(0, reinterpret_cast<const Bytef *>(record.data() + texture->image),
											  texture->imageBytes + texture->paletteBytes);
					const auto pixels = formats::decodePixels(*texture, record);
					const uLong decoded = pixels ? crc32_z(0, pixels->data(), pixels->size()) : 0;
					std::printf("%s %zu %zx %08x %d %u %u %zu %zu %zx %zu %d %08lx %08lx\n", file.path.c_str(), index, range.offset,
								texture->hash, static_cast<int>(texture->format), texture->width, texture->height,
								texture->rowBytes, texture->imageBytes, texture->palette, texture->paletteBytes,
								static_cast<int>(texture->paletteFormat), crc, decoded);
				}
			}
		}
	}
	for (const auto &[reason, count] : refused) {
		std::fprintf(stderr, "refused %d: %s\n", count, reason.c_str());
	}
	return refused.empty() ? 0 : 1;
}
