#include "formats/ui_scene.h"

#include <algorithm>
#include <string>

#include "formats/bytes.h"

namespace socom::formats {

namespace {

// The dialog's name follows the begin and end of its list of slots and two words; each slot is 50 bytes, a 1 and the
// hash of a script first.
constexpr std::size_t kBefore = 0x10, kSlot = 0x50;
constexpr std::uint32_t kScript = 1;

disc::Error error(disc::ErrorCode code, const std::string &what) { return {code, "dialogs of a scene: " + what}; }

}  // namespace

std::expected<std::vector<std::uint32_t>, disc::Error> dialogScripts(std::span<const std::byte> entry, std::string_view dialog) {
	if (dialog.empty()) {
		return std::unexpected(error(disc::ErrorCode::Corrupt, "a dialog without a name"));
	}
	std::vector<std::byte> name;
	for (const char c : dialog) {
		name.push_back(static_cast<std::byte>(c));
	}
	name.push_back(std::byte{0});
	// The name stands at a word, after its list.
	for (auto at = std::ranges::search(entry, name).begin(); at != entry.end(); at = std::ranges::search(std::span(at + 1, entry.end()), name).begin()) {
		const auto place = static_cast<std::size_t>(at - entry.begin());
		if (place % 4 != 0 || place < kBefore) {
			continue;
		}
		const std::size_t begin = le32(entry, place - kBefore), end = le32(entry, place - kBefore + 4);
		if (begin > end || end > entry.size() || (end - begin) % kSlot != 0) {
			return std::unexpected(error(disc::ErrorCode::Corrupt, std::string(dialog) + ": its list of scripts"));
		}
		std::vector<std::uint32_t> out;
		for (std::size_t slot = begin; slot < end; slot += kSlot) {
			if (le32(entry, slot) == kScript && le32(entry, slot + 4) != 0) {
				out.push_back(le32(entry, slot + 4));
			}
		}
		return out;
	}
	return std::unexpected(error(disc::ErrorCode::Corrupt, "no dialog " + std::string(dialog)));
}

}  // namespace socom::formats
