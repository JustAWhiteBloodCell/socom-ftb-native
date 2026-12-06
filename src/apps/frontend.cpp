#include "frontend.h"

#include "ftb2_frontend.h"

namespace socom::apps {

// The one place in apps that names games: a fixed table, as a profile is made by title too.
std::expected<std::unique_ptr<const Frontend>, std::string> frontendFor(const game::Profile &profile) {
	switch (profile.title()) {
	case game::Title::Ftb2:
		return std::make_unique<const Ftb2Frontend>();
	case game::Title::Ftb1:
		break;
	}
	return std::unexpected("no front end for " + std::string(profile.name()) + " yet");
}

}  // namespace socom::apps
