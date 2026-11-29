#include "vfs/iso9660.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <set>
#include <vector>

namespace socom::vfs {

namespace {

constexpr std::uint64_t kSector = disc::kSectorSize;
constexpr std::uint64_t kFirstDescriptor = 16;
constexpr std::uint64_t kMaxDescriptors = 32;
constexpr std::size_t kRootRecord = 156;
// A record's fixed part. The name follows it.
constexpr std::size_t kRecordName = 33;
constexpr unsigned kFlagDirectory = 0x02;
constexpr unsigned kFlagMultiExtent = 0x80;
// Far beyond a real disc. They bound the work a hostile one can ask for.
constexpr std::size_t kMaxEntries = 1u << 18;
constexpr std::uint64_t kMaxDirectoryBytes = 1u << 24;
constexpr int kMaxDepth = 32;

using Bytes = std::span<const std::byte>;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "ISO9660: " + what}; }

std::uint32_t readLe32(Bytes bytes, std::size_t at) {
	std::uint32_t value = 0;
	for (std::size_t i = 0; i < 4; ++i) {
		value |= std::to_integer<std::uint32_t>(bytes[at + i]) << (8 * i);
	}
	return value;
}

unsigned byteAt(Bytes bytes, std::size_t at) { return std::to_integer<unsigned>(bytes[at]); }

std::string lower(std::string_view text) {
	std::string out(text);
	for (char &c : out) {
		if (c >= 'A' && c <= 'Z') {
			c = static_cast<char>(c - 'A' + 'a');
		}
	}
	return out;
}

// Names become paths, so nothing that could mean something else in one is accepted.
bool validName(std::string_view name) {
	return !name.empty() && name != "." && name != ".." && std::ranges::all_of(name, [](char c) {
		return static_cast<unsigned char>(c) >= 0x20 && c != 0x7F && c != '/' && c != '\\';
	});
}

struct Extent {
	std::uint64_t offset;
	std::uint64_t size;
};

class Walker {
public:
	Walker(disc::Disc &disc, std::map<std::string, Entry, std::less<>> &entries) : disc_(disc), entries_(entries) {}

	std::expected<void, Error> directory(const Extent &extent, const std::string &path, int depth) {
		if (depth > kMaxDepth) {
			return std::unexpected(corrupt("directories too deep"));
		}
		if (!visited_.insert(extent.offset).second) {
			return std::unexpected(corrupt("directory reached twice"));
		}
		if (extent.size == 0 || extent.size % kSector != 0) {
			return std::unexpected(corrupt("directory size"));
		}
		if (extent.size > kMaxDirectoryBytes - directoryBytes_) {
			return std::unexpected(corrupt("directories too large"));
		}
		directoryBytes_ += extent.size;
		std::vector<std::byte> data(static_cast<std::size_t>(extent.size));
		if (auto done = disc_.read(extent.offset, data); !done) {
			return done;
		}
		// Records never cross a sector.
		for (std::size_t at = 0; at < data.size(); at += kSector) {
			if (auto done = sector(Bytes(data).subspan(at, kSector), path, depth); !done) {
				return done;
			}
		}
		return {};
	}

	std::expected<Extent, Error> extentOf(Bytes record) const {
		const Extent extent{readLe32(record, 2) * kSector, readLe32(record, 10)};
		// Empty files can carry any position.
		if (extent.size != 0 && (extent.offset > disc_.size() || extent.size > disc_.size() - extent.offset)) {
			return std::unexpected(corrupt("extent past the end of the disc"));
		}
		return extent;
	}

private:
	std::expected<void, Error> sector(Bytes data, const std::string &path, int depth) {
		std::size_t at = 0;
		while (at < data.size()) {
			const std::size_t length = byteAt(data, at);
			if (length == 0) {
				break;  // The rest of the sector is padding.
			}
			if (length <= kRecordName || length > data.size() - at) {
				return std::unexpected(corrupt("record length"));
			}
			if (auto done = record(data.subspan(at, length), path, depth); !done) {
				return done;
			}
			at += length;
		}
		return {};
	}

