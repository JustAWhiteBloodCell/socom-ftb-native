#include "overrides/archive.h"

#include <algorithm>
#include <cstring>

#include "formats/bytes.h"
#include "formats/zar.h"
#include "formats/zdb.h"

namespace socom::overrides {

namespace {

constexpr std::size_t kHeader = 0xC8, kRecord = 0x58, kName = 64;
constexpr std::uint64_t kMostEntry = std::uint64_t{64} << 20;  // the disc's largest is 5 MiB
constexpr std::uint32_t kNewDependency = 0xFFFFFFFF;            // the size word of a DEP_ that the disc does not have (guess)
// docs/re/zar.md: the header before the names, an entry of the table, what data and the table's end are aligned to, and gaps.
constexpr std::uint64_t kZarHeader = 0x64, kZarRecord = 16, kZarAlign = 0x800, kZarEnd = 128;  // the last data is padded to kZarEnd
constexpr std::byte kZarGap{0xAF};

bool plain(unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'; }

int hex(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

void put32(std::span<std::byte> bytes, std::size_t at, std::uint32_t value) {
	for (std::size_t i = 0; i < 4; ++i) {
		bytes[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

std::uint64_t rounded(std::uint64_t value, std::uint64_t alignment) { return (value + alignment - 1) / alignment * alignment; }

// The base as a parser reads it.
class ReaderSource final : public formats::Source {
public:
	ReaderSource(const Reader &reader, std::uint64_t size) : reader_(reader), size_(size) {}
	std::uint64_t size() const override { return size_; }
	std::expected<void, Error> read(std::uint64_t offset, std::span<std::byte> out) override {
		if (offset > size_ || out.size() > size_ - offset) {
			return std::unexpected(Error{ErrorCode::OutOfRange, "read past the end"});
		}
		return reader_(offset, out);
	}

private:
	const Reader &reader_;
	std::uint64_t size_;
};

}  // namespace

namespace {

// A file's name as the bytes it stands for.
std::expected<std::string, std::string> decoded(std::string_view file) {
	const std::string spelled(file);
	std::string decoded;
	for (std::size_t i = 0; i < file.size(); ++i) {
		const bool first = decoded.empty();
		if (file[i] != '%') {
			const auto c = static_cast<unsigned char>(file[i]);
			if (!plain(c) || (first && (c == '.' || c == '_'))) {
				return std::unexpected(spelled + ": a character that is written as % and its number in two capital hexadecimal digits");
			}
			decoded += file[i];
			continue;
		}
		const int high = i + 2 < file.size() ? hex(file[i + 1]) : -1, low = i + 2 < file.size() ? hex(file[i + 2]) : -1;
		if (high < 0 || low < 0) {
			return std::unexpected(spelled + ": % is followed by two capital hexadecimal digits");
		}
		const auto c = static_cast<unsigned char>(high * 16 + low);
		if (c == 0 || (plain(c) && !(first && (c == '.' || c == '_')))) {
			return std::unexpected(spelled + ": %" + std::string(file.substr(i + 1, 2)) + " is written as the character itself, or not at all");
		}
		decoded += static_cast<char>(c);
		i += 2;
	}
	return decoded;
}

}  // namespace

std::expected<EntryName, std::string> entryName(std::string_view file) {
	const std::string spelled(file);
	const auto made = decoded(file);
	if (!made) {
		return std::unexpected(made.error());
	}
	const std::string &decoded = *made;
	if (decoded.size() < 6 || decoded.size() - 5 >= kName || decoded[decoded.size() - 5] != '.') {
		return std::unexpected(spelled + ": not NAME.TYPE, with a name of 1 to 63 bytes and a type of 4");
	}
	EntryName out{decoded.substr(0, decoded.size() - 5), {}};
	std::memcpy(out.type.data(), decoded.data() + decoded.size() - 4, 4);
	return out;
}

std::string keyOf(const EntryName &entry) {
	std::string out = entry.name + "." + std::string(entry.type.data(), entry.type.size());
	std::ranges::transform(out, out.begin(), lower);
	return out;
}

std::expected<Composed, std::string> Composed::compose(const Reader &base, std::uint64_t size, const EntryOverrides &overrides) {
	ReaderSource source(base, size);
	const auto zdb = formats::Zdb::open(source);
	if (!zdb) {
		return std::unexpected("not a ZDB that can be read: " + zdb.error().message);
	}
	const auto &entries = zdb->entries();
	std::vector<std::byte> header(kHeader), table(kRecord * entries.size());
	if (auto done = base(0, header); !done) {
		return std::unexpected(done.error().message);
	}
	if (auto done = base(kHeader, table); !done) {
		return std::unexpected(done.error().message);
	}
	// 64 on FTB2 and 16 on FTB1, and nothing in the header says which ([zdb.md](../../docs/re/zdb.md)).
	const std::uint64_t oldStart = formats::le32(header, 0x10);
	const bool by64 = oldStart % 64 == 0 && std::ranges::all_of(entries, [&](const formats::ZdbEntry &e) { return e.dependency || (e.offset - oldStart) % 64 == 0; });
	const std::uint64_t alignment = by64 ? 64 : 16;

	std::map<std::string, std::size_t> known;  // by key, the place in the table
	for (std::size_t i = 0; i < entries.size(); ++i) {
		const EntryName name{entries[i].name, entries[i].type};
		if (!known.emplace(keyOf(name), i).second) {
			return std::unexpected("it has " + entries[i].name + "." + std::string(entries[i].typeName()) + " twice, so its entries cannot be overridden");
		}
	}
	for (const auto &[key, one] : overrides) {
		if (!one.item && !one.made && !known.contains(key)) {
			return std::unexpected("it has no " + one.entry.name + "." + std::string(one.entry.type.data(), 4) + " to remove");
		}
		const std::uint64_t bytes = one.made ? one.made->size() : one.item ? one.item->stamp.size : 0;
		if ((one.item || one.made) && std::string_view(one.entry.type.data(), 4) == "DEP_" && bytes != 0) {
			return std::unexpected(one.entry.name + ".DEP_: a dependency is an empty file");
		}
		if (bytes > kMostEntry) {
			return std::unexpected(one.entry.name + "." + std::string(one.entry.type.data(), 4) + ": more than 64 MiB");
		}
	}

	// The records in order, each with where its data comes from; none for a dependency.
	struct Row {
		std::array<std::byte, kRecord> record{};
		std::optional<Piece> piece;
	};
	std::vector<Row> rows;
	for (std::size_t i = 0; i < entries.size(); ++i) {
		const auto found = overrides.find(keyOf({entries[i].name, entries[i].type}));
		if (found != overrides.end() && !found->second.item && !found->second.made) {
			continue;
		}
		Row row;
		std::ranges::copy(std::span(table).subspan(i * kRecord, kRecord), row.record.begin());
		if (found != overrides.end()) {
			if (!entries[i].dependency) {
				row.piece = Piece{0, static_cast<std::uint32_t>(found->second.made ? found->second.made->size() : found->second.item->stamp.size), 0, found->second};
				put32(row.record, 0x4C, row.piece->size);
				put32(row.record, 0x50, found->second.crc);
			}
		} else if (!entries[i].dependency) {
			row.piece = Piece{0, entries[i].size, entries[i].offset, std::nullopt};
		}
		rows.push_back(std::move(row));
	}
	for (const auto &[key, one] : overrides) {
		if ((!one.item && !one.made) || known.contains(key)) {
			continue;
		}
		Row row;
		std::memcpy(row.record.data(), one.entry.name.data(), one.entry.name.size());
		std::memcpy(row.record.data() + 0x40, one.entry.type.data(), 4);
		// Word 44: that of the first entry of the type, as it is one value per type.
		const auto like = std::ranges::find(entries, one.entry.type, &formats::ZdbEntry::type);
		put32(row.record, 0x44, like == entries.end() ? 0 : like->typeValue);
		if (std::string_view(one.entry.type.data(), 4) == "DEP_") {
			put32(row.record, 0x4C, kNewDependency);
		} else {
			row.piece = Piece{0, static_cast<std::uint32_t>(one.made ? one.made->size() : one.item->stamp.size), 0, one};
			put32(row.record, 0x4C, row.piece->size);
			put32(row.record, 0x50, one.crc);
		}
		rows.push_back(std::move(row));
	}

	Composed out;
	for (const auto &[key, place] : known) {
		out.had_.insert(key);
	}
	const std::uint64_t start = rounded(kHeader + kRecord * rows.size(), alignment);
	std::uint64_t at = 0;
	for (Row &row : rows) {
		if (row.piece) {
			put32(row.record, 0x48, static_cast<std::uint32_t>(at));
			row.piece->at = start + at;
			at += rounded(row.piece->size, alignment);
			out.pieces_.push_back(*row.piece);
		}
	}
	if (start + at > 0xFFFFFFFF) {
		return std::unexpected("more than a ZDB can hold");
	}
	put32(header, 0x10, static_cast<std::uint32_t>(start));
	put32(header, 0x14, static_cast<std::uint32_t>(at));
	put32(header, 0xC4, static_cast<std::uint32_t>(rows.size()));
	out.head_ = std::move(header);
	for (const Row &row : rows) {
		out.head_.insert(out.head_.end(), row.record.begin(), row.record.end());
	}
	out.head_.resize(static_cast<std::size_t>(start));
	out.size_ = start + at;
	return out;
}

std::expected<void, Error> Composed::read(const Reader &base, const ItemReader &items, std::uint64_t offset, std::span<std::byte> out) const {
	if (offset > size_ || out.size() > size_ - offset) {
		return std::unexpected(Error{ErrorCode::OutOfRange, "read past the end of a ZDB that overrides make"});
	}
	const std::uint64_t end = offset + out.size();
	std::ranges::fill(out, std::byte{0});
	if (offset < head_.size()) {
		const auto part = std::span(head_).subspan(static_cast<std::size_t>(offset), static_cast<std::size_t>(std::min<std::uint64_t>(end, head_.size()) - offset));
		std::ranges::copy(part, out.begin());
	}
	// Pieces are in order, so those before the range end the search early.
	const auto first = std::ranges::lower_bound(pieces_, offset, {}, [](const Piece &p) { return p.at + p.size; });
	for (auto piece = first; piece != pieces_.end() && piece->at < end; ++piece) {
		const std::uint64_t from = std::max(offset, piece->at), to = std::min(end, piece->at + piece->size);
		if (from >= to) {
			continue;
		}
		const auto into = out.subspan(static_cast<std::size_t>(from - offset), static_cast<std::size_t>(to - from));
		if (piece->override && piece->override->made) {
			std::copy_n(piece->override->made->begin() + static_cast<std::ptrdiff_t>(from - piece->at), into.size(), into.begin());
			continue;
		}
		auto done = piece->override ? items(piece->override->set, *piece->override->item, from - piece->at, into) : base(piece->from + (from - piece->at), into);
		if (!done) {
			return done;
		}
	}
	return {};
}

std::expected<ZarName, std::string> zarName(std::string_view file) {
	const std::size_t mark = file.find('#');
	std::uint32_t nth = 1;
	if (mark != std::string_view::npos) {
		const std::string_view digits = file.substr(mark + 1);
		if (digits.empty() || digits.size() > 6 || !std::ranges::all_of(digits, [](char c) { return c >= '0' && c <= '9'; }) || digits[0] == '0') {
			return std::unexpected(std::string(file) + ": #N after a name is the Nth of that name, from 2");
		}
		nth = static_cast<std::uint32_t>(std::stoul(std::string(digits)));
		if (nth < 2) {
			return std::unexpected(std::string(file) + ": the first of a name is written without #1");
		}
	}
	auto name = decoded(file.substr(0, mark));
	if (!name) {
		return std::unexpected(name.error());
	}
	if (name->empty() || name->size() >= kName) {
		return std::unexpected(std::string(file) + ": a name of 1 to 63 bytes");
	}
	return ZarName{std::move(*name), nth};
}

std::string keyOf(const ZarName &entry) {
	std::string out = entry.name + "#" + std::to_string(entry.nth);
	std::ranges::transform(out, out.begin(), lower);
	return out;
}

std::expected<ComposedZar, std::string> ComposedZar::compose(const Reader &base, std::uint64_t size, const ZarOverrides &overrides) {
	ReaderSource source(base, size);
	const auto zar = formats::Zar::open(source);
	if (!zar) {
		return std::unexpected("not a ZAR that can be read: " + zar.error().message);
	}
	const auto &entries = zar->entries();
	std::vector<std::byte> header(kZarHeader);
	if (auto done = base(0, header); !done) {
		return std::unexpected(done.error().message);
	}
	const std::uint64_t strings = formats::le32(header, 0x08), count = formats::le32(header, 0x04);
	const std::uint64_t table = kZarHeader + strings, start = rounded(table + count * kZarRecord, kZarAlign);
	if (start > size || count != entries.size() + 1) {
		return std::unexpected("not a ZAR that can be read: its table");
	}
	ComposedZar out;
	out.head_.resize(static_cast<std::size_t>(start));
	if (auto done = base(0, out.head_); !done) {
		return std::unexpected(done.error().message);
	}
	std::map<std::string, std::uint32_t> seen;  // how many of a name so far
	std::set<std::string> known;
	std::uint64_t shift = 0;
	for (std::size_t i = 0; i < entries.size(); ++i) {
		const formats::ZarEntry &entry = entries[i];
		const std::string key = keyOf(ZarName{entry.name, ++seen[keyOf(ZarName{entry.name, 1})]});
		known.insert(key);
		const std::uint64_t room = (i + 1 < entries.size() ? entries[i + 1].offset : size) - entry.offset;
		Piece piece{entry.offset + shift, entry.size, entry.offset, std::nullopt};
		if (const auto found = overrides.find(key); found != overrides.end()) {
			if (found->second.item.stamp.size > kMostEntry) {
				return std::unexpected(found->second.path + ": more than 64 MiB");
			}
			piece.size = static_cast<std::uint32_t>(found->second.item.stamp.size);
			piece.override = found->second;
			if (piece.size > room) {
				shift += rounded(piece.size - room, kZarAlign);
			}
		}
		if (piece.at - start > 0xFFFFFFFF) {
			return std::unexpected("more than a ZAR can hold");
		}
		put32(out.head_, static_cast<std::size_t>(table + (i + 1) * kZarRecord + 4), static_cast<std::uint32_t>(piece.at - start));
		put32(out.head_, static_cast<std::size_t>(table + (i + 1) * kZarRecord + 8), piece.size);
		out.pieces_.push_back(std::move(piece));
	}
	out.had_ = known;
	// New entries, by name after all of the base's: the game finds a sound by its name (docs/re/zar.md). Their names go at
	// the end of the strings and their records after the table; the data area moves on by whole 800s with them, so the
	// offsets, which count from its start, stay as they are.
	std::vector<const ZarOverride *> added;
	for (const auto &[key, one] : overrides) {
		if (known.contains(key)) {
			continue;
		}
		if (one.entry.nth != 1) {
			return std::unexpected(one.path + ": the archive has fewer of that name; a new entry has a name of its own");
		}
		if (one.item.stamp.size > kMostEntry) {
			return std::unexpected(one.path + ": more than 64 MiB");
		}
		added.push_back(&one);
	}
	std::uint64_t end = size + shift - start;  // of the data, from its start
	if (added.empty()) {
		out.size_ = size + shift;
		return out;
	}
	const std::uint32_t textAddress = formats::le32(header, 0x0C);
	std::vector<std::byte> text(out.head_.begin() + kZarHeader, out.head_.begin() + static_cast<std::ptrdiff_t>(table));
	std::vector<std::byte> records(out.head_.begin() + static_cast<std::ptrdiff_t>(table), out.head_.begin() + static_cast<std::ptrdiff_t>(table + count * kZarRecord));
	for (const ZarOverride *one : added) {
		std::array<std::byte, kZarRecord> record{};
		put32(record, 0, static_cast<std::uint32_t>(textAddress + text.size()));
		std::ranges::transform(one->entry.name, std::back_inserter(text), [](char c) { return static_cast<std::byte>(c); });
		text.push_back(std::byte{0});
		end = rounded(end, kZarAlign);
		if (end > 0xFFFFFFFF) {
			return std::unexpected("more than a ZAR can hold");
		}
		const auto bytes = static_cast<std::uint32_t>(one->item.stamp.size);
		put32(record, 4, static_cast<std::uint32_t>(end));
		put32(record, 8, bytes);
		records.insert(records.end(), record.begin(), record.end());
		out.pieces_.push_back(Piece{end, bytes, 0, *one});
		end += bytes;
	}
	const std::uint64_t newCount = count + added.size();
	if (text.size() > 0xFFFFFFFF || newCount > 0xFFFFFFFF) {
		return std::unexpected("more than a ZAR can hold");
	}
	put32(records, 12, static_cast<std::uint32_t>(newCount - 1));  // the root's children
	put32(header, 0x04, static_cast<std::uint32_t>(newCount));
	put32(header, 0x08, static_cast<std::uint32_t>(text.size()));
	const std::uint64_t newStart = rounded(kZarHeader + text.size() + records.size(), kZarAlign);
	out.head_ = std::move(header);
	out.head_.insert(out.head_.end(), text.begin(), text.end());
	out.head_.insert(out.head_.end(), records.begin(), records.end());
	out.head_.resize(static_cast<std::size_t>(newStart));
	for (Piece &piece : out.pieces_) {
		piece.at = newStart + (piece.override && !known.contains(keyOf(piece.override->entry)) ? piece.at : piece.at - start);
	}
	out.size_ = newStart + rounded(end, kZarEnd);
	return out;
}

std::expected<void, Error> ComposedZar::read(const Reader &base, const ItemReader &items, std::uint64_t offset, std::span<std::byte> out) const {
	if (offset > size_ || out.size() > size_ - offset) {
		return std::unexpected(Error{ErrorCode::OutOfRange, "read past the end of a ZAR that overrides make"});
	}
	const std::uint64_t end = offset + out.size();
	std::ranges::fill(out, kZarGap);
	if (offset < head_.size()) {
		const auto part = std::span(head_).subspan(static_cast<std::size_t>(offset), static_cast<std::size_t>(std::min<std::uint64_t>(end, head_.size()) - offset));
		std::ranges::copy(part, out.begin());
	}
	const auto first = std::ranges::lower_bound(pieces_, offset, {}, [](const Piece &p) { return p.at + p.size; });
	for (auto piece = first; piece != pieces_.end() && piece->at < end; ++piece) {
		const std::uint64_t from = std::max(offset, piece->at), to = std::min(end, piece->at + piece->size);
		if (from >= to) {
			continue;
		}
		const auto into = out.subspan(static_cast<std::size_t>(from - offset), static_cast<std::size_t>(to - from));
		auto done = piece->override ? items(piece->override->set, piece->override->item, from - piece->at, into) : base(piece->from + (from - piece->at), into);
		if (!done) {
			return done;
		}
	}
	return {};
}

}  // namespace socom::overrides
