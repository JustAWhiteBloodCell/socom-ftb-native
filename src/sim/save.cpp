#include "sim/save.h"

#include <zlib.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <type_traits>

namespace socom::sim {

namespace {

constexpr std::uint32_t kMagic = 0x53434F53;  // "SOCS"
constexpr std::size_t kMostText = 256;
constexpr float kFarthest = 1e6f;  // what a number in a state can be

template <typename Archive, typename C>
void archiveConcealment(Archive &archive, C &concealment) {
	archive(concealment.shown);
	archive(concealment.mapped[0]);
	archive(concealment.mapped[1]);
	archive(concealment.feet);
	archive(concealment.known);
}

// Every field of a state, in order: for saving and for loading.
template <typename Archive, typename S>
void fields(Archive &archive, S &state) {
	auto &p = state.player;
	archive(state.tick);
	archive(state.firstComm);
	for (auto &value : p.position) {
		archive(value);
	}
	for (auto &value : p.velocity) {
		archive(value);
	}
	archive(p.fall);
	archive(p.yaw);
	archive(p.pitch);
	archive(p.stance);
	archive(p.next);
	archive(p.change);
	archive(p.grounded);
	archive(p.slide);
	for (auto &value : p.tilt) {
		archive(value);
	}
	archive(p.backing);
	archive(p.across);
	archive(p.freeLook);
	archive(p.heldStance);
	archive(p.heldFreeLook);
	archive(p.health);
	for (auto *one : {&p.gun, &p.other}) {
		auto &gun = *one;
		archive(gun.rounds);
		archive(gun.reserve);
		archive(gun.cone);
		archive(gun.settle);
		archive(gun.wait);
		archive(gun.ready);
		archive(gun.reload);
		archive(gun.reloadHeld);
		archive(gun.modeHeld);
		archive(gun.mode);
		archive(gun.burst);
		archive(gun.heldFire);
	}
	archive(p.second);
	archive(p.hands);
	archive(p.swap);
	archive(p.throwing);
	archive(p.threw);
	archive(p.chosen);
	for (auto &value : p.grenades) {
		archive(value);
	}
	archive(p.medkits);
	archive(p.rockets);
	archive(p.mines);
	archive(p.acting);
	archive(p.actingOn);
	archive(p.actingLeft);
	archive(p.tapHeld);
	archive(p.heldCircle);
	archive(p.binoculars);
	archive(p.satchel);
	archive(p.dazzle);
	archive(p.zoom);
	archive(p.heldZoom);
	archive(p.death);
	archive(p.dying);
	archive(p.notedDead);
	archive(p.flinch);
	archive(p.flinched);
	archive(p.reels);
	for (auto &value : p.parts) {
		archive(value);
	}
	for (auto &value : p.armour) {
		archive(value);
	}
	archive(p.lockedOn);
	archive(p.lockTurn);
	archive(p.lockRate);
	archive(state.assist);
	archive(p.scope);
	archive(p.heldScope);
	archive(p.nearer);
	archive(p.climb);
	archive(p.climbing);
	archive(p.burden);
	archiveConcealment(archive, p.concealment);
	archive.length(state.people, kMostPeople);
	for (auto &person : state.people) {
		archive(person.name);
		archive(person.type);
		for (auto &value : person.position) {
			archive(value);
		}
		archive(person.yaw);
		archive(person.group);
		archive(person.health);
		archive(person.asleep);
		archive(person.woke);
		archive(person.restrained);
		archive(person.surrendered);
		archive(person.side);
		archive(person.stance);
		for (auto &value : person.parts) {
			archive(value);
		}
		for (auto &value : person.armour) {
			archive(value);
		}
		archive(person.death);
		archive(person.dying);
		archive(person.flinch);
		archive(person.flinched);
		archive(person.reels);
		archive(person.act);
		archive(person.acted);
		archive(person.acts);
		archive(person.blows);
		archive(person.slide);
		archive(person.fall);
		archiveConcealment(archive, person.concealment);
		for (auto &value : person.blown) {
			archive(value);
		}
		archive(person.mind.watched);
		archive(person.mind.unseen);
		archive(person.mind.wait);
		archive(person.mind.heading);
		archive(person.mind.startled);
		archive(person.mind.plan);
		archive(person.mind.goal[0]);
		archive(person.mind.goal[1]);
		archive(person.mind.going);
		archive(person.mind.aside);
		archive(person.mind.walked[0]);
		archive(person.mind.walked[1]);
		archive(person.mind.hasWalked);
		archive(person.mind.stuck);
		archive(person.mind.sidestep);
		archive(person.mind.sideways);
		archive(person.mind.tries);
		archive(person.mind.fire);
		archive(person.mind.pinned);
		archive(person.mind.refuge[0]);
		archive(person.mind.refuge[1]);
		archive(person.mind.turning);
		archive(person.mind.alarmed);
		archive(person.mind.fell);
		archive(person.mind.burst);
		archive(person.mind.route);
		archive(person.mind.point);
		archive(person.mind.stop);
		archive(person.mind.back);
		archive(person.mind.placed);
		archive(person.mind.place[0]);
		archive(person.mind.place[1]);
		archive(person.mind.stay);
		archive(person.mind.ask);
		archive(person.mind.speed);
		archive(person.mind.counted);
		archive(person.mind.stays);
		archive(person.mind.freely);
		archive(person.mind.sent);
		archive(person.mind.up);
		archive(person.mind.plants);
		archive(person.mind.planting);
		archive(person.mind.fled);
		archive(person.mind.fired);
		archive(person.mind.opens);
		archive(person.mind.opening);
		archive(person.mind.roused);
		archive(person.mind.bid);
		archive(person.mind.bidTo[0]);
		archive(person.mind.bidTo[1]);
		archive(person.mind.bidSpeed);
		archive(person.mind.bidBy);
		archive(person.mind.held);
		archive(person.noted);
		archive(person.deployed);
	}
	archive.scripts(state.scripts);
	archive(state.done);
	archive(state.failure);
	archive(state.lost);
	archive(state.mateDown);
	archive(state.random);
	archive.length(state.shots, kMostShots);
	for (auto &shot : state.shots) {
		for (auto &value : shot.from) {
			archive(value);
		}
		for (auto &value : shot.to) {
			archive(value);
		}
		archive(shot.who);
		archive(shot.by);
	}
	archive.length(state.thrown, kMostThrown);
	for (auto &one : state.thrown) {
		archive(one.sort);
		for (auto &value : one.position) {
			archive(value);
		}
		for (auto &value : one.velocity) {
			archive(value);
		}
		archive(one.left);
		archive(one.item);
	}
	archive.length(state.blasts, kMostThrown);
	for (auto &at : state.blasts) {
		for (auto &value : at) {
			archive(value);
		}
	}
	archive.length(state.hidden, kMostMarks);
	for (auto &mark : state.hidden) {
		archive(mark);
	}
	archive.length(state.charges, kMostCharges);
	for (auto &charge : state.charges) {
		archive(charge.task);
		archive(charge.left);
	}
	archive.length(state.satchels, kMostSatchels);
	for (auto &satchel : state.satchels) {
		archive(satchel.node);
		for (auto &value : satchel.at) {
			archive(value);
		}
		archive(satchel.left);
	}
	archive.length(state.mines, kMostMines);
	for (auto &mine : state.mines) {
		for (auto &value : mine.at) {
			archive(value);
		}
		archive(mine.yaw);
	}
	archive(state.called.strikes);
	archive(state.called.held);
	for (auto &value : state.called.place) {
		archive(value);
	}
	archive(state.called.drops);
	archive(state.called.dropHeld);
	archive(state.called.dropping);
	for (auto &value : state.called.dropAt) {
		archive(value);
	}
	archive(state.called.supplying);
	archive(state.tally.shots);
	archive(state.tally.hits);
	archive(state.tally.kills);
	archive(state.tally.headShots);
	archive(state.tally.stealthKills);
	archive(state.tally.commands);
	archive(state.tally.cqbKills);
	archive(state.tally.stealthCqbKills);
	archive(state.tally.mateShots);
	archive(state.tally.mateHeadShots);
	archive(state.tally.innocentHits);
	archive(state.tally.captured);
	archive(state.tally.noticed);
	archive(state.tally.blastKills);
	archive(state.tally.torsoKills);
	archive(state.tally.mateTorsoKills);
	archive(state.scene.script);
	archive(state.scene.steps);
	archive(state.scene.ends);
	archive.length(state.moving, kMostMoving);
	for (auto &moving : state.moving) {
		archive(moving.run);
		archive(moving.owner);
		archive(moving.object);
		archive(moving.motion);
		archive(moving.steps);
		archive(moving.node);
	}
	archive(state.timer.left);
	archive(state.timer.whole);
	archive(state.timer.sort);
	archive.length(state.fired, kMostFired);
	for (auto &fired : state.fired) {
		archive(fired.weapon);
		for (auto &value : fired.place) {
			archive(value);
		}
	}
	archive.length(state.clouds, kMostClouds);
	for (auto &cloud : state.clouds) {
		for (auto &value : cloud.at) {
			archive(value);
		}
		archive(cloud.radius);
		archive(cloud.since);
		archive(cloud.left);
		archive(cloud.smoke);
	}
	archive.length(state.told, kMostTold);
	for (auto &one : state.told) {
		archive(one.text);
		for (auto &number : one.numbers) {
			archive(number);
		}
		archive(one.seconds);
		archive(one.top);
	}
	archive.length(state.saying, kMostSaid);
	for (auto &one : state.saying) {
		archive(one.sound);
		archive(one.text);
		archive(one.shown);
		archive(one.left);
		archive(one.there);
		for (auto &value : one.at) {
			archive(value);
		}
	}
	archive.length(state.turned, kMostTurned);
	for (auto &one : state.turned) {
		archive(one.node);
		archive(one.angle);
		archive(one.by);
		archive(one.time);
		archive(one.left);
	}
	archive.length(state.placed, kMostPlaced);
	for (auto &one : state.placed) {
		archive(one.node);
		for (auto &value : one.at) {
			archive(value);
		}
		for (auto &value : one.turn) {
			archive(value);
		}
	}
	archive(state.fade.color);
	archive(state.fade.left);
	archive(state.fade.whole);
	archive(state.fade.comes);
	archive(state.fade.clears);
	archive.length(state.switched, kMostSwitched);
	for (auto &one : state.switched) {
		archive(one.node);
		archive(one.shown);
	}
	archive.length(state.handled, kMostHandled);
	for (auto &task : state.handled) {
		archive(task);
	}
	archive.length(state.painted, kMostPainted);
	for (auto &cell : state.painted) {
		archive(cell.map);
		archive(cell.z);
		archive(cell.x);
		archive(cell.kind);
	}
	for (auto &v : state.player.home) {
		archive(v);
	}
	archive(state.player.homeYaw);
}

class Writer {
public:
	void number(std::uint64_t value, std::size_t size) {
		for (std::size_t i = 0; i < size; ++i) {
			bytes.push_back(static_cast<std::byte>(value >> (8 * i)));
		}
	}
	void text(const std::string &value) {
		number(value.size(), 4);
		for (const char c : value) {
			bytes.push_back(static_cast<std::byte>(c));
		}
	}
	template <typename T>
	void length(const std::vector<T> &list, std::size_t) {
		number(list.size(), 4);
	}
	void scripts(const script::State &state) {
		const std::vector<std::byte> all = script::write(state);
		number(all.size(), 4);
		bytes.insert(bytes.end(), all.begin(), all.end());
	}
	template <typename T>
	void operator()(const T &value) {
		if constexpr (std::is_same_v<T, float>) {
			number(std::bit_cast<std::uint32_t>(value), 4);
		} else {
			number(static_cast<std::uint64_t>(value), sizeof(T));
		}
	}
	std::vector<std::byte> bytes;
};

class Reader {
public:
	explicit Reader(std::span<const std::byte> bytes) : bytes_(bytes) {}
	std::uint64_t number(std::size_t size) {
		std::uint64_t value = 0;
		if (size > bytes_.size() - at_) {
			good = false;
			return 0;
		}
		for (std::size_t i = 0; i < size; ++i) {
			value |= std::to_integer<std::uint64_t>(bytes_[at_++]) << (8 * i);
		}
		return value;
	}
	std::string text() {
		const std::uint64_t size = number(4);
		if (size > kMostText || size > bytes_.size() - at_) {
			good = false;
			return {};
		}
		std::string out;
		for (std::uint64_t i = 0; i < size; ++i) {
			out.push_back(static_cast<char>(number(1)));
		}
		return out;
	}
	template <typename T>
	void length(std::vector<T> &list, std::size_t most) {
		const std::uint64_t size = number(4);
		// Each takes a byte at least.
		good = good && size <= most && size <= bytes_.size() - at_;
		list.resize(good ? static_cast<std::size_t>(size) : 0);
	}
	void scripts(script::State &state) {
		const std::uint64_t size = number(4);
		if (!good || size > bytes_.size() - at_) {
			good = false;
			return;
		}
		auto read = script::read(bytes_.subspan(at_, static_cast<std::size_t>(size)));
		at_ += static_cast<std::size_t>(size);
		good = read.has_value();
		if (good) {
			state = std::move(*read);
		}
	}
	template <typename T>
	void operator()(T &value) {
		if constexpr (std::is_same_v<T, float>) {
			value = std::bit_cast<float>(static_cast<std::uint32_t>(number(4)));
			good = good && std::abs(value) <= kFarthest;  // also refuses what is not a number
		} else if constexpr (std::is_same_v<T, bool>) {
			const std::uint64_t raw = number(1);
			good = good && raw <= 1;
			value = raw != 0;
		} else if constexpr (std::is_same_v<T, Stance>) {
			const std::uint64_t raw = number(1);
			good = good && raw <= static_cast<std::uint64_t>(Stance::Prone);
			value = good ? static_cast<Stance>(raw) : Stance::Standing;
		} else if constexpr (std::is_same_v<T, Bid>) {
			const std::uint64_t raw = number(1);
			good = good && raw <= static_cast<std::uint64_t>(Bid::NoWay);
			value = good ? static_cast<Bid>(raw) : Bid::None;
		} else if constexpr (std::is_same_v<T, Hands>) {
			const std::uint64_t raw = number(1);
			good = good && raw <= static_cast<std::uint64_t>(Hands::Mine);
			value = good ? static_cast<Hands>(raw) : Hands::First;
		} else if constexpr (std::is_same_v<T, Clip>) {
			const std::uint64_t raw = number(1);
			good = good && raw < kClips;
			value = good ? static_cast<Clip>(raw) : Clip::None;
		} else if constexpr (std::is_same_v<T, Act>) {
			const std::uint64_t raw = number(1);
			good = good && raw <= static_cast<std::uint64_t>(Act::Mine);
			value = good ? static_cast<Act>(raw) : Act::None;
		} else if constexpr (std::is_same_v<T, Assist>) {
			const std::uint64_t raw = number(1);
			good = good && raw <= static_cast<std::uint64_t>(Assist::Game);
			value = good ? static_cast<Assist>(raw) : Assist::Game;
		} else if constexpr (std::is_same_v<T, Failure>) {
			const std::uint64_t raw = number(1);
			good = good && raw <= static_cast<std::uint64_t>(Failure::Objective);
			value = good ? static_cast<Failure>(raw) : Failure::None;
		} else {
			value = static_cast<T>(number(sizeof(T)));
		}
	}
	bool atEnd() const { return at_ == bytes_.size(); }
	bool good = true;

private:
	std::span<const std::byte> bytes_;
	std::size_t at_ = 0;
};

std::uint32_t checksum(std::span<const std::byte> bytes) {
	return static_cast<std::uint32_t>(crc32_z(0, reinterpret_cast<const Bytef *>(bytes.data()), bytes.size()));
}

}  // namespace

std::string levelOf(const std::string &file, std::optional<std::uint64_t> madeUpBy, std::span<const std::uint32_t> items) {
	std::string out = file;
	if (madeUpBy) {
		out += " dynamic " + std::to_string(*madeUpBy);
	}
	if (!items.empty()) {
		out += " with";
	}
	for (const std::uint32_t name : items) {
		out += " " + std::to_string(name);
	}
	return out;
}

std::vector<std::byte> save(const State &state, const Origin &origin) {
	Writer out;
	out.number(kMagic, 4);
	out.number(kSaveVersion, 4);
	out.text(origin.disc);
	out.text(origin.level);
	for (const std::uint8_t byte : origin.overrides) {
		out.number(byte, 1);
	}
	out.text(origin.sets);
	fields(out, state);
	out.number(checksum(out.bytes), 4);
	return std::move(out.bytes);
}

std::expected<State, std::string> load(std::span<const std::byte> bytes, const Origin &origin) {
	constexpr std::size_t kLeast = 12;
	if (bytes.size() < kLeast || Reader(bytes).number(4) != kMagic) {
		return std::unexpected("not a saved state");
	}
	// Before the checksum: a state of another version is whole, only not for this program.
	Reader in(bytes.first(bytes.size() - 4));
	in.number(4);
	if (const std::uint64_t version = in.number(4); version != kSaveVersion) {
		return std::unexpected("saved by version " + std::to_string(version) + ", this is " + std::to_string(kSaveVersion));
	}
	if (Reader(bytes.last(4)).number(4) != checksum(bytes.first(bytes.size() - 4))) {
		return std::unexpected("damaged");
	}
	Origin of{in.text(), in.text()};
	for (std::uint8_t &byte : of.overrides) {
		byte = static_cast<std::uint8_t>(in.number(1));
	}
	of.sets = in.text();
	if (!in.good) {
		return std::unexpected("damaged");
	}
	if (of.disc != origin.disc || of.level != origin.level) {
		return std::unexpected("of disc " + of.disc + ", " + of.level + ", not of " + origin.disc + ", " + origin.level);
	}
	if (of.overrides != origin.overrides) {
		const auto call = [](const Origin &one) {
			return !one.sets.empty() ? "with " + one.sets : one.overrides == decltype(one.overrides){} ? std::string("without overrides") : std::string("with overrides");
		};
		return std::unexpected("saved " + call(of) + "; now " + call(origin) + (of.sets == origin.sets ? ", which have changed" : ""));
	}
	State state;
	fields(in, state);
	const Player &player = state.player;
	const bool seen = player.scope <= kMostScope && (player.scope == 0 ? player.nearer == 0 : player.nearer >= 1) && player.climb >= 0 && player.climbing >= 0;
	if (!in.good || !in.atEnd() || !seen) {
		return std::unexpected("damaged");
	}
	return state;
}

}  // namespace socom::sim
