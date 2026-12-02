#include "overrides/overlay.h"

#include <zlib.h>

#include <algorithm>
#include <functional>

#include "formats/zdb.h"
#include "overrides/parsed.h"
#include "overrides/tables.h"

namespace socom::overrides {

namespace {

// The disc's ID says which folder is read, so it cannot come from one. Programs are not run.
bool unused(const std::string &key) { return key == "umd_data.bin" || key.ends_with(".prx") || key.starts_with("psp_game/sysdir/"); }

// What lists the entries of an archive that a set removes.
constexpr std::string_view kRemoved = "_archive.txt";
constexpr std::uint64_t kMostRemoved = 1 << 20;
// A key of a table: a text, a value, or a mission of the list.
constexpr std::uint64_t kMostKey = 1 << 20;

std::expected<std::vector<std::byte>, Error> whole(const std::filesystem::path &root, const std::string &set, const Item &item) {
	std::vector<std::byte> out(static_cast<std::size_t>(item.stamp.size));
	if (auto done = readItem(root, set, item, 0, out); !done) {
		return std::unexpected(done.error());
	}
	return out;
}

// A reader as a parser reads it.
class Over final : public formats::Source {
public:
	Over(const Reader &read, std::uint64_t size) : read_(read), size_(size) {}
	std::uint64_t size() const override { return size_; }
	std::expected<void, Error> read(std::uint64_t offset, std::span<std::byte> out) override {
		if (offset > size_ || out.size() > size_ - offset) {
			return std::unexpected(Error{ErrorCode::OutOfRange, "read past the end"});
		}
		return read_(offset, out);
	}

private:
	const Reader &read_;
	std::uint64_t size_;
};

// Whether a ZDB has an entry of this key that its readers do not take either. What is no worse than what it replaces is not
// refused: the disc has entries of a type that are not of the form that the engine reads, where it does not read them.
using Excused = std::function<bool(const std::string &key)>;
Excused failingIn(const Reader &read, std::uint64_t size) {
	return [&read, size](const std::string &key) {
		Over source(read, size);
		const auto zdb = formats::Zdb::open(source);
		if (!zdb) {
			return false;
		}
		const auto found = std::ranges::find_if(zdb->entries(), [&](const formats::ZdbEntry &e) { return !e.dependency && keyOf(EntryName{e.name, e.type}) == key; });
		const auto data = found != zdb->entries().end() ? zdb->load(*found) : std::unexpected(Error{});
		return data && !parse(found->typeName(), *data);
	};
}

// What the readers say of the entries of a whole ZDB, after their CRCs.
std::expected<void, std::string> parseAll(const Reader &read, std::uint64_t size, const Excused &excused) {
	Over source(read, size);
	const auto zdb = formats::Zdb::open(source);
	if (!zdb) {
		return std::unexpected(zdb.error().message);
	}
	for (const formats::ZdbEntry &entry : zdb->entries()) {
		if (entry.dependency) {
			continue;
		}
		const auto data = zdb->load(entry);
		if (!data) {
			return std::unexpected(data.error().message);
		}
		if (auto done = parse(entry.typeName(), *data); !done && !(excused && excused(keyOf(EntryName{entry.name, entry.type})))) {
			return std::unexpected(entry.name + "." + std::string(entry.typeName()) + ": " + done.error());
		}
	}
	return {};
}

constexpr std::string_view kUnchecked = "unchecked, as nothing reads it";

}  // namespace

Overlay Overlay::over(std::unique_ptr<vfs::Tree> disc, Folder folder) {
	Overlay out;
	out.entries_ = disc->entries();
	out.disc_ = std::move(disc);
	out.root_ = std::move(folder.root);
	for (const Set &set : folder.sets) {
		if (set.off) {
			out.rows_.push_back({Row::What::Off, set.name, {}, {}});
		} else if (set.refused) {
			out.rows_.push_back({Row::What::Refused, set.name, {}, *set.refused});
		} else if (auto done = out.apply(set); !done) {
			out.rows_.push_back({Row::What::Refused, set.name, {}, done.error()});
		}
	}
	return out;
}

std::expected<void, std::string> Overlay::putTables(const Reader &base, std::uint64_t size, EntryOverrides &merged, const std::map<std::string, Table> &tables) const {
	for (const auto &[entry, table] : tables) {
		if (table.keys.empty()) {
			continue;
		}
		const std::string_view type(table.entry.type.data(), table.entry.type.size());
		// What the keys go into: an entry that a set has in place of the archive's, else the archive's own.
		std::vector<std::byte> bytes;
		const auto found = merged.find(entry);
		if (found != merged.end() && found->second.item) {
			auto data = whole(root_, found->second.set, *found->second.item);
			if (!data) {
				return std::unexpected(data.error().message);
			}
			bytes = std::move(*data);
		} else {
			Over source(base, size);
			const auto zdb = formats::Zdb::open(source);
			if (!zdb || found != merged.end()) {
				return std::unexpected(table.path + ": no such entry to add keys to");
			}
			const auto one = std::ranges::find_if(zdb->entries(), [&](const formats::ZdbEntry &e) { return !e.dependency && keyOf(EntryName{e.name, e.type}) == entry; });
			if (one == zdb->entries().end()) {
				return std::unexpected(table.path + ": no such entry to add keys to");
			}
			auto data = zdb->load(*one);
			if (!data) {
				return std::unexpected(data.error().message);
			}
			bytes = std::move(*data);
		}
		std::map<std::uint32_t, std::string> keys;
		std::string last;
		for (const auto &[number, taken] : table.keys) {
			auto data = whole(root_, taken.first.set, taken.first.item);
			if (!data) {
				return std::unexpected(data.error().message);
			}
			keys.emplace(number, std::string(reinterpret_cast<const char *>(data->data()), data->size()));
			last = std::max(last, taken.first.set);
		}
		auto made = putKeys(type, bytes, keys);
		if (!made) {
			return std::unexpected(table.path + "/" + made.error());
		}
		if (auto read = parse(type, *made); !read) {
			return std::unexpected(table.path + ": with its keys, " + read.error());
		}
		const auto crc = static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(made->data()), made->size()));
		merged.insert_or_assign(entry, EntryOverride{table.entry, last, std::nullopt, crc, table.path, std::make_shared<const std::vector<std::byte>>(std::move(*made))});
	}
	return {};
}

