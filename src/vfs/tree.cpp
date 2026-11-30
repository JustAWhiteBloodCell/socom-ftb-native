#include "vfs/tree.h"

#include <algorithm>
#include <vector>

namespace socom::vfs {

std::string keyOf(std::string_view path) {
	path.remove_prefix(std::min(path.find_first_not_of('/'), path.size()));
	std::string out(path);
	for (char &c : out) {
		if (c >= 'A' && c <= 'Z') {
			c = static_cast<char>(c - 'A' + 'a');
		}
	}
	return out;
}

const Entry *Tree::find(std::string_view path) const {
	const auto it = entries().find(keyOf(path));
	return it == entries().end() ? nullptr : &it->second;
}

std::expected<std::string, Error> discId(Tree &tree) {
	constexpr std::uint64_t kMost = 32;
	const Entry *file = tree.find("UMD_DATA.BIN");
	if (file == nullptr || file->directory) {
		return std::unexpected(Error{ErrorCode::Unsupported, "no UMD_DATA.BIN, so no disc ID"});
	}
	std::vector<std::byte> bytes(static_cast<std::size_t>(std::min(file->size, kMost)));
	if (auto done = tree.read(*file, 0, bytes); !done) {
		return std::unexpected(done.error());
	}
	std::string id;
	for (const std::byte b : bytes) {
		const char c = static_cast<char>(b);
		if (c == '|') {
			return id;
		}
		if (c <= ' ' || c > '~') {
			break;
		}
		id.push_back(c);
	}
	return std::unexpected(Error{ErrorCode::Corrupt, "UMD_DATA.BIN has no disc ID"});
}

}  // namespace socom::vfs
