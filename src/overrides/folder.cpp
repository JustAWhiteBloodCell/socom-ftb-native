#include "overrides/folder.h"

#include <algorithm>
#include <set>
#include <utility>

#include "overrides/files.h"
#include "user/directories.h"

namespace socom::overrides {

namespace {

namespace fs = std::filesystem;

std::unexpected<Error> refuse(const std::string &what) { return std::unexpected(Error{ErrorCode::Unsupported, what}); }

bool skipped(const std::string &name) { return name.starts_with('_') || name.starts_with('.'); }

// What a name on a disc can be.
bool validName(const std::string &name) {
	return std::ranges::all_of(name, [](char c) { return c >= 0x20 && c <= 0x7E && c != '\\' && c != '/'; });
}

class Walker {
public:
	Walker(const Limits &limits, Set &set) : limits_(limits), set_(set) {}

	std::expected<void, Error> directory(const Handle &at, const std::string &path, int depth) {
		if (depth > limits_.depth) {
			return refuse(path + ": directories too deep");
		}
		const auto names = at.names(limits_.files, path.empty() ? set_.name : path);
		if (!names) {
			return std::unexpected(names.error());
		}
		std::set<std::string> keys;
		for (const std::string &name : *names) {
			// Below the top of a set, a list of what is removed from an archive.
			if (skipped(name) && !(!path.empty() && vfs::keyOf(name) == "_archive.txt")) {
				continue;
			}
			const std::string below = path.empty() ? name : path + "/" + name;
			if (++count_ > limits_.files) {
				return refuse("too many files");
			}
			if (!validName(name)) {
				return refuse("a name with characters that no disc has, in " + (path.empty() ? set_.name : path));
			}
			if (!keys.insert(vfs::keyOf(name)).second) {
				return refuse(below + ": the same name twice, as case does not count");
			}
			if (auto done = one(at, name, below, depth); !done) {
				return done;
			}
		}
		return {};
	}

private:
	std::expected<void, Error> one(const Handle &at, const std::string &name, const std::string &path, int depth) {
		const auto opened = at.below(name, path);
		const auto info = opened ? opened->info(path) : std::unexpected(opened.error());
		if (!info) {
			return std::unexpected(info.error());
		}
		switch (info->kind) {
		case Handle::Kind::Directory: return directory(*opened, path, depth + 1);
		case Handle::Kind::Link: return refuse(path + ": a link");
		case Handle::Kind::Other: return refuse(path + ": neither a file nor a directory");
		case Handle::Kind::File: break;
		}
		const Stamp stamp = info->stamp;
		if (stamp.size > limits_.fileBytes) {
			return refuse(path + ": too large");
		}
		if (stamp.size > limits_.allBytes - bytes_) {
			return refuse("too large in all");
		}
		bytes_ += stamp.size;
		std::vector<std::byte> data(static_cast<std::size_t>(stamp.size));
		if (auto done = opened->read(0, data, path); !done) {
			return done;
		}
		// What was hashed has to be what the stamp is of.
		const auto after = opened->info(path);
		if (!after || after->stamp != stamp) {
			return refuse(path + ": changed while it was read");
		}
		set_.items.push_back({path, stamp, cache::sha256(data)});
		return {};
	}

	const Limits &limits_;
	Set &set_;
	std::size_t count_ = 0;
	std::uint64_t bytes_ = 0;
};

}  // namespace

std::expected<Folder, Error> readFolder(const fs::path &root, const Limits &limits) {
	Folder out{root, {}};
	const auto folder = Handle::root(root);
	if (!folder) {
		return std::unexpected(folder.error());
	}
	if (!*folder) {
		return out;
	}
	const auto names = (*folder)->names(limits.files, root.string());
	if (!names) {
		return std::unexpected(names.error());
	}
	for (const std::string &name : *names) {
		Set set{name, {}, skipped(name), {}};
		if (!set.off) {
			const auto opened = (*folder)->below(name, name);
			const auto info = opened ? opened->info(name) : std::unexpected(opened.error());
			if (!info && info.error().code != ErrorCode::Unsupported) {
				set.refused = info.error().message;
			} else if (!info || info->kind != Handle::Kind::Directory) {
				set.refused = "a set is a directory, and not a link";
			} else if (auto done = Walker(limits, set).directory(*opened, "", 1); !done) {
				set.refused = done.error().message;
				set.items.clear();
			}
		}
		out.sets.push_back(std::move(set));
	}
	return out;
}

std::expected<void, Error> readItem(const fs::path &root, const std::string &set, const Item &item, std::uint64_t offset, std::span<std::byte> out) {
	const std::string what = set + "/" + item.path;
	if (offset > item.stamp.size || out.size() > item.stamp.size - offset) {
		return std::unexpected(Error{ErrorCode::OutOfRange, "read past the end of " + what});
	}
	auto opened = Handle::root(root);
	if (!opened) {
		return std::unexpected(opened.error());
	}
	if (!*opened) {
		return std::unexpected(Error{ErrorCode::Io, root.string() + ": no such directory"});
	}
	// All of the way stays open.
	std::vector<Handle> way;
	way.push_back(std::move(**opened));
	for (std::string_view rest = what;;) {
		const std::size_t slash = rest.find('/');
		auto next = way.back().below(std::string(rest.substr(0, slash)), what);
		const auto info = next ? next->info(what) : std::unexpected(next.error());
		if (!info) {
			return std::unexpected(info.error());
		}
		const bool last = slash == std::string_view::npos;
		if (info->kind != (last ? Handle::Kind::File : Handle::Kind::Directory) || (last && info->stamp != item.stamp)) {
			return std::unexpected(Error{ErrorCode::Io, what + ": changed since the start, start again"});
		}
		way.push_back(std::move(*next));
		if (last) {
			return way.back().read(offset, out, what);
		}
		rest.remove_prefix(slash + 1);
	}
}

std::optional<fs::path> userDirectory() {
	const auto data = user::dataDirectory();
	return data ? std::optional(*data / "overrides") : std::nullopt;
}

}  // namespace socom::overrides