Reader Overlay::baseOf(const Files &files, const std::string &key) const {
	if (const auto taken = files.find(key); taken != files.end()) {
		return [root = root_, taken = taken->second](std::uint64_t offset, std::span<std::byte> out) { return readItem(root, taken.set, taken.item, offset, out); };
	}
	return [disc = disc_.get(), entry = disc_->find(key)](std::uint64_t offset, std::span<std::byte> out) -> std::expected<void, Error> {
		if (entry == nullptr) {
			return std::unexpected(Error{ErrorCode::OutOfRange, "no such file on the disc"});
		}
		return disc->read(*entry, offset, out);
	};
}

std::expected<void, std::string> Overlay::apply(const Set &set) {
	// Into copies, so that a set that is refused leaves nothing behind.
	vfs::Entries entries = entries_;
	Files files = files_;
	Parts parts = parts_;
	Archives archives = archives_;
	ZarParts zarParts = zarParts_;
	ZarArchives zarArchives = zarArchives_;
	Tables tables = tables_;
	std::vector<Row> rows = rows_;
	std::set<std::string> touched;  // archives that this set has entries of
	std::set<std::string> touchedZars;  // the same, of ZARs
	const auto shadow = [&](const std::string &by, const std::string &path) {
		for (Row &row : rows) {
			if (row.set == by && vfs::keyOf(row.path) == vfs::keyOf(path) && (row.what == Row::What::Replaced || row.what == Row::What::Added || row.what == Row::What::Removed)) {
				row.what = Row::What::Shadowed;
			}
		}
	};
	for (const Item &item : set.items) {
		const std::string key = vfs::keyOf(item.path);
		if (unused(key)) {
			rows.push_back({Row::What::Unused, set.name, item.path, {}});
			continue;
		}
		// Below a file so far: an entry of an archive.
		std::size_t below = std::string::npos;
		for (std::size_t slash = key.find('/'); slash != std::string::npos && below == std::string::npos; slash = key.find('/', slash + 1)) {
			if (const auto found = entries.find(key.substr(0, slash)); found != entries.end() && !found->second.directory) {
				below = slash;
			}
		}
		if (below != std::string::npos) {
			const std::string archive = key.substr(0, below), file = item.path.substr(below + 1), path = entries.at(archive).path + "/" + file;
			if (archive.ends_with(".zar")) {
				// Sounds: replaced or added, as the game finds one by its name; never removed (section 2, ZAR).
				if (file.contains('/') || vfs::keyOf(file) == kRemoved) {
					return std::unexpected(path + ": entries of a ZAR are replaced or added only, and have nothing inside them");
				}
				const auto name = zarName(file);
				if (!name) {
					return std::unexpected(path + ": " + name.error());
				}
				ZarOverrides &mine = zarParts[archive];
				const std::string entry = keyOf(*name);
				if (const auto before = mine.find(entry); before != mine.end()) {
					if (before->second.set == set.name) {
						return std::unexpected(path + ": the set has this entry twice");
					}
					shadow(before->second.set, before->second.path);
				}
				mine.insert_or_assign(entry, ZarOverride{*name, set.name, item, path});
				rows.push_back({Row::What::Replaced, set.name, path, std::string(kUnchecked)});
				touchedZars.insert(archive);
				continue;
			}
			if (file.contains('/')) {
				// A key of a table: NAME.LOCZ/9A3B11C0.txt
				const std::string directory = file.substr(0, file.find('/')), keyFile = file.substr(file.find('/') + 1);
				const auto name = entryName(directory);
				if (keyFile.contains('/') || !name || !isTable(std::string_view(name->type.data(), name->type.size()))) {
					return std::unexpected(path + ": of what is inside entries, keys of texts (LOCZ), starting values (VALV) and the list of missions (MINl) only can be overridden");
				}
				const auto number = tableKey(std::string_view(name->type.data(), name->type.size()), keyFile);
				if (!number) {
					return std::unexpected(path + ": " + number.error());
				}
				if (item.stamp.size > kMostKey) {
					return std::unexpected(path + ": too large");
				}
				Table &table = tables[archive][keyOf(*name)];
				table.entry = *name;
				table.path = entries.at(archive).path + "/" + directory;
				if (const auto before = table.keys.find(*number); before != table.keys.end()) {
					if (before->second.first.set == set.name) {
						return std::unexpected(path + ": the set has this key twice");
					}
					shadow(before->second.first.set, before->second.second);
				}
				table.keys.insert_or_assign(*number, std::pair{Taken{set.name, item}, path});
				rows.push_back({Row::What::Replaced, set.name, path, {}});
				touched.insert(archive);
				continue;
			}
			if (!archive.ends_with(".zdb")) {
				return std::unexpected(path + ": single entries can be overridden of a ZDB or a ZAR only");
			}
			EntryOverrides &mine = parts[archive];
			const auto add = [&](EntryOverride one) -> std::expected<void, std::string> {
				const std::string entry = keyOf(one.entry);
				if (const auto before = mine.find(entry); before != mine.end()) {
					if (before->second.set == set.name) {
						return std::unexpected(one.path + ": the set has this entry twice");
					}
					shadow(before->second.set, before->second.path);
				}
				rows.push_back({one.item ? Row::What::Replaced : Row::What::Removed, set.name, one.path, {}});
				mine.insert_or_assign(entry, std::move(one));
				return {};
			};
			touched.insert(archive);
			if (vfs::keyOf(file) == kRemoved) {
				if (item.stamp.size > kMostRemoved) {
					return std::unexpected(path + ": too large");
				}
				const auto data = whole(root_, set.name, item);
				if (!data) {
					return std::unexpected(data.error().message);
				}
				std::string_view text(reinterpret_cast<const char *>(data->data()), data->size());
				while (!text.empty()) {
					const std::size_t end = std::min(text.find('\n'), text.size());
					std::string_view line = text.substr(0, end);
					text.remove_prefix(std::min(end + 1, text.size()));
					if (line.ends_with('\r')) {
						line.remove_suffix(1);
					}
					if (line.empty()) {
						continue;
					}
					constexpr std::string_view kRemove = "remove ";
					const auto name = line.starts_with(kRemove) ? entryName(line.substr(kRemove.size())) : std::unexpected(std::string(line) + ": not remove NAME.TYPE");
					if (!name) {
						return std::unexpected(path + ": " + name.error());
					}
					if (auto done = add({*name, set.name, std::nullopt, 0, entries.at(archive).path + "/" + std::string(line.substr(kRemove.size())), nullptr}); !done) {
						return done;
					}
				}
				continue;
			}
			const auto name = entryName(file);
			if (!name) {
				return std::unexpected(path + ": " + name.error());
			}
			const auto data = whole(root_, set.name, item);
			if (!data) {
				return std::unexpected(data.error().message);
			}
			const std::string_view type(name->type.data(), name->type.size());
			if (auto read = parse(type, *data); !read) {
				const Reader base = baseOf(files, archive);
				const auto taken = files.find(archive);
				if (!failingIn(base, taken != files.end() ? taken->second.item.stamp.size : disc_->find(archive)->size)(keyOf(*name))) {
					return std::unexpected(path + ": " + read.error());
				}
			}
			const auto crc = static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(data->data()), data->size()));
			if (auto done = add({*name, set.name, item, crc, path, nullptr}); !done) {
				return done;
			}
			if (!parsable(type)) {
				rows.back().why = kUnchecked;
			}
			continue;
		}
		std::string path;  // spelled as what is there already
		for (std::size_t slash = item.path.find('/'); slash != std::string::npos; slash = item.path.find('/', slash + 1)) {
			const std::string above = path + item.path.substr(path.size(), slash - path.size());
			const auto found = entries.find(key.substr(0, slash));
			if (found == entries.end()) {
				entries.emplace(key.substr(0, slash), vfs::Entry{above, true, 0, 0});
			}
			path = (found == entries.end() ? above : found->second.path) + "/";
		}
		path += item.path.substr(path.size());
		const auto found = entries.find(key);
		if (found != entries.end() && found->second.directory) {
			return std::unexpected(item.path + ": a directory, and not a file");
		}
		if (const auto before = files.find(key); before != files.end()) {
			shadow(before->second.set, path);
		}
		// A whole file puts the entries that earlier sets have of it out of effect.
		if (const auto mine = parts.find(key); mine != parts.end()) {
			for (const auto &[entry, one] : mine->second) {
				shadow(one.set, one.path);
			}
			parts.erase(mine);
			archives.erase(key);
		}
		if (const auto mine = zarParts.find(key); mine != zarParts.end()) {
			for (const auto &[entry, one] : mine->second) {
				shadow(one.set, one.path);
			}
			zarParts.erase(mine);
			zarArchives.erase(key);
		}
		if (const auto mine = tables.find(key); mine != tables.end()) {
			for (const auto &[entry, table] : mine->second) {
				for (const auto &[number, taken] : table.keys) {
					shadow(taken.first.set, taken.second);
				}
			}
			tables.erase(mine);
			archives.erase(key);
		}
		// A whole ZDB is read as its entries are, before anything uses it; other files only when they are used.
		const Reader whole = [&](std::uint64_t offset, std::span<std::byte> out) { return readItem(root_, set.name, item, offset, out); };
		if (key.ends_with(".zdb")) {
			const auto taken = files.find(key);
			const vfs::Entry *before = taken != files.end() ? nullptr : disc_->find(key);
			const Reader old = taken != files.end() || before != nullptr ? baseOf(files, key) : Reader{};
			const Excused excused = old ? failingIn(old, taken != files.end() ? taken->second.item.stamp.size : before->size) : Excused{};
			if (auto read = parseAll(whole, item.stamp.size, excused); !read) {
				return std::unexpected(item.path + ": " + read.error());
			}
		}
		// What the disc does not have is added, whichever set has it first.
		const bool added = disc_->find(key) == nullptr;
		path = found != entries.end() ? found->second.path : path;
		entries.insert_or_assign(key, vfs::Entry{path, false, 0, item.stamp.size});
		files.insert_or_assign(key, Taken{set.name, item});
		rows.push_back({added ? Row::What::Added : Row::What::Replaced, set.name, path, key.ends_with(".zdb") ? std::string{} : std::string(kUnchecked)});
	}
	for (const std::string &archive : touched) {
		const Reader base = baseOf(files, archive);
		const auto taken = files.find(archive);
		const std::uint64_t size = taken != files.end() ? taken->second.item.stamp.size : disc_->find(archive)->size;
		EntryOverrides merged = parts[archive];
		if (auto done = putTables(base, size, merged, tables[archive]); !done) {
			return std::unexpected(entries.at(archive).path + ": " + done.error());
		}
		auto made = Composed::compose(base, size, merged);
		if (!made) {
			return std::unexpected(entries.at(archive).path + ": " + made.error());
		}
		for (Row &row : rows) {
			const std::string prefix = vfs::keyOf(entries.at(archive).path) + "/";
			if (row.set == set.name && row.what == Row::What::Replaced && vfs::keyOf(row.path).starts_with(prefix)) {
				if (row.path.substr(prefix.size()).contains('/')) {
					continue;  // a key of a table
				}
				const auto name = entryName(row.path.substr(prefix.size()));
				row.what = name && made->had(keyOf(*name)) ? Row::What::Replaced : Row::What::Added;
			}
		}
		entries.at(archive).size = made->size();
		archives.insert_or_assign(archive, std::move(*made));
	}
	for (const std::string &archive : touchedZars) {
		const auto taken = files.find(archive);
		const std::uint64_t size = taken != files.end() ? taken->second.item.stamp.size : disc_->find(archive)->size;
		auto made = ComposedZar::compose(baseOf(files, archive), size, zarParts[archive]);
		if (!made) {
			return std::unexpected(entries.at(archive).path + ": " + made.error());
		}
		for (Row &row : rows) {
			const std::string prefix = vfs::keyOf(entries.at(archive).path) + "/";
			if (row.set == set.name && row.what == Row::What::Replaced && vfs::keyOf(row.path).starts_with(prefix)) {
				const auto name = zarName(row.path.substr(prefix.size()));
				row.what = name && made->had(keyOf(*name)) ? Row::What::Replaced : Row::What::Added;
			}
		}
		entries.at(archive).size = made->size();
		zarArchives.insert_or_assign(archive, std::move(*made));
	}
	entries_ = std::move(entries);
	files_ = std::move(files);
	parts_ = std::move(parts);
	archives_ = std::move(archives);
	zarParts_ = std::move(zarParts);
	zarArchives_ = std::move(zarArchives);
	tables_ = std::move(tables);
	rows_ = std::move(rows);
	return {};
}

