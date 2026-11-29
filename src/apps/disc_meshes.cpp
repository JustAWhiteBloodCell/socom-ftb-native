// Parses every ASST and ISLE entry on a disc and prints, per mesh, a CRC-32 of its vertex positions.
#include <zlib.h>

#include <bit>
#include <cstdio>
#include <map>

#include "formats/mesh.h"
#include "formats/parts.h"
#include "formats/zdb.h"

using namespace socom;

int main(int argc, char **argv) {
	if (argc != 2) {
		std::fprintf(stderr, "usage: disc_meshes IMAGE\n");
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
				for (const formats::ObjectRange &range : part.meshes) {
					const auto object = std::span<const std::byte>(*data).subspan(range.offset, range.size);
					const auto mesh = formats::parseMesh(object);
					if (!mesh) {
						++refused[mesh.error().message];
						continue;
					}
					uLong crc = crc32(0, nullptr, 0);
					std::size_t vertices = 0, draws = 0;
					for (const formats::DrawList &list : mesh->lists) {
						draws += list.draws.size();
						vertices += list.count;
						for (std::size_t i = 0; i < list.count; ++i) {
							const auto raw = std::bit_cast<std::array<Bytef, 12>>(position(object, list, i));
							crc = crc32(crc, raw.data(), 12);
						}
					}
					std::printf("%s %zu %zx %zu %zu %zu %08lx\n", file.path.c_str(), index, range.offset,
								mesh->lists.size(), draws, vertices, crc);
				}
			}
		}
	}
	for (const auto &[reason, count] : refused) {
		std::fprintf(stderr, "refused %d: %s\n", count, reason.c_str());
	}
	return refused.empty() ? 0 : 1;
}
