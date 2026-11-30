#include "overrides/open.h"

#include <set>

#include "vfs/iso9660.h"

namespace socom::overrides {

namespace {

// Names of sets are short enough for a saved state, which bounds its texts.
constexpr std::size_t kMostNames = 200;

const char *nameOf(Row::What what) {
	using What = Row::What;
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

std::optional<std::filesystem::path> usualDirectory() {
#ifdef _WIN32
	return std::nullopt;
#else
	return userDirectory();
#endif
}

}  // namespace

bool take(Choice &choice, int argc, char **argv, int &i) {
	const std::string arg = argv[i];
	if (arg == "--overrides" && i + 1 < argc) {
		choice.directory = argv[++i];
		choice.off = false;
	} else if (arg == "--no-overrides") {
		choice.off = true;
	} else if (arg == "--strict-overrides") {
		choice.strict = true;
	} else {
		return false;
	}
	return true;
}

std::vector<std::string> arguments(const Choice &choice) {
	std::vector<std::string> out;
	if (choice.off) {
		out.push_back("--no-overrides");
	} else if (choice.directory) {
		out.insert(out.end(), {"--overrides", choice.directory->string()});
	}
	if (choice.strict) {
		out.push_back("--strict-overrides");
	}
	return out;
}

std::expected<Opened, Error> open(const std::string &image, const Choice &choice) {
	auto file = disc::openDisc(image);
	auto tree = file ? vfs::IsoTree::open(std::move(*file)) : std::unexpected(file.error());
	if (!tree) {
		return std::unexpected(tree.error());
	}
	return open(std::make_unique<vfs::IsoTree>(std::move(*tree)), choice, usualDirectory());
}

std::expected<Opened, Error> open(std::unique_ptr<vfs::Tree> disc, const Choice &choice, const std::optional<std::filesystem::path> &usual) {
	Opened out;
	auto id = vfs::discId(*disc);
	if (!id) {
		return std::unexpected(id.error());
	}
	out.disc = std::move(*id);
	const auto &directory = choice.directory ? choice.directory : usual;
	if (choice.off || !directory) {
		out.tree = std::move(disc);
		return out;
	}
#ifdef _WIN32
	return std::unexpected(Error{ErrorCode::Unsupported, "overrides are not read on Windows yet"});
#else
	// The usual one need not be there. One that is asked for is there, or it is misspelled.
	std::error_code ignored;
	if (choice.directory && !std::filesystem::is_directory(*directory, ignored)) {
		return std::unexpected(Error{ErrorCode::OutOfRange, directory->string() + ": no such directory"});
	}
	out.folder = *directory / out.disc;
	auto folder = readFolder(out.folder);
	if (!folder) {
		return std::unexpected(folder.error());
	}
	auto overlay = std::make_unique<Overlay>(Overlay::over(std::move(disc), std::move(*folder)));
	out.rows = overlay->rows();
	out.fingerprint = overlay->fingerprint();
	out.tree = std::move(overlay);
	for (const Row &row : out.rows) {
		if (choice.strict && row.what == Row::What::Refused) {
			return std::unexpected(Error{ErrorCode::Unsupported, "override set " + row.set + " is refused: " + row.why});
		}
	}
	return out;
#endif
}

std::vector<std::string> describe(const Opened &opened) {
	std::vector<std::string> out;
	if (opened.rows.empty()) {
		return out;
	}
	out.push_back("overrides for " + opened.disc + " in " + opened.folder.string() + ", fingerprint " + cache::toHex(opened.fingerprint));
	for (const Row &row : opened.rows) {
		out.push_back("  " + row.set + "  " + row.path + "  " + nameOf(row.what) + (row.why.empty() ? "" : ": " + row.why));
	}
	return out;
}

std::string setsOf(const Opened &opened) {
	std::set<std::string> sets;
	for (const Row &row : opened.rows) {
		if (row.what == Row::What::Replaced || row.what == Row::What::Added) {
			sets.insert(row.set);
		}
	}
	std::string out;
	for (const std::string &set : sets) {
		out += (out.empty() ? "" : ", ") + set;
	}
	return out.size() <= kMostNames ? out : std::to_string(sets.size()) + " sets of overrides";
}

}  // namespace socom::overrides
