#include "formats/zdb.h"

#include <zlib.h>

#include <algorithm>
#include <cstring>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

constexpr std::size_t kHeaderSize = 0xC8;
constexpr std::size_t kEntrySize = 0x58;
constexpr std::size_t kNameSize = 64;

Error corrupt(const std::string &what) { return Error{ErrorCode::Corrupt, "ZDB: " + what}; }

}  // namespace

std::expected<Zdb, Error> Zdb::open(Source &source) {
	if (source.size() < kHeaderSize) {
		return std::unexpected(corrupt("shorter than its header"));
	}
	std::array<std::byte, kHeaderSize> header;
	if (auto done = source.read(0, header); !done) {
		return std::unexpected(done.error());
	}
	if (le32(header, 0x00) != kHeaderSize || le32(header, 0x04) != kEntrySize) {
		return std::unexpected(corrupt("not a ZDB"));
	}
	const std::uint32_t version = le32(header, 0x08);
	const std::uint32_t kind = le32(header, 0x0C);
	if (version != 7 || (kind != 1 && kind != 10)) {
		return std::unexpected(Error{ErrorCode::Unsupported,
									 "ZDB: version " + std::to_string(version) + "/" + std::to_string(kind)});
	}
	const std::uint64_t dataStart = le32(header, 0x10);
	const std::uint64_t dataSize = le32(header, 0x14);
	const std::uint64_t count = le32(header, 0xC4);
	// Before the table is allocated: its size must come from the file, not from the header alone.
	if (count > (source.size() - kHeaderSize) / kEntrySize) {
		return std::unexpected(corrupt("table does not fit"));
	}
	const std::uint64_t tableEnd = kHeaderSize + count * kEntrySize;
	if (dataStart < tableEnd || dataStart + dataSize != source.size()) {
		return std::unexpected(corrupt("data area"));
	}
	std::vector<std::byte> table(static_cast<std::size_t>(tableEnd - kHeaderSize));
	if (auto done = source.read(kHeaderSize, table); !done) {
		return std::unexpected(done.error());
	}

	Zdb zdb(source);
	zdb.entries_.reserve(static_cast<std::size_t>(count));
	for (std::size_t at = 0; at < table.size(); at += kEntrySize) {
		const std::span<const std::byte> raw = std::span<const std::byte>(table).subspan(at, kEntrySize);
		ZdbEntry entry;
		const auto *name = reinterpret_cast<const char *>(raw.data());
		const char *end = std::find(name, name + kNameSize, '\0');
		if (end == name || end == name + kNameSize) {
			return std::unexpected(corrupt("entry name"));
		}
		entry.name.assign(name, end);
		std::memcpy(entry.type.data(), raw.data() + 0x40, entry.type.size());
		entry.typeValue = le32(raw, 0x44);
		entry.dependency = entry.typeName() == "DEP_";
		if (!entry.dependency) {
			const std::uint64_t offset = le32(raw, 0x48);
			entry.size = le32(raw, 0x4C);
			entry.crc = le32(raw, 0x50);
			if (offset > dataSize || entry.size > dataSize - offset) {
				return std::unexpected(corrupt("entry outside the data area: " + entry.name));
			}
			entry.offset = dataStart + offset;
		}
		zdb.entries_.push_back(std::move(entry));
	}
	return zdb;
}

std::expected<std::vector<std::byte>, Error> Zdb::load(const ZdbEntry &entry) const {
	if (entry.dependency) {
		return std::unexpected(Error{ErrorCode::Unsupported, "ZDB: a dependency has no data: " + entry.name});
	}
	std::vector<std::byte> data(entry.size);
	if (auto done = source_->read(entry.offset, data); !done) {
		return std::unexpected(done.error());
	}
	const uLong crc = crc32_z(0, reinterpret_cast<const Bytef *>(data.data()), data.size());
	if (crc != entry.crc) {
		return std::unexpected(corrupt("CRC mismatch: " + entry.name));
	}
	return data;
}

}  // namespace socom::formats