std::expected<void, Error> Overlay::read(const vfs::Entry &file, std::uint64_t offset, std::span<std::byte> out) {
	if (file.directory) {
		return std::unexpected(Error{ErrorCode::Unsupported, "cannot read a directory: " + file.path});
	}
	const std::string key = vfs::keyOf(file.path);
	if (const auto made = archives_.find(key); made != archives_.end()) {
		const auto items = [&](const std::string &set, const Item &item, std::uint64_t at, std::span<std::byte> into) { return readItem(root_, set, item, at, into); };
		return made->second.read(baseOf(files_, key), items, offset, out);
	}
	if (const auto made = zarArchives_.find(key); made != zarArchives_.end()) {
		const auto items = [&](const std::string &set, const Item &item, std::uint64_t at, std::span<std::byte> into) { return readItem(root_, set, item, at, into); };
		return made->second.read(baseOf(files_, key), items, offset, out);
	}
	const auto taken = files_.find(key);
	return taken == files_.end() ? disc_->read(file, offset, out) : readItem(root_, taken->second.set, taken->second.item, offset, out);
}

cache::Digest Overlay::fingerprint() const {
	std::vector<std::byte> all;
	const auto number = [&](std::uint64_t value) {
		for (int i = 0; i < 8; ++i) {
			all.push_back(static_cast<std::byte>(value >> (8 * i)));
		}
	};
	const auto text = [&](const std::string &value) {
		number(value.size());
		std::ranges::transform(value, std::back_inserter(all), [](char c) { return static_cast<std::byte>(c); });
	};
	const auto digest = [&](const cache::Digest &value) { std::ranges::transform(value, std::back_inserter(all), [](std::uint8_t b) { return static_cast<std::byte>(b); }); };
	for (const auto &[key, taken] : files_) {
		text(key);
		digest(taken.item.digest);
	}
	// Entries after whole files, so that a folder without them keeps the fingerprint it had.
	for (const auto &[archive, mine] : parts_) {
		for (const auto &[entry, one] : mine) {
			number(~std::uint64_t{0});
			text(archive);
			text(entry);
			number(one.item ? 1 : 0);
			digest(one.item ? one.item->digest : cache::Digest{});
		}
	}
	for (const auto &[archive, entries] : tables_) {
		for (const auto &[entry, table] : entries) {
			for (const auto &[key, taken] : table.keys) {
				number(~std::uint64_t{1});
				text(archive + "/" + entry);
				number(key);
				digest(taken.first.item.digest);
			}
		}
	}
	for (const auto &[archive, mine] : zarParts_) {
		for (const auto &[entry, one] : mine) {
			number(~std::uint64_t{2});
			text(archive);
			text(entry);
			digest(one.item.digest);
		}
	}
	return all.empty() ? cache::Digest{} : cache::sha256(all);
}

}  // namespace socom::overrides
