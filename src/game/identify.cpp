#include "game/identify.h"

#include <ranges>

namespace socom::game {

std::expected<Title, Error> identify(std::string_view discId) {
	for (const Release &release : kReleases) {
		if (release.id == discId && release.plays) {
			return release.title;
		}
	}
	return std::unexpected(Error{ErrorCode::Unsupported, "of another game. Only " + playable() + " plays."});
}

std::expected<Title, Error> known(std::string_view discId) {
	for (const Release &release : kReleases) {
		if (release.id == discId) {
			return release.title;
		}
	}
	return std::unexpected(Error{ErrorCode::Unsupported, "of a game that is not known"});
}

std::string playable() {
	std::string out;
	for (const Release &release : kReleases | std::views::filter(&Release::plays)) {
		out += (out.empty() ? "" : ", ") + std::string(release.name) + " (" + std::string(release.id) + ")";
	}
	return out;
}

}  // namespace socom::game
