#include "sim/combat_scatter.h"

#include <algorithm>
#include <cmath>

namespace socom::sim {

namespace {

constexpr float kDegree = rules::kHalfTurn / 180;

const formats::Firearm::Cone &coneOf(const formats::Firearm &weapon, Stance stance) {
	return weapon.cones[std::min(static_cast<std::size_t>(stance), weapon.cones.size() - 1)];
}

}  // namespace

float ConeScatter::rest(const formats::Firearm &weapon, Stance stance) const { return rules::kRestingCone * coneOf(weapon, stance).base; }

void ConeScatter::follow(const formats::Firearm &weapon, Stance stance, const Unsteady &how, Gun &gun) const {
	const formats::Firearm::Cone &cone = coneOf(weapon, stance);
	// The stick may be a little aside without it; through a scope the caller has measured it its own way.
	const float off = how.scoped ? *how.scoped : std::max(how.moving, (how.turning - rules::kSteadyTurn) / (1 - rules::kSteadyTurn));
	if (off > 0) {
		const float most = rules::kRestingCone * cone.most;
		gun.cone = std::max(gun.cone, std::min(gun.cone + rules::kConeGrowth * off * rules::kStep, most));
		gun.settle = weapon.settle;
	} else if (gun.settle > 0) {
		gun.settle = std::max(gun.settle - rules::kStep, 0.0f);
	} else {
		gun.cone -= cone.recovery * rules::kStep;
	}
	gun.cone = std::max(gun.cone, rest(weapon, stance));
}

void ConeScatter::kick(const formats::Firearm &weapon, Stance stance, Gun &gun) const {
	const formats::Firearm::Cone &cone = coneOf(weapon, stance);
	gun.cone = std::max(gun.cone, std::min(gun.cone + cone.kick * cone.kick, cone.most));
	gun.settle = weapon.settle;
}

std::array<float, 2> ConeScatter::aside(const formats::Firearm & /*weapon*/, Stance /*stance*/, const Gun &gun, std::uint64_t &random) const {
	// Anywhere in the cone, nearer its middle more often.
	const float off = std::tan(chance(random) * gun.cone / 2 * kDegree), turn = chance(random) * 2 * rules::kHalfTurn;
	return {off * std::cos(turn), off * std::sin(turn)};
}

float AccuracyScatter::rest(const formats::Firearm &weapon, Stance stance) const { return coneOf(weapon, stance).base; }

void AccuracyScatter::follow(const formats::Firearm &weapon, Stance stance, const Unsteady &how, Gun &gun) const {
	// Half of moving and 0.3 of turning, each at most 1; through a scope as without, which was not measured.
	constexpr float kMoving = 0.5f, kTurning = 0.3f;
	const formats::Firearm::Cone &cone = coneOf(weapon, stance);
	const float low = cone.base, high = std::max(cone.most, low);
	const float share = std::min(kMoving * std::clamp(how.moving, 0.0f, 1.0f) + kTurning * std::clamp(how.turning, 0.0f, 1.0f), 1.0f);
	const float target = low + (high - low) * share;
	if (gun.cone < target) {
		gun.cone = std::min(gun.cone + cone.opens * rules::kStep, target);
	} else {
		gun.cone = std::max(gun.cone - cone.recovery * rules::kStep, target);
	}
	gun.cone = std::clamp(gun.cone, low, high);
	gun.settle = 0;
}

void AccuracyScatter::kick(const formats::Firearm &weapon, Stance stance, Gun &gun) const {
	const formats::Firearm::Cone &cone = coneOf(weapon, stance);
	gun.cone = std::min(gun.cone + cone.kick, std::max(cone.most, cone.base));
}

std::array<float, 2> AccuracyScatter::aside(const formats::Firearm &weapon, Stance stance, const Gun &gun, std::uint64_t &random) const {
	// At most 13 degrees times what the weapon misses by plus what the open cone adds, each way, evenly.
	constexpr float kWidest = 13 * kDegree;
	const formats::Firearm::Cone &cone = coneOf(weapon, stance);
	const float open = cone.most > cone.base ? std::clamp((gun.cone - cone.base) / (cone.most - cone.base), 0.0f, 1.0f) : 0;
	const float accuracy = weapon.accuracy[0] + (weapon.accuracy[1] - weapon.accuracy[0]) * chance(random);
	const float most = kWidest * std::max((1 - accuracy) + weapon.wander * open, 0.0f);
	const float right = (2 * chance(random) - 1) * most, up = (2 * chance(random) - 1) * most;
	return {std::tan(right), std::tan(up)};
}

}  // namespace socom::sim
