#include "acts.h"

namespace socom::apps {

std::map<std::uint32_t, sim::Story::Act> acts(assets::Library &library, const std::set<std::uint32_t> &actions) {
	std::map<std::uint32_t, sim::Story::Act> out;
	const auto &set = library.animationSet();
	if (!set) {
		return out;
	}
	for (const std::uint32_t action : actions) {
		// Every kind that has one has the same.
		const formats::AnimationSet::Record *record = nullptr;
		for (std::uint32_t kind = 0; record == nullptr && kind < set->kinds.size(); ++kind) {
			record = set->find(kind, action);
		}
		const auto clip = record != nullptr && record->clip <= 0xFFFF ? library.clipOf(record->clip) : std::nullopt;
		if (clip && library.animations().clips[*clip].seconds > 0) {
			const formats::Clip &one = library.animations().clips[*clip];
			out[action] = {static_cast<std::uint16_t>(record->clip), one.repeats ? sim::kOnAndOn : one.seconds};
		}
	}
	return out;
}

}  // namespace socom::apps
