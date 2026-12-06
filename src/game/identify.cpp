#include "game/identify.h"

namespace socom::game {

std::expected<Title, Error> identify(std::string_view discId) {
	for (const Release &release : kReleases) {
		if (release.id == discId) {
			return release.title;
		}
	}
	return std::unexpected(Error{ErrorCode::Unsupported, "of another game. Only " + playable() + " plays."});
}

std::string playable() {
	std::string out;
	for (const Release &release : kReleases) {
		out += (out.empty() ? "" : ", ") + std::string(release.name) + " (" + std::string(release.id) + ")";
	}
	return out;
}

}  // namespace socom::game
