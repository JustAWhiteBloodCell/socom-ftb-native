#include "disc/file.h"

namespace socom::disc {

std::expected<File, Error> File::open(const std::filesystem::path &path) {
	std::error_code ec;
	if (!std::filesystem::is_regular_file(path, ec)) {
		return std::unexpected(Error{ErrorCode::Io, "not a readable file: " + path.string()});
	}
	const std::uintmax_t size = std::filesystem::file_size(path, ec);
	if (ec) {
		return std::unexpected(Error{ErrorCode::Io, ec.message()});
	}
	File file;
	file.size_ = size;
	file.stream_.open(path, std::ios::binary);
	if (!file.stream_) {
		return std::unexpected(Error{ErrorCode::Io, "cannot open " + path.string()});
	}
	return file;
}

std::expected<void, Error> File::read(std::uint64_t offset, std::span<std::byte> out) {
	if (offset > size_ || out.size() > size_ - offset) {
		return std::unexpected(Error{ErrorCode::Corrupt, "read past the end of the file"});
	}
	// A failed earlier read leaves the stream unusable until cleared.
	stream_.clear();
	stream_.seekg(static_cast<std::streamoff>(offset));
	stream_.read(reinterpret_cast<char *>(out.data()), static_cast<std::streamsize>(out.size()));
	if (!stream_) {
		return std::unexpected(Error{ErrorCode::Io, "read failed"});
	}
	return {};
}

}  // namespace socom::disc
