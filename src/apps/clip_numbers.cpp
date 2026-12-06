#include "clip_numbers.h"

#include <algorithm>
#include <cstddef>

namespace socom::apps {

ClipsFound clipNumbers(const formats::Animations &animations) {
	ClipsFound out;
	for (std::size_t i = 1; i < sim::kClips; ++i) {  // past None
		const auto clip = static_cast<sim::Clip>(i);
		const std::uint32_t name = sim::nameOf(clip);
		const auto played = std::ranges::find_if(animations.clips, [name](const formats::Clip &c) { return c.hash == name && !c.ofBlend; });
		const auto blend = std::ranges::find(animations.blends, name, &formats::Blend::hash);
		const std::uint32_t number = played != animations.clips.end() ? played->number : blend != animations.blends.end() ? blend->number : 0;
		if (number == 0) {
			out.missing.push_back(clip);
		}
		out.numbers.numbers[i] = static_cast<std::uint16_t>(number);
	}
	return out;
}

}  // namespace socom::apps
