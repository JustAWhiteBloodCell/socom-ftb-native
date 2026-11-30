#include "overrides/folder.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <set>
#include <utility>

namespace socom::overrides {

namespace {

namespace fs = std::filesystem;

class Descriptor {
public:
	explicit Descriptor(int number) : number_(number) {}
	Descriptor(Descriptor &&other) noexcept : number_(std::exchange(other.number_, -1)) {}
	Descriptor &operator=(Descriptor &&other) noexcept {
		std::swap(number_, other.number_);
		return *this;
	}
	~Descriptor() {
		if (number_ >= 0) {
			::close(number_);
		}
	}
	int number() const { return number_; }
	bool good() const { return number_ >= 0; }

private:
	int number_;
};

std::unexpected<Error> io(const std::string &what) { return std::unexpected(Error{ErrorCode::Io, what + ": " + std::strerror(errno)}); }
std::unexpected<Error> refuse(const std::string &what) { return std::unexpected(Error{ErrorCode::Unsupported, what}); }

// Never through a link, and without waiting if the name is that of a pipe.
Descriptor openBelow(int directory, const std::string &name, int flags) {
	return Descriptor(::openat(directory, name.c_str(), flags | O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
}

Stamp stampOf(const struct stat &info) {
#ifdef __APPLE__
	const timespec &changed = info.st_mtimespec;
#else
	const timespec &changed = info.st_mtim;
#endif
	return {static_cast<std::uint64_t>(info.st_dev), static_cast<std::uint64_t>(info.st_ino), static_cast<std::uint64_t>(info.st_size),
			static_cast<std::int64_t>(changed.tv_sec), static_cast<std::int64_t>(changed.tv_nsec)};
}

std::expected<void, Error> readAll(int file, std::uint64_t offset, std::span<std::byte> out, const std::string &what) {
	while (!out.empty()) {
		const ssize_t got = ::pread(file, out.data(), out.size(), static_cast<off_t>(offset));
		if (got < 0 && errno == EINTR) {
			continue;
		}
		if (got <= 0) {
			return got < 0 ? io(what) : std::unexpected(Error{ErrorCode::Io, what + ": shorter than it was"});
		}
		out = out.subspan(static_cast<std::size_t>(got));
		offset += static_cast<std::uint64_t>(got);
	}
	return {};
}

// Names in a directory by bytes, without those that are no overrides.
std::expected<std::vector<std::string>, Error> namesIn(int directory, std::size_t most, const std::string &what) {
	// A directory stream keeps its own descriptor, and closes it.
	const int own = ::openat(directory, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	DIR *stream = own < 0 ? nullptr : ::fdopendir(own);
	if (stream == nullptr) {
		const auto error = io(what);
		if (own >= 0) {
			::close(own);
		}
		return error;
	}
	std::vector<std::string> out;
	errno = 0;
	bool tooMany = false;
	while (const dirent *entry = ::readdir(stream)) {
		const std::string name = entry->d_name;
		if (name != "." && name != "..") {
			out.push_back(name);
		}
		tooMany = out.size() > most;
		if (tooMany) {
			break;
		}
		errno = 0;
	}
	const int problem = errno;
	::closedir(stream);
	if (tooMany) {
		return refuse(what + ": too many files");
	}
	if (problem != 0) {
		errno = problem;
		return io(what);
	}
	std::ranges::sort(out);
	return out;
}

bool skipped(const std::string &name) { return name.starts_with('_') || name.starts_with('.'); }

// What a name on a disc can be.
bool validName(const std::string &name) {
	return std::ranges::all_of(name, [](char c) { return c >= 0x20 && c <= 0x7E && c != '\\' && c != '/'; });
}

class Walker {
public:
	Walker(const Limits &limits, Set &set) : limits_(limits), set_(set) {}

	std::expected<void, Error> directory(int at, const std::string &path, int depth) {
		if (depth > limits_.depth) {
			return refuse(path + ": directories too deep");
		}
		const auto names = namesIn(at, limits_.files, path.empty() ? set_.name : path);
		if (!names) {
			return std::unexpected(names.error());
		}
		std::set<std::string> keys;
		for (const std::string &name : *names) {
			if (skipped(name)) {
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
	std::expected<void, Error> one(int at, const std::string &name, const std::string &path, int depth) {
		const Descriptor opened = openBelow(at, name, 0);
		if (!opened.good()) {
			return errno == ELOOP ? refuse(path + ": a link") : io(path);
		}
		struct stat info{};
		if (::fstat(opened.number(), &info) != 0) {
			return io(path);
		}
		if (S_ISDIR(info.st_mode)) {
			return directory(opened.number(), path, depth + 1);
		}
		if (!S_ISREG(info.st_mode)) {
			return refuse(path + ": neither a file nor a directory");
		}
		const Stamp stamp = stampOf(info);
		if (stamp.size > limits_.fileBytes) {
			return refuse(path + ": too large");
		}
		if (stamp.size > limits_.allBytes - bytes_) {
			return refuse("too large in all");
		}
		bytes_ += stamp.size;
		std::vector<std::byte> data(static_cast<std::size_t>(stamp.size));
		if (auto done = readAll(opened.number(), 0, data, path); !done) {
			return done;
		}
		// What was hashed has to be what the stamp is of.
		if (::fstat(opened.number(), &info) != 0 || stampOf(info) != stamp) {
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
	const Descriptor folder(::open(root.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
	if (!folder.good()) {
		if (errno == ENOENT) {
			return out;
		}
		return io(root.string());
	}
	const auto names = namesIn(folder.number(), limits.files, root.string());
	if (!names) {
		return std::unexpected(names.error());
	}
	for (const std::string &name : *names) {
		Set set{name, {}, skipped(name), {}};
		if (!set.off) {
			const Descriptor opened = openBelow(folder.number(), name, O_DIRECTORY);
			if (!opened.good()) {
				set.refused = errno == ELOOP || errno == ENOTDIR ? "a set is a directory, and not a link" : std::strerror(errno);
			} else if (auto done = Walker(limits, set).directory(opened.number(), "", 1); !done) {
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
	Descriptor at(::open(root.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
	std::string_view rest = what;
	while (at.good()) {
		const std::size_t slash = rest.find('/');
		const bool last = slash == std::string_view::npos;
		at = openBelow(at.number(), std::string(rest.substr(0, slash)), last ? 0 : O_DIRECTORY);
		if (last) {
			break;
		}
		rest.remove_prefix(slash + 1);
	}
	struct stat info{};
	if (!at.good() || ::fstat(at.number(), &info) != 0) {
		return io(what);
	}
	if (!S_ISREG(info.st_mode) || stampOf(info) != item.stamp) {
		return std::unexpected(Error{ErrorCode::Io, what + ": changed since the start, start again"});
	}
	return readAll(at.number(), offset, out, what);
}

std::optional<fs::path> userDirectory() {
	for (const auto &[variable, below] : {std::pair{"XDG_DATA_HOME", ""}, std::pair{"HOME", ".local/share"}}) {
		const char *value = std::getenv(variable);
		if (value != nullptr && fs::path(value).is_absolute()) {
			return fs::path(value) / below / "socom-me" / "overrides";
		}
	}
	return std::nullopt;
}

}  // namespace socom::overrides
