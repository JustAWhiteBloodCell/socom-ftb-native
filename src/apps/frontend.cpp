#include "frontend.h"

#include <utility>

#include "ftb1_frontend.h"
#include "ftb2_frontend.h"

namespace socom::apps {

// The one place in apps that names games: a fixed table, as a profile is made by title too.
std::unique_ptr<const Frontend> frontendFor(const game::Profile &profile) {
	switch (profile.title()) {
	case game::Title::Ftb2:
		return std::make_unique<const Ftb2Frontend>();
	case game::Title::Ftb1:
		return std::make_unique<const Ftb1Frontend>();
	}
	std::unreachable();  // every title has a case, and -Wswitch says when one is missing
}

}  // namespace socom::apps
