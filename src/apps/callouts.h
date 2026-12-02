#pragma once

#include <array>
#include <map>
#include <optional>
#include <vector>

#include "formats/sound_list.h"
#include "sim/ai.h"
#include "sim/ground.h"
#include "sim/simulation.h"

namespace socom::apps {

// What people say of themselves and of each other as things happen. It reads the state and changes nothing in it. docs/re/sound-list.md
class Callouts {
public:
	// voices: by types of character.
	explicit Callouts(std::map<std::uint32_t, formats::Voice> voices) : voices_(std::move(voices)) {}

	struct Said {
		std::uint32_t name = 0;
		std::optional<sim::Vector> at;
		bool operator==(const Said &) const = default;
	};
	// Since the step before. teammate: their name, or 0.
	[[nodiscard]] std::vector<Said> heard(const sim::Ground &ground, const sim::State &state, std::uint32_t teammate);
	// What the teammate answers an order with, if they do.
	[[nodiscard]] std::optional<Said> ordered(const sim::State &state, std::uint32_t teammate, sim::Order order);
	// Forgets the step before, as of a state that is loaded.
	void clear();

private:
	using Voice = formats::Voice;
	struct Known {
		float points = 0;  // of health and of all parts
		bool alive = false, alarmed = false, startled = false, sighted = false, sent = false;
	};
	// Says it, unless it was said a short while ago, or chance is against it.
	void say(const sim::Person &person, std::size_t what, float chance, std::vector<Said> &out);
	[[nodiscard]] bool sees(const sim::Ground &ground, const sim::Person &person, const sim::Person &other) const;

	std::map<std::uint32_t, Voice> voices_;
	std::array<std::optional<std::uint64_t>, std::tuple_size_v<decltype(Voice::sounds)>> said_;  // in which step
	std::vector<Known> known_;
	std::vector<std::uint32_t> shouted_;  // groups of those who have told of the player's side
	sim::Act acting_ = sim::Act::None;  // the player's, in the step before
	std::uint64_t steps_ = 0;
	std::size_t next_ = 0;
	std::uint32_t random_ = 1;
};

}  // namespace socom::apps
