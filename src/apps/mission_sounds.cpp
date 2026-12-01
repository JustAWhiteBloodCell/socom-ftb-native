#include "mission_sounds.h"

#include <algorithm>
#include <cmath>

namespace socom::apps {

namespace {

// Sorts of a weapon's effects that are sounds.
constexpr std::uint32_t kOwn = 0x149, kOthers = 0x14A, kQuiet = 0x144;
constexpr std::uint16_t kSound = 0x21;
constexpr int kDeepest = 3;
// Ours: how far apart steps are, what is a jump from one place to another, and where others are heard.
constexpr float kStride = 26, kCrawl = 14, kLeap = 20, kHearSteps = 250;
constexpr float kAbove = 6, kBelow = 6;  // of the feet, to find what they are on

// The sounds that a script begins with, and those it calls.
void gather(const formats::Program &program, std::uint32_t name, int depth, std::vector<std::uint32_t> &out) {
	constexpr std::size_t kMost = 8;
	const auto script = std::ranges::find(program.scripts, name, &formats::Script::name);
	if (depth > kDeepest || script == program.scripts.end()) {
		return;
	}
	for (const formats::Block &block : script->blocks) {
		for (const formats::Command &command : block.commands) {
			if (!block.starts || out.size() >= kMost) {
				break;
			}
			const auto symbol = [&](std::uint32_t number) { return number < script->symbols.size() ? script->symbols[number] : 0; };
			// What depends on something is left out.
			if (command.is(formats::Op::If) || command.is(formats::Op::While) || command.is(formats::Op::WaitUntil)) {
				break;
			}
			if (command.number == kSound && command.operands.size() > 1) {
				out.push_back(symbol(command.operands[1]));
			} else if (command.is(formats::Op::CallAnimation) && !command.operands.empty()) {
				gather(program, symbol(command.operands[0] >> 24), depth + 1, out);
			}
		}
	}
}

float flat(const sim::Vector &a, const sim::Vector &b) { return std::hypot(a[0] - b[0], a[2] - b[2]); }

}  // namespace

MissionSounds::MissionSounds(assets::Library::Sounds about, assets::Library::Effects effects, const formats::Program &program)
	: about_(std::move(about)), effects_(std::move(effects)) {
	for (const formats::WeaponEffect &effect : effects_.weapons.effects) {
		if ((effect.sort == formats::kEffectImpact || effect.sort == formats::kEffectBlast) && !scripts_.contains(effect.script)) {
			gather(program, effect.script, 0, scripts_[effect.script]);
		}
	}
}

std::optional<std::uint32_t> MissionSounds::shot(std::uint32_t weapon, bool own, bool quiet, float away) const {
	const auto found = std::ranges::find(effects_.weapons.weapons, weapon, &formats::WeaponEffects::Weapon::name);
	if (found == effects_.weapons.weapons.end()) {
		return std::nullopt;
	}
	const std::uint32_t sort = quiet ? kQuiet : own ? kOwn : kOthers;
	for (const std::size_t i : found->effects) {
		const formats::WeaponEffect &effect = effects_.weapons.effects[i];
		if (effect.sort == sort && (own || (away >= effect.nearest && away < effect.farthest))) {
			return effect.script;
		}
	}
	return std::nullopt;
}

std::vector<std::uint32_t> MissionSounds::ofScript(std::uint32_t weapon, std::uint32_t sort, std::uint32_t material) const {
	const auto found = std::ranges::find(effects_.weapons.weapons, weapon, &formats::WeaponEffects::Weapon::name);
	if (found == effects_.weapons.weapons.end()) {
		return {};
	}
	for (const std::size_t i : found->effects) {
		const formats::WeaponEffect &effect = effects_.weapons.effects[i];
		if (effect.sort == sort && effect.material == material) {
			const auto sounds = scripts_.find(effect.script);
			if (sounds != scripts_.end() && !sounds->second.empty()) {
				return sounds->second;
			}
		}
	}
	return {};
}

std::vector<std::uint32_t> MissionSounds::strike(std::uint32_t weapon, std::uint32_t material) const {
	return material < effects_.materials.size() ? ofScript(weapon, formats::kEffectImpact, effects_.materials[material]) : std::vector<std::uint32_t>{};
}

std::vector<std::uint32_t> MissionSounds::blast(std::uint32_t weapon) const { return ofScript(weapon, formats::kEffectBlast, 0); }

const formats::StepSounds *MissionSounds::under(const sim::Ground &ground, const sim::Vector &feet) const {
	const auto struck = ground.struck({feet[0], feet[1] + kAbove, feet[2]}, {feet[0], feet[1] - kBelow, feet[2]});
	return struck && struck->material < about_.steps.size() ? &about_.steps[struck->material] : nullptr;
}

std::uint32_t MissionSounds::walk(Walker &walker, const sim::Ground &ground, const sim::Vector &feet, sim::Stance stance) const {
	const float by = walker.known ? flat(walker.at, feet) : 0;
	walker.at = feet;
	walker.known = true;
	walker.gone = by < kLeap ? walker.gone + by : 0;
	if (walker.gone < (stance == sim::Stance::Prone ? kCrawl : kStride)) {
		return 0;
	}
	walker.gone = 0;
	const formats::StepSounds *steps = under(ground, feet);
	return steps == nullptr ? 0 : stance == sim::Stance::Prone ? steps->crawl : stance == sim::Stance::Crouching ? steps->sneak : steps->run;
}

std::vector<MissionSounds::Sound> MissionSounds::moved(const sim::Ground &ground, const sim::State &state, std::uint32_t weapon) {
	std::vector<Sound> out;
	const auto add = [&](std::uint32_t name, const std::optional<sim::Vector> &at) {
		if (name != 0) {
			out.push_back({name, at});
		}
	};
	const sim::Player &player = state.player;
	if (player.grounded) {
		add(walk(player_, ground, player.position, player.stance), {});
	}
	if (player.grounded && !grounded_) {
		const formats::StepSounds *steps = under(ground, player.position);
		add(steps == nullptr ? 0 : steps->land, {});
	}
	grounded_ = player.grounded;
	if (player.gun.reload > reload_) {
		const auto found = about_.reloads.find(weapon);
		add(found == about_.reloads.end() ? 0 : found->second, {});
	}
	reload_ = player.gun.reload;
	people_.resize(state.people.size());
	for (std::size_t i = 0; i < people_.size(); ++i) {
		const sim::Person &person = state.people[i];
		if (!person.asleep && person.health > 0 && flat(person.position, player.position) < kHearSteps) {
			add(walk(people_[i], ground, person.position, person.stance), person.position);
		} else {
			people_[i] = {};
		}
	}
	return out;
}

void MissionSounds::clear() {
	player_ = {};
	people_.clear();
	grounded_ = true;
	reload_ = 0;
}

}  // namespace socom::apps
