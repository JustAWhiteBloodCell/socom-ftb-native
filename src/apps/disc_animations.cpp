// Parses every BONE entry on a disc. Given a file and a mesh's offset, poses that mesh's skeleton by every clip and
// prints the bones, for comparing.
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "convert/pose.h"
#include "formats/zdb.h"

using namespace socom;

int main(int argc, char **argv) {
	if (argc != 2 && argc != 6) {
		std::fprintf(stderr, "usage: disc_animations IMAGE [FILE ENTRY MESH SECONDS]\n");
		return 2;
	}
	auto image = disc::openDisc(argv[1]);
	auto tree = image ? vfs::IsoTree::open(std::move(*image)) : std::unexpected(image.error());
	if (!tree) {
		std::fprintf(stderr, "%s\n", tree.error().message.c_str());
		return 1;
	}
	formats::Skeleton skeleton;
	if (argc == 6) {
		const vfs::Entry *file = tree->find(argv[2]);
		if (file == nullptr) {
			std::fprintf(stderr, "no such file\n");
			return 1;
		}
		formats::FileSource source(*tree, *file);
		const auto zdb = formats::Zdb::open(source);
		const auto index = std::strtoul(argv[3], nullptr, 0);
		const auto data = zdb && index < zdb->entries().size() ? zdb->load(zdb->entries()[index]) : std::unexpected(disc::Error{});
		const auto parts = data ? formats::parseParts(*data) : std::unexpected(data.error());
		const auto found = parts ? formats::findSkeleton(*data, *parts, std::strtoul(argv[4], nullptr, 0)) : std::unexpected(parts.error());
		if (!found || !*found) {
			std::fprintf(stderr, "no skeleton: %s\n", found ? "" : found.error().message.c_str());
			return 1;
		}
		skeleton = **found;
	}
	int status = 0;
	for (const auto &[key, file] : tree->entries()) {
		if (!key.ends_with(".zdb")) {
			continue;
		}
		formats::FileSource source(*tree, file);
		const auto zdb = formats::Zdb::open(source);
		for (const auto &entry : zdb ? zdb->entries() : std::vector<formats::ZdbEntry>{}) {
			if (entry.typeName() != "BONE") {
				continue;
			}
			const auto data = zdb->load(entry);
			const auto clips = data ? formats::parseAnimations(*data) : std::unexpected(data.error());
			if (!clips) {
				std::fprintf(stderr, "%s: %s\n", file.path.c_str(), clips.error().message.c_str());
				status = 1;
				continue;
			}
			for (const formats::Clip &clip : clips->clips) {
				std::printf("%s %08x %zu %g %zu", file.path.c_str(), clip.hash, clip.frames, static_cast<double>(clip.seconds), clip.tracks.size());
				if (argc == 6) {
					for (const convert::Matrix &m : convert::pose(skeleton, &clip, std::strtof(argv[5], nullptr))) {
						for (const std::size_t i : {0u, 1u, 2u, 4u, 5u, 6u, 8u, 9u, 10u, 12u, 13u, 14u}) {
							std::printf(" %.5f", static_cast<double>(m[i]));
						}
					}
				}
				std::printf("\n");
			}
			for (const formats::Blend &blend : clips->blends) {
				std::printf("%s %08x %u", file.path.c_str(), blend.hash, blend.number);
				for (const auto &[clip, lowest, highest] : blend.parts) {
					std::printf(" %08x %g %g", clips->clips[clip].hash, static_cast<double>(lowest), static_cast<double>(highest));
				}
				std::printf("\n");
			}
		}
	}
	return status;
}
