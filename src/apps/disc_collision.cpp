// Parses the collision polygons of every level on a disc and prints, per level and material, how many there are and a
// sum of their corners, for comparing.
#include <cstdio>
#include <map>

#include "formats/collision.h"
#include "formats/zdb.h"

using namespace socom;

int main(int argc, char **argv) {
	if (argc != 2) {
		std::fprintf(stderr, "usage: disc_collision IMAGE\n");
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
			if (entry.typeName() != "ISLE" || entry.dependency) {
				continue;
			}
			const auto data = zdb->load(entry);
			const auto parts = data ? formats::parseParts(*data) : std::unexpected(data.error());
			const auto polygons = parts ? formats::parseCollision(*data, *parts) : std::unexpected(parts.error());
			if (!polygons) {
				std::fprintf(stderr, "%s: %s\n", file.path.c_str(), polygons.error().message.c_str());
				status = 1;
				continue;
			}
			struct Sum {
				std::size_t count = 0, corners = 0;
				double sum = 0;
			};
			std::map<std::uint32_t, Sum> sums;
			for (const formats::CollisionPolygon &polygon : *polygons) {
				Sum &sum = sums[polygon.material];
				++sum.count;
				sum.corners += polygon.corners.size();
				for (const auto &corner : polygon.corners) {
					sum.sum += static_cast<double>(corner[0]) + 2 * static_cast<double>(corner[1]) + 3 * static_cast<double>(corner[2]);
				}
			}
			for (const auto &[material, sum] : sums) {
				std::printf("%s %u %zu %zu %.1f\n", file.path.c_str(), material, sum.count, sum.corners, sum.sum);
			}
		}
	}
	return status;
}
