#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <utility>

#include "overrides/files.h"

namespace socom::overrides {

namespace {

std::unexpected<Error> io(const std::string &what) { return std::unexpected(Error{ErrorCode::Io, what + ": " + std::strerror(errno)}); }

int numberOf(std::intptr_t number) { return static_cast<int>(number); }

Stamp stampOf(const struct stat &info) {
#ifdef __APPLE__
	const timespec &changed = info.st_mtimespec;
#else
	const timespec &changed = info.st_mtim;
#endif
	return {static_cast<std::uint64_t>(info.st_dev), static_cast<std::uint64_t>(info.st_ino), static_cast<std::uint64_t>(info.st_size),
			static_cast<std::int64_t>(changed.tv_sec), static_cast<std::int64_t>(changed.tv_nsec)};
}

}  // namespace

Handle::Handle(Handle &&other) noexcept : number_(std::exchange(other.number_, kNone)), path_(std::move(other.path_)) {}

Handle::~Handle() {
	if (number_ != kNone) {
		::close(numberOf(number_));
	}
}

std::expected<std::optional<Handle>, Error> Handle::root(const std::filesystem::path &path) {
	const int opened = ::open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	if (opened < 0) {
		if (errno == ENOENT) {
			return std::optional<Handle>();
		}
		return io(path.string());
	}
	return std::optional<Handle>(Handle(opened));
}

std::expected<Handle, Error> Handle::below(const std::string &name, const std::string &what) const {
	// Without waiting if the name is that of a pipe.
	const int opened = ::openat(numberOf(number_), name.c_str(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
	if (opened < 0) {
		if (errno == ELOOP) {
			return std::unexpected(Error{ErrorCode::Unsupported, what + ": a link"});
		}
		return io(what);
	}
	return Handle(opened);
}

std::expected<Handle::Info, Error> Handle::info(const std::string &what) const {
	struct stat found{};
	if (::fstat(numberOf(number_), &found) != 0) {
		return io(what);
	}
	return Info{S_ISDIR(found.st_mode) ? Kind::Directory : S_ISREG(found.st_mode) ? Kind::File : Kind::Other, stampOf(found)};
}

std::expected<std::vector<std::string>, Error> Handle::names(std::size_t most, const std::string &what) const {
	// A directory stream keeps its own descriptor, and closes it.
	const int own = ::openat(numberOf(number_), ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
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
		return std::unexpected(Error{ErrorCode::Unsupported, what + ": too many files"});
	}
	if (problem != 0) {
		errno = problem;
		return io(what);
	}
	std::ranges::sort(out);
	return out;
}

std::expected<void, Error> Handle::read(std::uint64_t offset, std::span<std::byte> out, const std::string &what) const {
	while (!out.empty()) {
		const ssize_t got = ::pread(numberOf(number_), out.data(), out.size(), static_cast<off_t>(offset));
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

}  // namespace socom::overrides
