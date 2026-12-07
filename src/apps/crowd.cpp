#include "crowd.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "clip_numbers.h"
#include "sim/ai_doors.h"
#include "sim/rules.h"

namespace socom::apps {

namespace {

// Standing up and crouching down: docs/re/gameplay-ai.md.
constexpr float kStanceTakes = 0.65f;
// docs/re/gameplay-ai.md: how those go who fight.
constexpr float kRuns = 30;  // faster than that they are shown running

// What someone plays whatever they do: of someone who was restrained and lies, who surrendered, and who fights.
std::optional<sim::Clip> onlyOf(Pose pose) {
	switch (pose) {
	case Pose::Restrained: return sim::Clip::Restrained;
	case Pose::Surrendered: return sim::Clip::Surrendered;
	case Pose::FightAhead: return sim::Clip::FightAhead;
	case Pose::FightBack: return sim::Clip::FightBack;
	default: return std::nullopt;
	}
}

// As a player's, so that the feet go as fast.
std::array<float, 2> velocityOf(Pose pose) {
	switch (pose) {
	case Pose::Running: return {0, -sim::rules::kSpeeds[0].forward};
	case Pose::Walking: return {0, -sim::rules::kTheirWalk};
	case Pose::FightAhead: return {0, -sim::rules::kFightAhead};
	case Pose::FightBack: return {0, sim::rules::kFightOtherwise};
	case Pose::FightRight: return {sim::rules::kFightOtherwise, 0};
	case Pose::FightLeft: return {-sim::rules::kFightOtherwise, 0};
	default: return {};
	}
}

Pose poseOf(const sim::Person &person, bool fall) {
	if (person.health <= 0) {
		// Until the next step, which is when it is known how they fall, they stand as they did.
		if (person.death != sim::Clip::None) {
			return Pose::Dying;
		}
		return !fall || person.stance == sim::Stance::Prone ? Pose::Lying : person.stance == sim::Stance::Crouching ? Pose::Crouching : Pose::Standing;
	}
	if (person.restrained || person.surrendered) {
		return person.restrained ? Pose::Restrained : Pose::Surrendered;
	}
	if (person.flinch != sim::Clip::None) {
		return Pose::Flinching;
	}
	if (person.act != 0 && !person.mind.going) {
		return Pose::Acting;
	}
	if (person.mind.going) {
		return poseOfGoing(person);
	}
	return person.stance == sim::Stance::Prone ? Pose::Lying : person.stance == sim::Stance::Crouching ? Pose::Crouching : Pose::Standing;
}

}  // namespace

Pose poseShown(const sim::Person &person, bool fall, bool asleepCrouch) {
	const Pose pose = poseOf(person, fall);
	return asleepCrouch && !person.woke && person.asleep && person.health > 0 && pose == Pose::Standing ? Pose::Crouching : pose;
}

sim::Clip clipBefore(sim::Clip clip) {
	for (std::size_t i = 0; i < sim::kBlown.size(); ++i) {
		if (clip == sim::kBlownDown[i] || clip == sim::kGetsUp[i]) {
			return clip == sim::kGetsUp[i] ? sim::kBlownDown[i] : sim::kBlown[i];
		}
	}
	return sim::Clip::None;
}

Pose poseOfGoing(const sim::Person &person) {
	const sim::Mind &mind = person.mind;
	if (!mind.placed || !mind.alarmed) {
		return mind.speed > kRuns ? Pose::Running : Pose::Walking;
	}
	constexpr float kQuarter = sim::rules::kHalfTurn / 4;
	const float off = std::remainder(std::atan2(mind.goal[0] - person.position[0], mind.goal[1] - person.position[2]) - person.yaw, 2 * sim::rules::kHalfTurn);
	return std::abs(off) < kQuarter ? Pose::FightAhead : std::abs(off) > 3 * kQuarter ? Pose::FightBack : off > 0 ? Pose::FightLeft : Pose::FightRight;
}

void PoseChange::step(Pose now, float seconds) {
	since = std::min(since + seconds, kDone);
	if (now != to) {
		from = to;
		to = now;
		since = 0;
	}
}

float PoseChange::share() const {
	const auto own = [](Pose pose) { return pose == Pose::Dying || pose == Pose::Flinching || pose == Pose::Acting; };
	if (own(from) || own(to)) {
		return 1;
	}
	return std::min(since / (stance() ? kStanceTakes : convert::kFade), 1.0f);
}

bool PoseChange::stance() const {
	return (from == Pose::Standing && to == Pose::Crouching) || (from == Pose::Crouching && to == Pose::Standing);
}

std::optional<float> PoseChange::intoStance(float takes) const {
	if (!stance() || since >= takes) {
		return std::nullopt;
	}
	return to == Pose::Standing ? takes - since : since;
}

std::vector<sim::Arsenal::Fall> falls(assets::Library &library) {
	constexpr std::uint32_t kRoot = 0x89ED856D;  // the node whose track says where a clip goes
	std::vector<sim::Arsenal::Fall> out;
	std::set<sim::Clip> named;
	named.insert(sim::kFalls.begin(), sim::kFalls.end());
	named.insert(sim::kFallsOfHead.begin(), sim::kFallsOfHead.end());
	named.insert(sim::kFallsCrouching.begin(), sim::kFallsCrouching.end());
	named.insert(sim::kBlown.begin(), sim::kBlown.end());
	named.insert(sim::kBlownDown.begin(), sim::kBlownDown.end());
	named.insert(sim::kGetsUp.begin(), sim::kGetsUp.end());
	named.insert({sim::kStabbedDown, sim::kRises, sim::kMateKilled});
	named.insert(sim::kOpensDoor);
	named.insert(sim::kCowers);
	named.insert(sim::kCoughs);
	named.insert(sim::kTheirReloads.begin(), sim::kTheirReloads.end());
	named.insert(sim::kFlinches.begin(), sim::kFlinches.end());
	named.insert(sim::kFallsOfLimb.begin(), sim::kFallsOfLimb.end());
	const sim::ClipNumbers numbers = clipNumbers(library.animations()).numbers;
	for (const sim::Clip which : named) {
		// What the disc lacks is not known to the simulation, which then does without it (docs/re/animations.md).
		const auto clip = numbers[which] != 0 ? library.clipOf(numbers[which]) : std::nullopt;
		if (!clip) {
			continue;
		}
		const formats::Clip &one = library.animations().clips[*clip];
		const auto track = std::ranges::find(one.tracks, kRoot, &formats::Track::bone);
		sim::Arsenal::Fall fall{which, one.seconds, {}};
		for (std::size_t i = 0; track != one.tracks.end() && i < track->positions.size(); ++i) {
			fall.path.push_back({track->positions[i][0] - track->positions[0][0], track->positions[i][2] - track->positions[0][2]});
		}
		out.push_back(std::move(fall));
	}
	return out;
}

Crowd::Crowd(assets::Library &library, std::string level, const sim::Rules &rules)
	: library_(&library), numbers_(clipNumbers(library.animations()).numbers), level_(std::move(level)), fall_(numbers_[sim::kFalls.front()] != 0 && library.clipOf(numbers_[sim::kFalls.front()]).has_value()), asleepCrouch_(rules.asleepCrouch), stills_(rules.stills) {}

std::vector<std::string> Crowd::gather(std::span<const sim::Person> people) {
	std::vector<std::string> out;
	for (const sim::Person &person : people) {
		if (!tried_.insert(person.type).second) {
			continue;
		}
		auto asset = library_->person(level_, person.type);
		if (asset) {
			const auto still = std::ranges::find(stills_, asset->kind, &sim::rules::StillOf::kind);
			const std::optional<std::uint32_t> action = still == stills_.end() ? std::nullopt : std::optional(still->action);
			types_.emplace(person.type, Character(*library_, std::move(*asset), std::nullopt, action));
		} else {
			out.push_back(asset.error().message);
		}
	}
	step(people, 0);
	return out;
}

const Character *Crowd::shownAs(std::uint32_t type, Pose pose) const {
	const auto as = others_.find(pose);
	if (pose != Pose::Standing && as == others_.end()) {
		return nullptr;
	}
	const auto &all = pose == Pose::Standing ? types_ : as->second;
	const auto found = all.find(type);
	return found == all.end() ? nullptr : &found->second;
}

void Crowd::step(std::span<const sim::Person> people, float seconds) {
	const std::size_t known = std::min(changes_.size(), people.size());
	changes_.resize(people.size());
	for (std::size_t i = 0; i < people.size(); ++i) {
		const Pose pose = poseShown(people[i], fall_, asleepCrouch_);
		if (i < known) {
			changes_[i].step(pose, seconds);
		} else {
			changes_[i] = {pose, pose, PoseChange::kDone};
		}
	}
	for (std::size_t i = 0; i < people.size(); ++i) {
		const sim::Person &person = people[i];
		const auto found = types_.find(person.type);
		const Pose pose = poseShown(people[i], fall_, asleepCrouch_);
		if (pose == Pose::Standing || pose == Pose::Dying || pose == Pose::Flinching || pose == Pose::Acting || found == types_.end()) {
			continue;
		}
		auto &shown = others_[pose];
		if (!shown.contains(person.type)) {
			assets::Asset asset = found->second.asset();
			asset.textures.clear();
			const auto only = onlyOf(pose);
			shown.emplace(person.type, Character(*library_, std::move(asset), only ? std::optional<std::uint32_t>(found->second.numbers()[*only]) : std::nullopt));
		}
	}
	for (auto &[pose, all] : others_) {
		sim::Player as;
		as.stance = pose == Pose::Lying || pose == Pose::Restrained || pose == Pose::Surrendered ? sim::Stance::Prone : pose == Pose::Running || pose == Pose::Walking ? sim::Stance::Standing : sim::Stance::Crouching;
		as.velocity = velocityOf(pose);
		for (auto &[type, character] : all) {
			character.step(as, as.velocity, seconds);
		}
	}
	for (auto &[type, character] : types_) {
		character.step({}, {}, seconds);
	}
}

std::optional<Character::Muzzle> Crowd::muzzle(const sim::Person &person) const {
	const auto found = types_.find(person.type);
	if (found == types_.end()) {
		return std::nullopt;
	}
	sim::Player at;
	at.position = person.position;
	at.yaw = person.yaw;
	const Character *low = poseOf(person, fall_) == Pose::Crouching ? shownAs(person.type, Pose::Crouching) : nullptr;
	return (low != nullptr ? *low : found->second).muzzle(at);
}

bool Crowd::inSight(const sim::Person &person, const sim::Vector &eye, float yaw, float range) {
	constexpr float kWide = 20;  // more than any body
	const float x = person.position[0] - eye[0], y = person.position[1] - eye[1], z = person.position[2] - eye[2];
	return x * x + y * y + z * z <= range * range && x * std::sin(yaw) + z * std::cos(yaw) > -kWide;
}

std::vector<Crowd::Shown> Crowd::near(std::span<const sim::Person> people, const sim::Vector &eye, float yaw, float range) const {
	std::vector<Shown> out;
	for (std::size_t i = 0; i < people.size(); ++i) {
		const sim::Person &person = people[i];
		if (!types_.contains(person.type) || !inSight(person, eye, yaw, range)) {
			continue;
		}
		const Pose pose = poseShown(people[i], fall_, asleepCrouch_);
		sim::Player at;
		at.position = person.position;
		at.yaw = person.yaw;
		if (pose == Pose::Acting) {
			const Character *from = shownAs(person.type, Pose::Standing);
			out.push_back({person.type, from->after(at, person.act, person.acted, person.acts)});
			continue;
		}
		if (pose == Pose::Flinching || pose == Pose::Dying) {
			const Character *low = person.stance == sim::Stance::Crouching ? shownAs(person.type, Pose::Crouching) : nullptr;
			const Character *from = low != nullptr ? low : shownAs(person.type, Pose::Standing);
			const sim::ClipNumbers &n = from->numbers();  // of its kind
			out.push_back({person.type, pose == Pose::Dying ? from->after(at, n[person.death], person.dying, std::nullopt, n[clipBefore(person.death)]) : from->after(at, n[person.flinch], person.flinched, person.reels, n[clipBefore(person.flinch)])});
			continue;
		}
		const Character *shown = shownAs(person.type, pose);
		if (shown == nullptr) {
			continue;
		}
		// What is shown may be newer than the last step.
		const PoseChange change = i < changes_.size() && changes_[i].to == pose ? changes_[i] : PoseChange{pose, pose, PoseChange::kDone};
		const Character *standing = shownAs(person.type, Pose::Standing);
		const std::uint32_t down = standing->numbers()[sim::Clip::FromStanding];
		// Without that clip on the disc they go over from one to the other.
		if (const auto clip = change.stance() && down != 0 ? library_->clipOf(down) : std::nullopt) {
			const auto into = change.intoStance(library_->animations().clips[*clip].seconds);
			out.push_back({person.type, into ? standing->after(at, down, *into) : shown->posed(at)});
			continue;
		}
		const Character *from = shownAs(person.type, change.from);
		out.push_back({person.type, from != nullptr ? shown->posed(at, *from, change.share()) : shown->posed(at)});
	}
	return out;
}

}  // namespace socom::apps
