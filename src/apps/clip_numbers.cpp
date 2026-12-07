#include "clip_numbers.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <vector>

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

namespace {

// For each kind, by its place: the first action, by number, that plays a clip, by the clip's number.
std::vector<std::map<std::uint32_t, std::uint32_t>> actionsOfClips(const formats::AnimationSet &set) {
	std::vector<std::map<std::uint32_t, std::uint32_t>> out(set.kinds.size());
	for (const auto &[use, record] : set.uses) {  // by kind, then action
		const auto [kind, action] = use;
		if (kind >= out.size() || record >= set.records.size()) {
			continue;
		}
		const formats::AnimationSet::Record &played = set.records[record];
		out[kind].try_emplace(played.clip, action);
		for (const formats::AnimationSet::Style &style : played.styles) {
			for (const formats::AnimationSet::Choice &choice : style.choices) {
				out[kind].try_emplace(choice.clip, action);
			}
		}
	}
	return out;
}

}  // namespace

sim::ClipNumbers ofKind(const sim::ClipNumbers &named, const formats::AnimationSet &set, std::uint32_t kind, std::optional<std::uint32_t> still) {
	const auto place = std::ranges::find(set.kinds, kind);
	if (kind == 0 || place == set.kinds.end()) {
		return named;
	}
	const auto actions = actionsOfClips(set);
	std::size_t from = 0, most = 0;
	for (std::size_t k = 0; k < actions.size(); ++k) {
		const auto plays = static_cast<std::size_t>(std::ranges::count_if(named.numbers, [&](std::uint16_t n) { return n != 0 && actions[k].contains(n); }));
		if (plays > most) {
			from = k;
			most = plays;
		}
	}
	const auto to = static_cast<std::uint32_t>(place - set.kinds.begin());
	sim::ClipNumbers out = named;
	if (most != 0 && to != from) {
		for (std::uint16_t &number : out.numbers) {
			const auto action = actions[from].find(number);
			const auto use = action == actions[from].end() ? set.uses.end() : set.uses.find({to, action->second});
			if (use != set.uses.end() && use->second < set.records.size()) {
				number = static_cast<std::uint16_t>(set.records[use->second].clip);
			}
		}
	}
	const formats::AnimationSet::Record *stands = still ? set.find(to, *still) : nullptr;
	if (stands == nullptr) {
		return out;
	}
	// What the record plays in any style is already standing so; else its own clip.
	const auto plays = [&](std::uint16_t number) {
		return number == stands->clip || std::ranges::any_of(stands->styles, [&](const formats::AnimationSet::Style &style) {
				   return std::ranges::contains(style.choices, std::uint32_t{number}, &formats::AnimationSet::Choice::clip);
			   });
	};
	for (const sim::Clip clip : {sim::Clip::FirstStill, sim::Clip::Still}) {
		if (!plays(out[clip])) {
			out.numbers[static_cast<std::size_t>(clip)] = static_cast<std::uint16_t>(stands->clip);
		}
	}
	return out;
}

}  // namespace socom::apps
