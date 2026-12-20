#include "sim/action.h"

#include <algorithm>
#include <cmath>

#include "sim/combat.h"
#include "sim/rules.h"

namespace socom::sim {

namespace {

constexpr std::uint32_t kTake = 2, kRestrain = 3, kPickUp = 5, kPhotograph = 6, kPutOut = 7, kDemolish = 8;

// Those of way 11 with the mark are for charges. docs/re/actions.md
bool forSatchel(const formats::Usable &one) { return one.satchel && one.how == 2; }

float dot(const Vector &a, const Vector &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Vector minus(const Vector &a, const Vector &b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }

// How far something is ahead of the player and to the right, along the ground, and up from the feet.
struct Seen {
	float ahead = 0, right = 0, up = 0;
	float away() const { return std::hypot(ahead, right); }
};

Seen seen(const Player &player, const Vector &at) {
	const Vector d = minus(at, player.position);
	const float s = std::sin(player.yaw), c = std::cos(player.yaw);
	return {d[0] * s + d[2] * c, -d[0] * c + d[2] * s, d[1]};
}

// Where the node of a task is that is still to be done here.
const Vector *placeOf(const Story &story, const State &state, std::size_t number) {
	const formats::Mission::Task &task = story.mission.tasks[number];
	if (!state.scripts.variables.contains(task.variable) || value(state, task.variable) != 0 || std::ranges::contains(state.handled, static_cast<std::uint32_t>(number)) ||
		std::ranges::contains(state.charges, static_cast<std::uint32_t>(number), &Charge::task)) {
		return nullptr;
	}
	if (!possible(story, state, number)) {
		return nullptr;
	}
	const auto found = story.places.find(task.node);
	return found == story.places.end() ? nullptr : &found->second;
}

// Who is to be found is no fighter, whatever side they are put on.
bool isFighter(const Story &story, const Person &person) {
	return (person.side & (kFriend | kEnemy)) == kEnemy && std::ranges::none_of(story.mission.tasks, [&](const formats::Mission::Task &task) { return person.group != kNoGroup && task.kind == kRestrain && task.group == person.group; });
}

bool toBeStruck(const Story &story, const Person &person) { return person.health > 0 && !person.restrained && !person.surrendered && isFighter(story, person); }

bool toBeRestrained(const Story &story, const Person &person) {
	// Or who surrendered, or a friend with a name, whom a script may wait for.
	const bool friendly = person.group == kNoGroup && person.name != story.teammate && (person.side & kFriend) != 0;
	return person.health > 0 && !person.restrained && !toBeStruck(story, person) && (friendly || person.surrendered || (person.group != kNoGroup && std::ranges::any_of(story.mission.tasks, [&](const formats::Mission::Task &task) {
			   return (task.kind == kTake || task.kind == kRestrain) && task.group == person.group;
		   })));
}

// Whoever of the player's side or of nobody's lies there, however that came: those are the ones that the game offered it for.
bool toBeHealed(const Person &person) {
	return person.health <= 0 && (person.side & kFriend) != 0;
}

// The first of some kind that is near enough, by how far it is.
template <typename Near>
Offer nearest(const Story &story, const State &state, std::uint32_t kind, Act act, const Near &near) {
	Offer out;
	float best = 0;
	for (std::size_t i = 0; i < story.mission.tasks.size(); ++i) {
		const bool satchel = std::ranges::any_of(story.usables, [&](const formats::Usable &one) { return forSatchel(one) && one.node == story.mission.tasks[i].node; });
		const Vector *place = story.mission.tasks[i].kind == kind && !satchel ? placeOf(story, state, i) : nullptr;
		if (place == nullptr) {
			continue;
		}
		const Seen at = seen(state.player, *place);
		if (near(at, *place) && (out.act == Act::None || at.away() < best)) {
			best = at.away();
			out = {act, static_cast<std::uint32_t>(i)};
		}
	}
	return out;
}

// Whether that is what the crosshair is on.
bool isOn(const std::optional<Aimed> &aimed, const formats::Usable &one) { return aimed && aimed->node != 0 && (aimed->node == one.node || aimed->node == one.seen); }

// Where a satchel can be planted now. What scripts are about is not possible as long as its variable is not 0; of tasks see above.
bool takesSatchel(const Story &story, const State &state, const formats::Usable &one) {
	if (!forSatchel(one) || value(state, one.variable) != 0 || std::ranges::contains(state.satchels, one.node, &Satchel::node)) {
		return false;
	}
	const auto task = std::ranges::find(story.mission.tasks, one.node, &formats::Mission::Task::node);
	return task == story.mission.tasks.end() || placeOf(story, state, static_cast<std::size_t>(task - story.mission.tasks.begin())) != nullptr;
}

Offer toPlant(const Ground &ground, const Story &story, const State &state) {
	const auto aimed = aimedAt(ground, state.player, 2 * rules::kDoorReach);
	const float away = aimed ? std::hypot(aimed->at[0] - state.player.position[0], aimed->at[2] - state.player.position[2]) : 0;
	for (std::size_t i = 0; i < story.usables.size(); ++i) {
		const formats::Usable &one = story.usables[i];
		if (isOn(aimed, one) && away <= rules::kDoorReach && takesSatchel(story, state, one)) {
			return {Act::Use, static_cast<std::uint32_t>(i)};
		}
	}
	// What the crosshair cannot be on.
	for (std::size_t i = 0; i < story.usables.size(); ++i) {
		const formats::Usable &one = story.usables[i];
		const auto place = story.places.find(one.node);
		if (ground.has(one.node) || ground.has(one.seen) || place == story.places.end() || !takesSatchel(story, state, one)) {
			continue;
		}
		const Seen at = seen(state.player, place->second);
		if (at.ahead >= 0 && at.away() <= one.radius && std::abs(at.right - rules::kEyeRight) <= rules::kChargeAside && std::abs(at.up) <= rules::kReachUp) {
			return {Act::Use, static_cast<std::uint32_t>(i)};
		}
	}
	return {};
}

// What is used once, by those of some side. A task may be about it; then it has to be possible.
bool toBeUsed(const Story &story, const State &state, const formats::Usable &one, std::uint32_t side) {
	if ((one.how != 0 && one.how != 2) || forSatchel(one) || value(state, one.variable) != 0 || (one.sides & side) == 0) {
		return false;
	}
	const auto task = std::ranges::find(story.mission.tasks, one.node, &formats::Mission::Task::node);
	return task == story.mission.tasks.end() || (task->kind == kPutOut && placeOf(story, state, static_cast<std::size_t>(task - story.mission.tasks.begin())) != nullptr);
}

// Doors can be used again. What nobody can look at is none.
bool isDoor(const Ground &ground, const formats::Usable &one) { return one.how == 0 && one.script != 0 && ground.has(one.node); }

// What is nobody's task, but a script's matter.
Offer toUse(const Ground &ground, const Story &story, const State &state) {
	const auto aimed = aimedAt(ground, state.player, 2 * rules::kDoorReach);
	if (aimed && aimed->node != 0 && std::hypot(aimed->at[0] - state.player.position[0], aimed->at[2] - state.player.position[2]) <= rules::kDoorReach) {
		for (std::size_t i = 0; i < story.usables.size(); ++i) {
			const formats::Usable &one = story.usables[i];
			if (one.node == aimed->node && isDoor(ground, one) && value(state, one.variable) <= 1) {
				return {Act::Use, static_cast<std::uint32_t>(i)};
			}
		}
	}
	Offer out;
	float best = 0;
	for (std::size_t i = 0; i < story.usables.size(); ++i) {
		const formats::Usable &one = story.usables[i];
		const auto place = story.places.find(one.node);
		if (isDoor(ground, one) || place == story.places.end() || !toBeUsed(story, state, one, kPlayerSide)) {
			continue;
		}
		const Seen at = seen(state.player, place->second);
		const bool inReach = at.ahead >= 0 && at.away() <= one.radius && std::abs(at.right - rules::kPickRight) <= rules::kPickAside && std::abs(at.up) <= (one.height >= 0 ? one.height : rules::kReachUp);
		if (inReach && (out.act == Act::None || at.away() < best)) {
			best = at.away();
			out = {Act::Use, static_cast<std::uint32_t>(i)};
		}
	}
	return out;
}

// That an object has had done to it what can be.
void done(const Story &story, State &state, std::uint32_t task) {
	const std::uint32_t node = task < story.mission.tasks.size() ? story.mission.tasks[task].node : 0;
	for (const formats::Usable &one : story.usables) {
		if (node != 0 && one.node == node) {
			state.scripts.set(one.variable, 1);
		}
	}
}

// What is begun when a satchel is planted at a node: its script.
void begins(const Story &story, State &state, std::uint32_t node) {
	const auto usable = std::ranges::find(story.usables, node, &formats::Usable::node);
	if (usable != story.usables.end() && usable->script != 0) {
		use(story, state, static_cast<std::size_t>(usable - story.usables.begin()));
	}
}

// And when it goes off: a task is done, and what has no script is used.
void blow(const Story &story, State &state, std::uint32_t node) {
	const auto task = std::ranges::find(story.mission.tasks, node, &formats::Mission::Task::node);
	const auto usable = std::ranges::find(story.usables, node, &formats::Usable::node);
	if (task != story.mission.tasks.end() && task->kind == kDemolish) {
		const auto number = static_cast<std::uint32_t>(task - story.mission.tasks.begin());
		if (state.handled.size() < kMostHandled) {
			state.handled.push_back(number);
			done(story, state, number);
		}
	} else if (usable != story.usables.end() && usable->script == 0) {
		use(story, state, static_cast<std::size_t>(usable - story.usables.begin()));
	}
}

Offer toPhotograph(const Ground &ground, const Story &story, const State &state) {
	const Player &player = state.player;
	const Vector eye = eyeOf(player, eyeHeight(player));
	return nearest(story, state, kPhotograph, Act::Photo, [&](const Seen &, const Vector &place) {
		const Vector to = minus(place, eye);
		const float along = std::hypot(to[0], to[2]);
		const float aside = std::remainder(std::atan2(to[0], to[2]) - player.yaw, 2 * rules::kHalfTurn), up = std::atan2(to[1], along) - player.pitch;
		const float away = std::sqrt(dot(to, to));
		// A picture is on a wall, so the last of the way does not count.
		const Vector head{player.position[0], player.position[1] + eyeHeight(player), player.position[2]};
		return away <= rules::kPhotoRange && std::abs(aside) <= rules::kPhotoAside && std::abs(up) <= rules::kPhotoUp && ground.open(head, place) >= 1 - rules::kPhotoDepth / std::max(away, rules::kPhotoDepth);
	});
}

// The knife, or the butt of what is held. Who has got away is missed.
void hit(const Story &story, State &state, std::uint32_t which) {
	if (which >= state.people.size() || !toBeStruck(story, state.people[which])) {
		return;
	}
	Person &person = state.people[which];
	const bool stab = state.player.acting == Act::Stab;
	if (seen(state.player, person.position).away() > (stab ? rules::kStabReach : rules::kStrikeReach)) {
		return;
	}
	if (stab) {
		// docs/re/gameplay-stats.md: a knife is only for who has not noticed, so each is a stealthy close-quarters kill. That it is a kill and
		// of close quarters as well is ours.
		if (person.health > 0) {
			for (std::uint16_t *counter : {&state.tally.kills, &state.tally.cqbKills, &state.tally.stealthCqbKills}) {
				*counter = static_cast<std::uint16_t>(std::min<int>(*counter + 1, UINT16_MAX));
			}
		}
		// The two clips are made to be played from one place, the same way.
		person.health = 0;
		person.death = kStabbedDown;
		person.dying = 0;
		state.player.position[0] = person.position[0];
		state.player.position[2] = person.position[2];
		state.player.yaw = std::fmod(person.yaw + 2 * rules::kHalfTurn, 2 * rules::kHalfTurn);
		return;
	}
	throwBack(person, state.player.position);
	person.reels = std::max(person.reels, rules::kStruck);
	person.flinch = Clip::None;
	person.flinched = 0;
	person.mind.alarmed = true;
	person.blows = static_cast<std::uint8_t>(std::min<int>(person.blows + 1, rules::kBlowsToGiveUp));
}

void finish(const Story &story, State &state) {
	const std::uint32_t which = state.player.actingOn;
	switch (state.player.acting) {
	case Act::Restrain:
		if (which < state.people.size() && state.people[which].health > 0) {
			Person &person = state.people[which];
			// docs/re/gameplay-stats.md: one more captured, of enemies (likely).
			if (!person.restrained && (person.side & kEnemy) != 0 && (person.side & kFriend) == 0) {
				state.tally.captured = static_cast<std::uint16_t>(std::min<int>(state.tally.captured + 1, UINT16_MAX));
			}
			person.restrained = true;
		}
		break;
	// What these do is done before they are over.
	case Act::Heal:
	case Act::Strike:
	case Act::Stab: break;
	case Act::Charge:
		if (which < story.mission.tasks.size() && state.charges.size() < kMostCharges) {
			state.charges.push_back({which, rules::kCharge});
		}
		break;
	case Act::Intel:
	case Act::Photo:
		if (state.handled.size() < kMostHandled) {
			state.handled.push_back(which);
			done(story, state, which);
		}
		break;
	case Act::Use:
		if (which < story.usables.size() && forSatchel(story.usables[which])) {
			if (state.satchels.size() < kMostSatchels) {
				state.satchels.push_back({story.usables[which].node, state.player.position, rules::kSatchel});
				state.player.satchel = false;
			}
			break;
		}
		use(story, state, which);
		break;
	case Act::Mine: {
		Player &player = state.player;
		if (player.mines > 0 && state.mines.size() < kMostMines) {
			state.mines.push_back({player.position, player.yaw});
			--player.mines;
		}
		// docs/re/weapons.md: after the last it stays in the hands, none left, until something else is chosen.
		break;
	}
	case Act::None: break;
	}
	state.player.acting = Act::None;
}

float takes(const Ground &ground, const Rules &r, const Story &story, const Offer &offer) {
	switch (offer.act) {
	case Act::Restrain: return rules::kRestraining;
	case Act::Strike: return rules::kStriking;
	case Act::Stab: return rules::kStabbing;
	case Act::Heal: return rules::kHealing;
	case Act::Charge: return rules::kPlanting;
	case Act::Intel: return rules::kPicking;
	case Act::Use: return forSatchel(story.usables[offer.which]) ? rules::kMatePlants : isDoor(ground, story.usables[offer.which]) ? r.opening : rules::kPicking;
	default: return 0;
	}
}

}  // namespace

bool possible(const Story &story, const State &state, std::size_t task) {
	bool any = false, now = false;
	for (const formats::Mission::Objective &objective : story.mission.objectives) {
		if (std::ranges::any_of(objective.sets, [&](const std::vector<std::size_t> &set) { return std::ranges::contains(set, task); })) {
			any = true;
			now = now || objective.possible == 0 || value(state, objective.possible) == 1;
		}
	}
	return !any || now;
}

Offer offered(const Ground &ground, const Rules &r, const Story &story, const State &state) {
	const Player &player = state.player;
	if (player.health <= 0 || player.acting != Act::None || !player.grounded) {
		return {};
	}
	if (player.binoculars) {
		return toPhotograph(ground, story, state);
	}
	Offer out;
	float best = rules::kRestrainReach;
	for (std::size_t i = 0; i < state.people.size(); ++i) {
		const Person &person = state.people[i];
		const Seen at = seen(player, person.position);
		const float off = std::abs(std::atan2(at.right, at.ahead));
		if (toBeRestrained(story, person) && std::hypot(at.away(), at.up) <= best && off <= rules::kRestrainAngle) {
			best = std::hypot(at.away(), at.up);
			out = {Act::Restrain, static_cast<std::uint32_t>(i)};
		}
	}
	if (out.act != Act::None) {
		return out;
	}
	best = rules::kStrikeReach;
	for (std::size_t i = 0; i < state.people.size(); ++i) {
		const Person &person = state.people[i];
		const Seen at = seen(player, person.position);
		const bool near = std::abs(at.up) <= rules::kReachUp && std::abs(std::atan2(at.right, at.ahead)) <= rules::kRestrainAngle;
		if (near && at.away() <= best && toBeStruck(story, person) && (person.mind.alarmed || at.away() <= rules::kStabReach)) {
			best = at.away();
			out = {person.mind.alarmed ? Act::Strike : Act::Stab, static_cast<std::uint32_t>(i)};
		}
	}
	if (out.act != Act::None) {
		return out;
	}
	best = rules::kHealReach;
	for (std::size_t i = 0; i < state.people.size(); ++i) {
		const Seen at = seen(player, state.people[i].position);
		// A game without helping up kills its teammate (Rules::mateWaits).
		const bool killed = r.mateWaits <= 0 && story.teammate != 0 && state.people[i].name == story.teammate;
		if (toBeHealed(state.people[i]) && !killed && at.away() <= best && std::abs(at.up) <= rules::kReachUp && std::abs(std::atan2(at.right, at.ahead)) <= rules::kRestrainAngle) {
			best = at.away();
			out = {Act::Heal, static_cast<std::uint32_t>(i)};
		}
	}
	if (out.act != Act::None) {
		return out;
	}
	out = nearest(story, state, kPickUp, Act::Intel, [](const Seen &at, const Vector &) {
		return at.ahead >= 0 && at.ahead <= rules::kPickReach && std::abs(at.right - rules::kPickRight) <= rules::kPickAside && std::abs(at.up) <= rules::kReachUp;
	});
	if (out.act != Act::None) {
		return out;
	}
	out = toPlant(ground, story, state);
	if (out.act != Act::None) {
		return out;
	}
	out = toUse(ground, story, state);
	if (out.act != Act::None) {
		return out;
	}
	out = nearest(story, state, kDemolish, Act::Charge, [](const Seen &at, const Vector &) {
		return at.ahead > 0 && at.away() <= rules::kChargeReach && std::abs(at.right - rules::kEyeRight) <= rules::kChargeAside && std::abs(at.up) <= rules::kReachUp;
	});
	if (out.act != Act::None) {
		return out;
	}
	const auto mate = story.teammate == 0 ? state.people.end() : std::ranges::find(state.people, story.teammate, &Person::name);
	if (mate != state.people.end() && mate->health > 0 && mate->health < 1) {
		const Seen at = seen(player, mate->position);
		if (at.away() <= rules::kHealReach && std::abs(at.up) <= rules::kReachUp && std::abs(std::atan2(at.right, at.ahead)) <= rules::kRestrainAngle) {
			return {Act::Heal, static_cast<std::uint32_t>(mate - state.people.begin())};
		}
	}
	return {};
}

void heal(State &state, std::size_t person) {
	constexpr std::uint32_t kHealedSoFar = 0xCE55F006;  // the game's own count
	if (person >= state.people.size()) {
		return;
	}
	Person &one = state.people[person];
	const bool mate = (one.side & kMateSide) == kMateSide;
	if (one.health > 0) {
		one.health = mate ? std::max(one.health, 1.0f) : one.health;
		return;
	}
	one.health = rules::kHealed;
	state.scripts.set(kHealedSoFar, value(state, kHealedSoFar) + 1);
	if (mate) {
		// Gets up, and the mission is not lost for it.
		state.mateDown = 0;
		one.flinch = kRises;
		one.flinched = 0;
		one.reels = rules::kRisen;
	}
}

std::uint32_t plantable(const Ground &ground, const Story &story, const State &state) {
	const auto aimed = aimedAt(ground, state.player, rules::kSentFarthest);
	const auto possible = [&](const formats::Usable &one) { return takesSatchel(story, state, one) || (one.how == 2 && one.script != 0 && toBeUsed(story, state, one, kMateSide)); };
	const auto found = std::ranges::find_if(story.usables, [&](const formats::Usable &one) { return isOn(aimed, one) && possible(one); });
	if (found != story.usables.end()) {
		return found->node;
	}
	// What the crosshair cannot be on, as for planting: FTB1's generator is the level's own polygons (actions.md, FTB1's ways).
	for (const formats::Usable &one : story.usables) {
		const auto place = story.places.find(one.node);
		if (ground.has(one.node) || ground.has(one.seen) || place == story.places.end() || !possible(one)) {
			continue;
		}
		const Seen at = seen(state.player, place->second);
		if (at.ahead >= 0 && at.away() <= one.radius && std::abs(at.right - rules::kEyeRight) <= rules::kChargeAside && std::abs(at.up) <= rules::kReachUp) {
			return one.node;
		}
	}
	return 0;
}

std::set<std::uint32_t> findable(const formats::Mission &mission) {
	std::set<std::uint32_t> out;
	for (const formats::Mission::Task &task : mission.tasks) {
		if ((task.kind == kPickUp || task.kind == kPhotograph) && task.node != 0) {
			out.insert(task.node);
		}
	}
	return out;
}

std::set<std::uint32_t> gone(const Story &story, const State &state) {
	std::set<std::uint32_t> out;
	for (std::size_t i = 0; i < story.mission.tasks.size(); ++i) {
		const formats::Mission::Task &task = story.mission.tasks[i];
		if (task.kind != kPickUp && task.kind != kPhotograph) {
			continue;
		}
		// A picture stays when it was photographed.
		const bool taken = task.kind == kPickUp && std::ranges::contains(state.handled, static_cast<std::uint32_t>(i));
		if (taken || !state.scripts.variables.contains(task.variable)) {
			out.insert(task.node);
		}
	}
	return out;
}

// Through the binoculars, for as long as the button is held: a strike, or a drop, each with its own bar and time.
void call(const Ground &ground, const Story &story, State &state, bool held, bool drop) {
	Called &called = state.called;
	Player &player = state.player;
	float &bar = drop ? called.dropHeld : called.held;
	if (bar < 0) {
		bar = std::min(bar + rules::kStep, 0.0f);
		return;
	}
	const bool left = drop ? called.drops > 0 && called.dropping < 0 && !called.supplying : called.strikes > 0 && strikeOf(story).has_value();
	const auto aimed = held && player.binoculars && player.health > 0 && left ? aimedAt(ground, player, rules::kCallReach) : std::nullopt;
	if (!aimed || !underSky(story, aimed->at)) {
		bar = 0;
		return;
	}
	bar += rules::kStep;
	if (bar >= rules::kCalling) {
		bar = -rules::kCallsAgain;
		player.binoculars = player.freeLook = false;
		if (drop) {
			--called.drops;
			callDrop(state, aimed->at);
		} else {
			--called.strikes;
			callStrike(story, state, aimed->at);
		}
	}
}

void act(const Ground &ground, const Rules &r, const Story &story, State &state, const Input &raw) {
	Player &player = state.player;
	for (Charge &charge : state.charges) {
		charge.left -= rules::kStep;
		if (charge.left <= 0 && charge.task < story.mission.tasks.size() && state.handled.size() < kMostHandled) {
			state.handled.push_back(charge.task);
			done(story, state, charge.task);
		}
	}
	std::erase_if(state.charges, [](const Charge &charge) { return charge.left <= 0; });

	for (Satchel &satchel : state.satchels) {
		// Since the step before.
		if (satchel.left == rules::kSatchel) {
			// What the teammate only uses has that done to it now, its script running for the teammate (missions-ftb1.md, Scripts).
			const auto usable = std::ranges::find(story.usables, satchel.node, &formats::Usable::node);
			if (usable != story.usables.end() && !forSatchel(*usable)) {
				const auto mate = std::ranges::find(state.people, story.teammate, &Person::name);
				if (usable->script != 0) {
					use(story, state, static_cast<std::size_t>(usable - story.usables.begin()), mate == state.people.end() ? 1 : static_cast<std::uint32_t>(mate - state.people.begin()) + 2);
				}
				satchel.node = 0;
				satchel.left = 0;
				continue;
			}
			begins(story, state, satchel.node);
		}
		satchel.left -= rules::kStep;
		if (satchel.left <= 0) {
			blow(story, state, satchel.node);
		}
	}
	std::erase_if(state.satchels, [](const Satchel &satchel) { return satchel.left <= 0; });

	// Once they are up again.
	for (Person &person : state.people) {
		person.surrendered = person.surrendered || (person.blows >= rules::kBlowsToGiveUp && person.reels <= 0 && person.health > 0);
	}

	const bool open = player.gun.modeHeld >= rules::kModeHeld;
	const bool tapped = !raw.reload && player.tapHeld > 0 && player.tapHeld <= rules::kTap;
	player.tapHeld = raw.reload && !open ? std::min(player.tapHeld + rules::kStep, 2 * rules::kTap) : 0;
	const bool circle = raw.circle && !player.heldCircle && !open;
	player.heldCircle = raw.circle;

	call(ground, story, state, raw.fire && !open, false);
	call(ground, story, state, raw.reload && !open, true);
	if (player.acting != Act::None) {
		const float before = player.actingLeft;
		player.actingLeft -= rules::kStep;
		const auto passes = [&](float whole, float at) { return before > whole - at && player.actingLeft <= whole - at; };
		const bool stabs = player.acting == Act::Stab && passes(rules::kStabbing, rules::kStabbed);
		if (player.health <= 0) {
			player.acting = Act::None;
		} else if (stabs || (player.acting == Act::Strike && passes(rules::kStriking, rules::kStrikes))) {
			hit(story, state, player.actingOn);
		} else if (player.actingLeft <= 0) {
			finish(story, state);
		}
		return;
	}
	const Offer offer = (player.binoculars ? circle : tapped) ? offered(ground, r, story, state) : Offer{};
	// Without one the game only says so.
	if (offer.act != Act::None && (offer.act != Act::Use || !forSatchel(story.usables[offer.which]) || player.satchel)) {
		player.acting = offer.act;
		player.actingOn = offer.which;
		player.actingLeft = takes(ground, r, story, offer);
		if (offer.act == Act::Heal) {
			heal(state, offer.which);
		}
		if (player.actingLeft <= 0) {
			finish(story, state);
		}
	}
}

}  // namespace socom::sim
