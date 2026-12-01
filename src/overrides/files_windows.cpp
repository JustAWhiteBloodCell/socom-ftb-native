#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <system_error>
#include <utility>

#include "overrides/files.h"

namespace socom::overrides {

namespace {

std::unexpected<Error> failed(const std::string &what, DWORD code) {
	return std::unexpected(Error{ErrorCode::Io, what + ": " + std::system_category().message(static_cast<int>(code))});
}

HANDLE handleOf(std::intptr_t number) { return reinterpret_cast<HANDLE>(number); }

std::optional<std::wstring> wide(const std::string &text) {
	if (text.empty()) {
		return std::nullopt;
	}
	const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
	if (size <= 0) {
		return std::nullopt;
	}
	std::wstring out(static_cast<std::size_t>(size), L'\0');
	MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), out.data(), size);
	return out;
}

std::optional<std::string> narrow(const std::wstring &text) {
	const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
	if (size <= 0) {
		return std::nullopt;
	}
	std::string out(static_cast<std::size_t>(size), '\0');
	WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
	return out;
}

// Whole, and in the form that has no limit of 260 characters and no names with a meaning.
std::wstring whole(const std::wstring &path) {
	std::wstring out(32768, L'\0');
	const DWORD size = GetFullPathNameW(path.c_str(), static_cast<DWORD>(out.size()), out.data(), nullptr);
	out.resize(size < out.size() ? size : 0);
	while (out.ends_with(L'\\')) {
		out.pop_back();
	}
	if (out.starts_with(L"\\\\?\\")) {
		return out;
	}
	return out.starts_with(L"\\\\") ? L"\\\\?\\UNC" + out.substr(1) : L"\\\\?\\" + out;
}

// Others may read and write what is open, but not take its name away: so the directories above a file stay what they were.
std::intptr_t openPath(const std::wstring &path, DWORD flags) {
	return reinterpret_cast<std::intptr_t>(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | flags, nullptr));
}

std::uint64_t both(DWORD high, DWORD low) { return std::uint64_t{high} << 32 | low; }

}  // namespace

Handle::Handle(Handle &&other) noexcept : number_(std::exchange(other.number_, kNone)), path_(std::move(other.path_)) {}

Handle::~Handle() {
	if (number_ != kNone) {
		CloseHandle(handleOf(number_));
	}
}

std::expected<std::optional<Handle>, Error> Handle::root(const std::filesystem::path &path) {
	const std::wstring full = whole(path.wstring());
	Handle out(openPath(full, 0));
	if (out.number_ == kNone) {
		const DWORD code = GetLastError();
		if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND) {
			return std::optional<Handle>();
		}
		return failed(path.string(), code);
	}
	out.path_ = full;
	const auto found = out.info(path.string());
	if (!found) {
		return std::unexpected(found.error());
	}
	if (found->kind != Kind::Directory) {
		return std::unexpected(Error{ErrorCode::Io, path.string() + ": not a directory"});
	}
	return std::optional<Handle>(std::move(out));
}

std::expected<Handle, Error> Handle::below(const std::string &name, const std::string &what) const {
	const auto own = wide(name);
	// None of them is a name, and some lead elsewhere.
	if (!own || name == "." || name == ".." || name.find_first_of("\\/:") != std::string::npos) {
		return std::unexpected(Error{ErrorCode::Unsupported, what + ": no name of a file"});
	}
	Handle out(openPath(path_ + L"\\" + *own, FILE_FLAG_OPEN_REPARSE_POINT));
	if (out.number_ == kNone) {
		return failed(what, GetLastError());
	}
	out.path_ = path_ + L"\\" + *own;
	return out;
}

std::expected<Handle::Info, Error> Handle::info(const std::string &what) const {
	BY_HANDLE_FILE_INFORMATION found{};
	if (GetFileType(handleOf(number_)) != FILE_TYPE_DISK) {
		return Info{};
	}
	if (GetFileInformationByHandle(handleOf(number_), &found) == 0) {
		return failed(what, GetLastError());
	}
	Info out;
	// Of all kinds: a link to a file or directory, or a file that is only in a cloud.
	out.kind = (found.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 ? Kind::Link : (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 ? Kind::Directory : Kind::File;
	out.stamp.device = found.dwVolumeSerialNumber;
	out.stamp.inode = both(found.nFileIndexHigh, found.nFileIndexLow);
	out.stamp.size = both(found.nFileSizeHigh, found.nFileSizeLow);
	// In tenths of microseconds.
	const auto time = static_cast<std::int64_t>(both(found.ftLastWriteTime.dwHighDateTime, found.ftLastWriteTime.dwLowDateTime));
	out.stamp.seconds = time / 10'000'000;
	out.stamp.nanoseconds = time % 10'000'000 * 100;
	return out;
}

std::expected<std::vector<std::string>, Error> Handle::names(std::size_t most, const std::string &what) const {
	WIN32_FIND_DATAW entry{};
	HANDLE search = FindFirstFileW((path_ + L"\\*").c_str(), &entry);
	if (reinterpret_cast<std::intptr_t>(search) == kNone) {
		const DWORD code = GetLastError();
		// The root of a drive may have nothing at all.
		return code == ERROR_FILE_NOT_FOUND ? std::expected<std::vector<std::string>, Error>(std::vector<std::string>{}) : failed(what, code);
	}
	std::vector<std::string> out;
	std::optional<Error> problem;
	do {
		const std::wstring own = entry.cFileName;
		if (own == L"." || own == L"..") {
			continue;
		}
		const auto name = narrow(own);
		if (!name) {
			problem = Error{ErrorCode::Unsupported, what + ": a name that is no text"};
		} else if (out.size() >= most) {
			problem = Error{ErrorCode::Unsupported, what + ": too many files"};
		} else {
			out.push_back(*name);
		}
	} while (!problem && FindNextFileW(search, &entry) != 0);
	const DWORD code = problem ? ERROR_NO_MORE_FILES : GetLastError();
	FindClose(search);
	if (problem) {
		return std::unexpected(std::move(*problem));
	}
	if (code != ERROR_NO_MORE_FILES) {
		return failed(what, code);
	}
	std::ranges::sort(out);
	return out;
}

std::expected<void, Error> Handle::read(std::uint64_t offset, std::span<std::byte> out, const std::string &what) const {
	while (!out.empty()) {
		OVERLAPPED where{};
		where.Offset = static_cast<DWORD>(offset & 0xFFFFFFFF);
		where.OffsetHigh = static_cast<DWORD>(offset >> 32);
		DWORD got = 0;
		const auto wanted = static_cast<DWORD>(std::min<std::size_t>(out.size(), std::size_t{1} << 30));
		if (ReadFile(handleOf(number_), out.data(), wanted, &got, &where) == 0) {
			const DWORD code = GetLastError();
			return code == ERROR_HANDLE_EOF ? std::unexpected(Error{ErrorCode::Io, what + ": shorter than it was"}) : failed(what, code);
		}
		if (got == 0) {
			return std::unexpected(Error{ErrorCode::Io, what + ": shorter than it was"});
		}
		out = out.subspan(got);
		offset += got;
	}
	return {};
}

}  // namespace socom::overrides
