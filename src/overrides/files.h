#pragma once

#include "overrides/folder.h"

namespace socom::overrides {

// A directory or file that is open. Where systems differ: files_posix.cpp and files_windows.cpp.
class Handle {
public:
	enum class Kind { File, Directory, Link, Other };
	struct Info {
		Kind kind = Kind::Other;
		Stamp stamp;
	};

	Handle(Handle &&other) noexcept;
	Handle &operator=(Handle &&) = delete;
	~Handle();

	// A directory, if there is one. It may be a link.
	[[nodiscard]] static std::expected<std::optional<Handle>, Error> root(const std::filesystem::path &path);
	// What has a name in this directory, never through a link. This one has to stay open meanwhile, so that its name stays its own.
	// Where a link cannot be opened, Unsupported is the error, and elsewhere its kind.
	[[nodiscard]] std::expected<Handle, Error> below(const std::string &name, const std::string &what) const;

	[[nodiscard]] std::expected<Info, Error> info(const std::string &what) const;
	// Of a directory, by bytes, at most so many.
	[[nodiscard]] std::expected<std::vector<std::string>, Error> names(std::size_t most, const std::string &what) const;
	// Fills out completely from a file, or fails.
	[[nodiscard]] std::expected<void, Error> read(std::uint64_t offset, std::span<std::byte> out, const std::string &what) const;

private:
	static constexpr std::intptr_t kNone = -1;
	explicit Handle(std::intptr_t number) : number_(number) {}
	std::intptr_t number_ = kNone;
	std::wstring path_;  // on Windows, which opens by whole paths
};

}  // namespace socom::overrides
