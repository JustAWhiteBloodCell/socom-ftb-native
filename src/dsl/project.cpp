#include "dsl/project.h"

#include <array>
#include <cstdio>
#include <fstream>

namespace socom::dsl {

namespace {

namespace fs = std::filesystem;

bool plain(unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'; }

std::string encoded(std::string_view text, bool first) {
	std::string out;
	for (std::size_t i = 0; i < text.size(); ++i) {
		const auto c = static_cast<unsigned char>(text[i]);
		if (plain(c) && !(first && i == 0 && (c == '.' || c == '_'))) {
			out += text[i];
		} else {
			std::array<char, 4> number{};
			std::snprintf(number.data(), number.size(), "%%%02X", c);
			out += number.data();
		}
	}
	return out;
}

}  // namespace

bool inWorkTree(const fs::path &place) {
	std::error_code error;
	fs::path at = fs::weakly_canonical(fs::absolute(place, error), error);
	for (const auto &part : at) {
		if (part == ".harness") {
			return false;
		}
	}
	for (; !at.empty(); at = at.parent_path()) {
		if (fs::exists(at / ".git", error)) {
			return true;
		}
		if (at == at.parent_path()) {
			break;
		}
	}
	return false;
}

std::string entryFile(std::string_view name, std::string_view type) { return encoded(name, true) + "." + encoded(type, false); }

std::expected<void, std::string> writeSet(const fs::path &folder, const std::string &name, const Set &set) {
	if (name.empty() || name.starts_with('_') || name.starts_with('.') || name.contains('/') || name.contains('\\')) {
		return std::unexpected("'" + name + "' is no name for a set");
	}
	if (inWorkTree(folder)) {
		return std::unexpected(folder.string() + " is in a git work tree, where what is made from a disc may not go");
	}
	std::error_code error;
	const fs::path target = folder / name, building = folder / ("_" + name + ".new"), old = folder / ("_" + name + ".old");
	if (fs::exists(target, error) && !fs::exists(target / kCompiled, error)) {
		return std::unexpected(target.string() + " was not made by this tool, and is left as it is");
	}
	for (const auto &[path, bytes] : set.files) {
		if (path.empty() || path.starts_with('/') || path.contains("..") || path.contains('\\')) {
			return std::unexpected("'" + path + "' is no place in a set");
		}
	}
	fs::remove_all(building, error);
	fs::remove_all(old, error);
	const auto write = [&](const fs::path &file, const char *data, std::size_t size) -> std::expected<void, std::string> {
		fs::create_directories(file.parent_path(), error);
		std::ofstream out(file, std::ios::binary);
		out.write(data, static_cast<std::streamsize>(size));
		out.close();
		if (!out) {
			return std::unexpected(file.string() + ": cannot be written");
		}
		return {};
	};
	for (const auto &[path, bytes] : set.files) {
		if (auto done = write(building / path, reinterpret_cast<const char *>(bytes.data()), bytes.size()); !done) {
			fs::remove_all(building, error);
			return done;
		}
	}
	if (auto done = write(building / kCompiled, set.compiled.data(), set.compiled.size()); !done) {
		fs::remove_all(building, error);
		return done;
	}
	// The old set goes aside before the new one takes its name, so that one of them is there whatever happens.
	if (fs::exists(target, error)) {
		fs::rename(target, old, error);
		if (error) {
			fs::remove_all(building, error);
			return std::unexpected(target.string() + ": cannot be replaced");
		}
	}
	fs::rename(building, target, error);
	if (error) {
		fs::rename(old, target, error);
		return std::unexpected(target.string() + ": cannot be written");
	}
	fs::remove_all(old, error);
	return {};
}

}  // namespace socom::dsl
