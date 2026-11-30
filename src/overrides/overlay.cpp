#include "overrides/overlay.h"

#include <algorithm>

namespace socom::overrides {

namespace {

// The disc's ID says which folder is read, so it cannot come from one. Programs are not run.
bool unused(const std::string &key) { return key == "umd_data.bin" || key.ends_with(".prx") || key.starts_with("psp_game/sysdir/"); }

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

std::expected<void, std::string> Overlay::apply(const Set &set) {
	// Into copies, so that a set that is refused leaves nothing behind.
	vfs::Entries entries = entries_;
	Files files = files_;
	std::vector<Row> rows = rows_;
	for (const Item &item : set.items) {
		const std::string key = vfs::keyOf(item.path);
		if (unused(key)) {
			rows.push_back({Row::What::Unused, set.name, item.path, {}});
			continue;
		}
		std::string path;  // spelled as what is there already
		for (std::size_t slash = item.path.find('/'); slash != std::string::npos; slash = item.path.find('/', slash + 1)) {
			const std::string above = path + item.path.substr(path.size(), slash - path.size());
			const auto found = entries.find(key.substr(0, slash));
			if (found == entries.end()) {
				entries.emplace(key.substr(0, slash), vfs::Entry{above, true, 0, 0});
			} else if (!found->second.directory) {
				return std::unexpected(item.path + ": " + found->second.path + " is a file, and single entries of archives cannot be overridden yet");
			}
			path = (found == entries.end() ? above : found->second.path) + "/";
		}
		path += item.path.substr(path.size());
		const auto found = entries.find(key);
		if (found != entries.end() && found->second.directory) {
			return std::unexpected(item.path + ": a directory, and not a file");
		}
		if (const auto before = files.find(key); before != files.end()) {
			std::ranges::find_if(rows, [&](const Row &row) {
				return row.set == before->second.set && vfs::keyOf(row.path) == key && row.what != Row::What::Unused;
			})->what = Row::What::Shadowed;
		}
		// What the disc does not have is added, whichever set has it first.
		const bool added = disc_->find(key) == nullptr;
		path = found != entries.end() ? found->second.path : path;
		entries.insert_or_assign(key, vfs::Entry{path, false, 0, item.stamp.size});
		files.insert_or_assign(key, Taken{set.name, item});
		rows.push_back({added ? Row::What::Added : Row::What::Replaced, set.name, path, {}});
	}
	entries_ = std::move(entries);
	files_ = std::move(files);
	rows_ = std::move(rows);
	return {};
}

std::expected<void, Error> Overlay::read(const vfs::Entry &file, std::uint64_t offset, std::span<std::byte> out) {
	if (file.directory) {
		return std::unexpected(Error{ErrorCode::Unsupported, "cannot read a directory: " + file.path});
	}
	const auto taken = files_.find(vfs::keyOf(file.path));
	return taken == files_.end() ? disc_->read(file, offset, out) : readItem(root_, taken->second.set, taken->second.item, offset, out);
}

cache::Digest Overlay::fingerprint() const {
	std::vector<std::byte> all;
	const auto number = [&](std::uint64_t value) {
		for (int i = 0; i < 8; ++i) {
			all.push_back(static_cast<std::byte>(value >> (8 * i)));
		}
	};
	for (const auto &[key, taken] : files_) {
		number(key.size());
		std::ranges::transform(key, std::back_inserter(all), [](char c) { return static_cast<std::byte>(c); });
		std::ranges::transform(taken.item.digest, std::back_inserter(all), [](std::uint8_t b) { return static_cast<std::byte>(b); });
	}
	return all.empty() ? cache::Digest{} : cache::sha256(all);
}

}  // namespace socom::overrides
