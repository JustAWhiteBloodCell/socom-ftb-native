// Lists the overrides of a disc and what became of them.
#include <cstdio>
#include <cstring>

#include "overrides/overlay.h"
#include "vfs/iso9660.h"

using namespace socom;

namespace {

const char *nameOf(overrides::Row::What what) {
	using What = overrides::Row::What;
	switch (what) {
		case What::Replaced: return "replaced";
		case What::Added: return "added, seen by searches of the whole disc";
		case What::Shadowed: return "shadowed by a later set";
		case What::Unused: return "unused, always the disc's";
		case What::Refused: return "refused";
		case What::Off: return "off";
	}
	return "";
}

int fail(const std::string &message) {
	std::fprintf(stderr, "%s\n", message.c_str());
	return 1;
}

}  // namespace

int main(int argc, char **argv) {
	if (argc != 2 && !(argc == 4 && std::strcmp(argv[2], "--overrides") == 0)) {
		std::fprintf(stderr, "usage: disc_overrides IMAGE [--overrides DIR]\n");
		return 2;
	}
	auto image = disc::openDisc(argv[1]);
	auto tree = image ? vfs::IsoTree::open(std::move(*image)) : std::unexpected(image.error());
	if (!tree) {
		return fail(tree.error().message);
	}
	const auto id = vfs::discId(*tree);
	if (!id) {
		return fail(id.error().message);
	}
	const auto directory = argc == 4 ? std::optional<std::filesystem::path>(argv[3]) : overrides::userDirectory();
	if (!directory) {
		return fail("no folder for overrides: set XDG_DATA_HOME or HOME, or give one with --overrides");
	}
	auto folder = overrides::readFolder(*directory / *id);
	if (!folder) {
		return fail(folder.error().message);
	}
	const auto overlay = overrides::Overlay::over(std::make_unique<vfs::IsoTree>(std::move(*tree)), std::move(*folder));
	std::printf("overrides for %s in %s, fingerprint %s\n", id->c_str(), (*directory / *id).c_str(), cache::toHex(overlay.fingerprint()).c_str());
	bool refused = false;
	for (const overrides::Row &row : overlay.rows()) {
		refused = refused || row.what == overrides::Row::What::Refused;
		std::printf("  %s  %s  %s%s%s\n", row.set.c_str(), row.path.c_str(), nameOf(row.what), row.why.empty() ? "" : ": ", row.why.c_str());
	}
	return refused ? 1 : 0;
}
