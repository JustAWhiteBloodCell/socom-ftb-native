// Parses every ANMS entry on a disc and prints what each kind plays for each action, for comparing.
#include <cstdio>

#include "formats/animset.h"
#include "formats/zdb.h"

using namespace socom;

int main(int argc, char **argv) {
	if (argc != 2) {
		std::fprintf(stderr, "usage: disc_animsets IMAGE\n");
		return 2;
	}
	auto image = disc::openDisc(argv[1]);
	auto tree = image ? vfs::IsoTree::open(std::move(*image)) : std::unexpected(image.error());
	if (!tree) {
		std::fprintf(stderr, "%s\n", tree.error().message.c_str());
		return 1;
	}
	int status = 0;
	for (const auto &[key, file] : tree->entries()) {
		if (!key.ends_with(".zdb")) {
			continue;
		}
		formats::FileSource source(*tree, file);
		const auto zdb = formats::Zdb::open(source);
		for (const auto &entry : zdb ? zdb->entries() : std::vector<formats::ZdbEntry>{}) {
			if (entry.typeName() != "ANMS") {
				continue;
			}
			const auto data = zdb->load(entry);
			const auto set = data ? formats::parseAnimationSet(*data) : std::unexpected(data.error());
			if (!set) {
				std::fprintf(stderr, "%s: %s\n", file.path.c_str(), set.error().message.c_str());
				status = 1;
				continue;
			}
			for (const auto &[action, number] : set->actions) {
				for (std::uint32_t kind = 0; kind < set->kinds.size(); ++kind) {
					const formats::AnimationSet::Record *record = set->find(kind, action);
					if (record == nullptr) {
						continue;
					}
					std::printf("%u %08x clip %u\n", kind, action, record->clip);
					for (const auto &[style, styleNumber] : set->styles) {
						for (const auto &[clip, weight] : set->choices(*record, style)) {
							std::printf("%u %08x %08x %u %.4f\n", kind, action, style, clip, static_cast<double>(weight));
						}
					}
				}
			}
		}
	}
	return status;
}
