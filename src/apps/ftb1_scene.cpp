#include "ftb1_scene.h"

#include <bit>
#include <cmath>

namespace socom::apps {

namespace {

// Shared numbers of commands that are Fireteam Bravo 1's alone in what they do, or not named in formats::Op.
constexpr std::uint16_t kFade = 0x4A;  // an object's colour towards another over some seconds
constexpr std::uint32_t kStepsPerSecond = 60;

}  // namespace

class Ftb1Scene::Machine final : public script::Machine {
public:
	explicit Machine(Ftb1Scene &scene) : scene_(scene) {}

	Done run(script::State &, const formats::Script &script, const formats::Command &command) override {
		const auto &operands = command.operands;
		if (command.is(formats::Op::Active) && !operands.empty()) {
			// The high half is the place of the object among the script's, whose first is the scene itself; the low half 1 shows it and 0 hides it.
			const std::size_t object = operands[0] >> 16;
			const auto found = object < script.objects.size() ? scene_.objects_.find(script.objects[object]) : scene_.objects_.end();
			if (found == scene_.objects_.end()) {
				++scene_.asked_.objects;
			} else {
				found->second.shown = (operands[0] & 0xFFFF) != 0;
			}
			return Done::Yes;
		}
		if (command.number == kFade && operands.size() > 2) {
			// Its colours are not drawn yet; it takes its time, as the scripts after it wait for it.
			const float seconds = std::bit_cast<float>(operands[2]);
			pause = std::isfinite(seconds) && seconds > 0 && seconds < 60 ? static_cast<std::uint32_t>(std::lround(seconds * kStepsPerSecond)) : 0;
			++scene_.asked_.commands[command.number];
			return Done::Yes;
		}
		if (command.is(formats::Op::Program) && !operands.empty()) {
			const std::size_t name = operands[0];
			++scene_.asked_.requests[name < script.symbols.size() ? script.symbols[name] : 0];
			return Done::Yes;
		}
		++scene_.asked_.commands[command.number];
		return Done::Yes;
	}

	bool test(script::State &, const formats::Script &, const formats::Command &command) override {
		++scene_.asked_.commands[command.number];
		return false;
	}

private:
	Ftb1Scene &scene_;
};

Ftb1Scene::Ftb1Scene(const formats::Program &program, std::map<std::uint32_t, formats::Apart> objects, std::span<const std::pair<std::uint32_t, std::uint32_t>> variables)
	: program_(program), objects_(std::move(objects)) {
	for (const auto &[name, value] : variables) {
		state_.set(name, value);
	}
	script::Runner(program_).load(state_);
}

bool Ftb1Scene::open(std::span<const std::uint32_t> scripts) {
	bool all = true;
	for (const std::uint32_t name : scripts) {
		all = script::Runner(program_).start(state_, name) && all;
	}
	return all;
}

void Ftb1Scene::step() {
	Machine machine(*this);
	script::Runner(program_).step(state_, machine);
}

bool Ftb1Scene::shown(std::uint32_t object) const {
	// Each object is above fewer than all of them, so this ends.
	for (std::size_t left = objects_.size() + 1; object != 0 && left != 0; --left) {
		const auto found = objects_.find(object);
		if (found == objects_.end()) {
			return true;
		}
		if (!found->second.shown) {
			return false;
		}
		object = found->second.above;
	}
	return true;
}

}  // namespace socom::apps
