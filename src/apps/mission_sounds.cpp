#include "mission_sounds.h"

#include <algorithm>
#include <utility>
#include <cmath>

#include "formats/names.h"
#include "sim/rules.h"

namespace socom::apps {

namespace {

// Sorts of a weapon's effects that are sounds.
constexpr std::uint32_t kOwn = 0x149, kOthers = 0x14A, kQuiet = 0x144, kBounce = 0x200;
// Seen when the player is hit, as the first of the bank of characters.
constexpr std::uint32_t kPain = 0x4EDC31B0;
constexpr std::uint16_t kSound = 0x21;
constexpr int kDeepest = 3;
// Seconds between steps, upright or crouched and crawling, as long as one moves (docs/re/sound-list.md). Ours: what is a jump from one place to
// another, how little is no moving, and where others are heard.
constexpr float kStride = 0.30F, kCrawl = 0.78F, kLeap = 20, kStill = 0.05F, kHearSteps = 250;
constexpr float kFast = 3;  // up, after it came down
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

std::uint32_t MissionSounds::intoBody() { return formats::nameHash(".BUL_INTO_BODY"); }

std::uint32_t MissionSounds::death(std::uint32_t type) const {
	const auto found = about_.voices.find(type);
	return found == about_.voices.end() ? 0 : found->second.death();
}

std::uint32_t MissionSounds::bounce(std::uint32_t weapon, std::uint32_t material) const {
	const auto found = std::ranges::find(effects_.weapons.weapons, weapon, &formats::WeaponEffects::Weapon::name);
	if (found == effects_.weapons.weapons.end() || material >= effects_.materials.size()) {
		return 0;
	}
	for (const std::size_t i : found->effects) {
		const formats::WeaponEffect &effect = effects_.weapons.effects[i];
		if (effect.sort == kBounce && effect.material == effects_.materials[material]) {
			return effect.script;
		}
	}
	return 0;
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
	walker.gone = by < kLeap && by > kStill ? walker.gone + sim::rules::kStep : 0;
	if (walker.gone < (stance == sim::Stance::Prone ? kCrawl : kStride)) {
		return 0;
	}
	walker.gone = 0;
	const formats::StepSounds *steps = under(ground, feet);
	return steps == nullptr ? 0 : stance == sim::Stance::Prone ? steps->crawl : stance == sim::Stance::Crouching ? steps->sneak : steps->run;
}

std::vector<MissionSounds::Sound> MissionSounds::moved(const sim::Ground &ground, const sim::State &state, std::uint32_t weapon, std::span<const std::uint32_t> thrown) {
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
		// One that hurts is heard as bones, and not as the material (docs/re/sound-list.md).
		const formats::StepSounds *steps = under(ground, player.position);
		add(known_ && player.health < health_ ? formats::nameHash(".BONE_BRK_1") : steps == nullptr ? 0 : steps->land, {});
	}
	grounded_ = player.grounded;
	if (player.gun.reload > reload_) {
		const auto found = about_.reloads.find(weapon);
		add(found == about_.reloads.end() ? 0 : found->second, {});
	}
	reload_ = player.gun.reload;
	// The player is hit, throws and plants.
	const bool aiming = player.throwing > 0, planting = player.acting == sim::Act::Charge && act_ != sim::Act::Charge;
	if (known_ && player.health < health_) {
		add(player.health > 0 ? kPain : death(about_.player), {});
	}
	if (known_ && aiming && !aiming_) {
		add(formats::nameHash(".GREN_PIN_PULL1"), {});
	}
	if (known_ && state.thrown.size() > flying_.size() && state.thrown.back().sort < sim::kFired) {
		add(formats::nameHash(".THROW_OBJECT"), {});
	}
	if (known_ && planting) {
		add(formats::nameHash(".PLACE_CHARGE"), {});
	}
	health_ = player.health;
	aiming_ = aiming;
	act_ = player.acting;
	// What came down goes up again. Those that went off are gone from the list, so no more than the places that both have are compared.
	if (state.thrown.size() == flying_.size()) {
		for (std::size_t i = 0; i < flying_.size(); ++i) {
			const sim::Thrown &one = state.thrown[i];
			if (flying_[i].up < 0 && one.velocity[1] > kFast && one.sort < thrown.size()) {
				const auto struck = ground.struck({one.position[0], one.position[1] + kAbove, one.position[2]}, {one.position[0], one.position[1] - kBelow, one.position[2]});
				add(struck ? bounce(thrown[one.sort], struck->material) : 0, one.position);
			}
		}
	}
	flying_.clear();
	for (const sim::Thrown &one : state.thrown) {
		flying_.push_back({one.position, one.velocity[1]});
	}
	known_ = true;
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

MissionSounds::Change MissionSounds::ambience(const sim::Ground &ground, const sim::State &state) {
	constexpr float kAbove = 1;
	const sim::Vector &at = state.player.position;
	const auto under = ground.support(at[0], at[2], at[1] + kAbove);
	const std::size_t number = under ? under->ambience : 0;
	const std::uint32_t loop = number > 0 && number < about_.ambience.size() ? about_.ambience[number] : 0;
	if (loop == 0 || loop == ambience_) {
		return {};
	}
	return {std::exchange(ambience_, loop), loop};
}

void MissionSounds::clear() {
	ambience_ = 0;
	player_ = {};
	people_.clear();
	grounded_ = true;
	reload_ = 0;
	known_ = false;
	aiming_ = false;
	act_ = sim::Act::None;
	flying_.clear();
}

}  // namespace socom::apps
