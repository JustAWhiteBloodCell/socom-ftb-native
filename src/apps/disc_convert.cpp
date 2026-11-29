// Converts every texture record of a disc through the cache and prints what happened.
#include <cstdio>
#include <map>
#include <set>

#include "cache/sha256.h"
#include "convert/texture.h"
#include "formats/parts.h"
#include "formats/zdb.h"

using namespace socom;

int main(int argc, char **argv) {
	if (argc != 2 && argc != 3) {
		std::fprintf(stderr, "usage: disc_convert IMAGE [CACHE_DIRECTORY]\n");
		return 2;
	}
	const auto directory = argc == 3 ? std::optional<std::filesystem::path>(argv[2]) : cache::userCacheDirectory();
	if (!directory) {
		std::fprintf(stderr, "no cache directory: set XDG_CACHE_HOME or HOME\n");
		return 1;
	}
	auto store = cache::Store::open(*directory);
	if (!store) {
		std::fprintf(stderr, "%s\n", store.error().c_str());
		return 1;
	}
	const std::size_t pruned = store->prune({{convert::kTextureConverter}});
	auto image = disc::openDisc(argv[1]);
	auto tree = image ? vfs::IsoTree::open(std::move(*image)) : std::unexpected(image.error());
	if (!tree) {
		std::fprintf(stderr, "%s\n", tree.error().message.c_str());
		return 1;
	}
	std::map<std::string, int> refused;
	std::size_t converted = 0;
	std::vector<std::byte> digests;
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
		for (const auto &entry : zdb->entries()) {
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
					const auto picture = convert::convertTexture(*store, std::span<const std::byte>(*data).subspan(range.offset, range.size));
					if (!picture) {
						++refused[picture.error().message];
						continue;
					}
					++converted;
					const auto digest = cache::sha256(std::as_bytes(std::span(picture->rgba)));
					const auto raw = std::as_bytes(std::span(digest));
					digests.insert(digests.end(), raw.begin(), raw.end());
				}
			}
		}
	}
	std::printf("converted %zu: %zu hits, %zu misses, %zu failed saves, %zu pruned\npixels %s\n", converted, store->hits(),
				store->misses(), store->failedSaves(), pruned, cache::toHex(cache::sha256(digests)).c_str());
	for (const auto &[reason, count] : refused) {
		std::printf("refused %d: %s\n", count, reason.c_str());
	}
	return 0;
}