	std::expected<void, Error> record(Bytes data, const std::string &parent, int depth) {
		const std::size_t nameLength = byteAt(data, 32);
		if (nameLength == 0 || nameLength > data.size() - kRecordName) {
			return std::unexpected(corrupt("name length"));
		}
		if (nameLength == 1 && byteAt(data, kRecordName) <= 1) {
			return {};  // The directory itself, or its parent.
		}
		std::string name(reinterpret_cast<const char *>(data.data()) + kRecordName, nameLength);
		const unsigned flags = byteAt(data, 25);
		const bool isDirectory = (flags & kFlagDirectory) != 0;
		if (!isDirectory) {
			name = name.substr(0, name.find(';'));
		}
		if (!validName(name)) {
			return std::unexpected(corrupt("file name"));
		}
		const std::string path = parent.empty() ? name : parent + "/" + name;
		if ((flags & kFlagMultiExtent) != 0 || byteAt(data, 1) != 0 || byteAt(data, 26) != 0 || byteAt(data, 27) != 0) {
			return std::unexpected(Error{ErrorCode::Unsupported, "ISO9660: multi-extent, attribute or interleaved file " + path});
		}
		const auto extent = extentOf(data);
		if (!extent) {
			return std::unexpected(extent.error());
		}
		if (entries_.size() >= kMaxEntries) {
			return std::unexpected(corrupt("too many entries"));
		}
		const Entry entry{path, isDirectory, extent->offset, isDirectory ? 0 : extent->size};
		if (!entries_.emplace(lower(path), entry).second) {
			return std::unexpected(corrupt("two entries named " + path));
		}
		return isDirectory ? directory(*extent, path, depth + 1) : std::expected<void, Error>{};
	}

	disc::Disc &disc_;
	std::map<std::string, Entry, std::less<>> &entries_;
	std::set<std::uint64_t> visited_;
	std::uint64_t directoryBytes_ = 0;
};

}  // namespace

std::expected<IsoTree, Error> IsoTree::open(std::unique_ptr<disc::Disc> disc) {
	IsoTree tree;
	tree.disc_ = std::move(disc);
	for (std::uint64_t i = 0; i < kMaxDescriptors; ++i) {
		std::array<std::byte, kSector> data;
		if (auto done = tree.disc_->read((kFirstDescriptor + i) * kSector, data); !done) {
			return std::unexpected(done.error().code == ErrorCode::OutOfRange ? corrupt("no volume descriptor") : done.error());
		}
		if (std::memcmp(data.data() + 1, "CD001", 5) != 0) {
			return std::unexpected(corrupt("not an ISO9660 disc"));
		}
		const unsigned type = byteAt(data, 0);
		if (type == 255) {
			break;
		}
		if (type != 1) {
			continue;
		}
		if ((readLe32(data, 128) & 0xFFFF) != kSector) {
			return std::unexpected(Error{ErrorCode::Unsupported, "ISO9660: block size"});
		}
		const Bytes root = Bytes(data).subspan(kRootRecord, kRecordName + 1);
		if ((byteAt(root, 25) & kFlagDirectory) == 0) {
			return std::unexpected(corrupt("the root is not a directory"));
		}
		Walker walker(*tree.disc_, tree.entries_);
		const auto extent = walker.extentOf(root);
		if (!extent) {
			return std::unexpected(extent.error());
		}
		if (auto done = walker.directory(*extent, "", 0); !done) {
			return std::unexpected(done.error());
		}
		return tree;
	}
	return std::unexpected(corrupt("no primary volume descriptor"));
}

const Entry *IsoTree::find(std::string_view path) const {
	path.remove_prefix(std::min(path.find_first_not_of('/'), path.size()));
	const auto it = entries_.find(lower(path));
	return it == entries_.end() ? nullptr : &it->second;
}

std::expected<void, Error> IsoTree::read(const Entry &file, std::uint64_t offset, std::span<std::byte> out) {
	if (file.directory) {
		return std::unexpected(Error{ErrorCode::Unsupported, "cannot read a directory: " + file.path});
	}
	if (offset > file.size || out.size() > file.size - offset) {
		return std::unexpected(Error{ErrorCode::OutOfRange, "read past the end of " + file.path});
	}
	if (out.empty()) {
		return {};
	}
	return disc_->read(file.offset + offset, out);
}

}  // namespace socom::vfs
