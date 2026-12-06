#include "effects.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <iterator>
#include <limits>

#include "sim/rules.h"

namespace socom::apps {

namespace {

constexpr std::size_t kMostParticles = 1024, kMostRunning = 256;
constexpr int kDeepest = 4;
constexpr std::uint32_t kSeconds = 9, kSecondsToo = 10, kFrames = 16;
constexpr float kFrame = 1 / 60.0f;
// Drag takes half of its number off the speed in a second, as a share. docs/re/effects.md
constexpr float kDrag = 0.5f;

using sim::Vector;

Vector cross(const Vector &a, const Vector &b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
float dot(const Vector &a, const Vector &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Vector plus(const Vector &a, const Vector &b, float scale = 1) { return {a[0] + b[0] * scale, a[1] + b[1] * scale, a[2] + b[2] * scale}; }
Vector unit(const Vector &a, const Vector &otherwise) {
	const float length = std::sqrt(dot(a, a));
	return length > 1e-5f ? Vector{a[0] / length, a[1] / length, a[2] / length} : otherwise;
}
float distance(const Vector &a, const Vector &b) { return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); }

// Axes with x along a way: y up as far as it can be.
struct Axes {
	Vector x, y, z;
	explicit Axes(const Vector &way) : x(unit(way, {0, 0, 1})), z(unit(cross(x, {0, 1, 0}), {1, 0, 0})) { y = cross(z, x); }
	Vector place(const Vector &a) const { return plus(plus(plus({}, x, a[0]), y, a[1]), z, a[2]); }
};

template <typename Key, typename Value>
auto blended(const std::vector<Key> &keys, float at, Value value) {
	std::size_t after = 0;
	while (after < keys.size() && keys[after].at < at) {
		++after;
	}
	const Key &b = keys[std::min(after, keys.size() - 1)], &a = keys[after == 0 ? 0 : after - 1];
	const float part = b.at > a.at ? std::clamp((at - a.at) / (b.at - a.at), 0.0f, 1.0f) : 0;
	return value(a, b, part);
}

}  // namespace

Effects::Effects(assets::Library::Effects about, const formats::Program &program) : about_(std::move(about)) {
	// Those of the mission's own scripts too, whose textures are wanted from the start.
	for (const formats::Script &script : program.scripts) {
		if (std::ranges::any_of(script.blocks, [](const formats::Block &block) { return std::ranges::any_of(block.commands, formats::emits); })) {
			read(program, script.name, 0);
		}
	}
	for (const formats::WeaponEffect &effect : about_.weapons.effects) {
		if (effect.sort == formats::kEffectFlash || effect.sort == formats::kEffectSmoke || effect.sort == formats::kEffectImpact || effect.sort == formats::kEffectBlast) {
			read(program, effect.script, 0);
		}
	}
}

void Effects::read(const formats::Program &program, std::uint32_t script, int depth) {
	const auto found = std::ranges::find(program.scripts, script, &formats::Script::name);
	if (depth > kDeepest || found == program.scripts.end() || scripts_.contains(script)) {
		return;
	}
	auto &blocks = scripts_[script];
	std::vector<std::uint32_t> calls;
	for (const formats::Block &from : found->blocks) {
		Block block{from.name, from.starts, {}};
		for (const formats::Command &command : from.commands) {
			using Op = formats::Op;
			Line line{.what = Line::What::Stop, .number = 0, .script = 0, .emitter = 0, .next = command.next, .end = command.end};
			if (formats::emits(command)) {
				if (auto emitter = formats::parseEmitter(*found, command)) {
					textures_.insert(emitter->texture);
					line.what = Line::What::Emit;
					line.emitter = emitters_.size();
					emitters_.push_back(std::move(*emitter));
				} else {
					line = {.what = Line::What::Wait};  // of a sort that is not known
				}
			} else if (command.is(Op::Wait) && command.operands.size() >= 2) {
				const float value = std::bit_cast<float>(command.operands[1]);
				line.what = Line::What::Wait;
				line.number = command.operands[0] == kFrames ? static_cast<float>(command.operands[1]) * kFrame : command.operands[0] == kSeconds || command.operands[0] == kSecondsToo ? value : 0;
				if (!(line.number >= 0 && line.number <= 60)) {
					line.number = 0;
				}
			} else if (command.is(Op::If) || command.is(Op::ElseIf)) {
				line.what = command.is(Op::If) ? Line::What::If : Line::What::ElseIf;
				// What else they ask for is of the story, and is taken to be so.
				const bool random = command.conditions.size() == 1 && command.conditions[0].is(Op::Random) && !command.conditions[0].operands.empty();
				line.number = random ? std::bit_cast<float>(command.conditions[0].operands[0]) : 1;
			} else if (command.is(Op::Else)) {
				line.what = Line::What::Else;
			} else if (command.is(Op::EndIf)) {
				line.what = Line::What::EndIf;
			} else if (command.is(Op::CallAnimation) && !command.operands.empty() && command.operands[0] >> 24 < found->symbols.size()) {
				line.what = Line::What::Call;
				line.script = found->symbols[command.operands[0] >> 24];
				calls.push_back(line.script);
			} else if (command.is(Op::CallSequence) && !command.operands.empty() && command.operands[0] < found->symbols.size()) {
				line.what = Line::What::Sequence;
				line.script = found->symbols[command.operands[0]];
			} else if (!command.is(Op::WaitUntil) && !command.is(Op::Loop) && !command.is(Op::While) && !command.is(Op::StopAnimation) && !command.is(Op::StopSequence)) {
				line.what = Line::What::Wait;  // as sounds, which are not for here
			}
			block.lines.push_back(line);
		}
		// A wait that follows is how long a source goes on.
		for (std::size_t i = 0; i + 1 < block.lines.size(); ++i) {
			if (block.lines[i].what == Line::What::Emit && block.lines[i + 1].what == Line::What::Wait) {
				block.lines[i].number = block.lines[i + 1].number;
			}
		}
		blocks.push_back(std::move(block));
	}
	for (const std::uint32_t call : calls) {
		read(program, call, depth + 1);
	}
}

std::vector<sim::Thrown> wentOff(std::span<const sim::Thrown> before) {
	std::vector<sim::Thrown> out;
	std::ranges::copy_if(before, std::back_inserter(out), [](const sim::Thrown &one) { return one.left <= sim::rules::kStep; });
	return out;
}

float Effects::between(const formats::Emitter::Range &range) { return range[0] + (range[1] - range[0]) * (static_cast<float>(random_() - 1) / static_cast<float>(std::minstd_rand::max() - 1)); }

void Effects::fire(std::uint32_t weapon, bool quiet, bool own, const sim::Vector &at, const sim::Vector &way, const sim::Vector &eye) {
	if (!quiet && (!own || about_.weapons.ownFlash)) {
		flash(weapon, at, way, eye);
	}
	if (!quiet || about_.weapons.quietSmokes) {
		smoke(weapon, at, way, eye);
	}
}

void Effects::strike(std::uint32_t weapon, std::uint32_t material, const Vector &at, const Vector &normal, const Vector &eye) {
	if (material < about_.materials.size()) {
		show(weapon, formats::kEffectImpact, about_.materials[material], at, normal, eye);
	}
}

void Effects::hit(std::uint32_t weapon, const Vector &at, const Vector &way, const Vector &eye) {
	// docs/re/effects.md: the material of people, and two of it were seen at each hit.
	constexpr std::uint32_t kPeople = 17;
	for (int i = 0; i < 2; ++i) {
		strike(weapon, kPeople, at, way, eye);
	}
}

void Effects::show(std::uint32_t weapon, std::uint32_t sort, std::uint32_t material, const Vector &at, const Vector &way, const Vector &eye) {
	const auto found = std::ranges::find(about_.weapons.weapons, weapon, &formats::WeaponEffects::Weapon::name);
	if (found == about_.weapons.weapons.end()) {
		return;
	}
	const float away = distance(at, eye);
	for (const std::size_t i : found->effects) {
		const formats::WeaponEffect &effect = about_.weapons.effects[i];
		if (effect.sort == sort && effect.material == material && away >= effect.nearest && away < effect.farthest) {
			begin(effect.script, 0, at, way, 0);
		}
	}
}

void Effects::begin(std::uint32_t script, std::uint32_t block, const Vector &at, const Vector &way, int depth) {
	const auto found = scripts_.find(script);
	if (found == scripts_.end() || depth > kDeepest) {
		return;
	}
	for (std::size_t i = 0; i < found->second.size(); ++i) {
		const Block &one = found->second[i];
		if ((block == 0 ? one.starts : one.name == block) && running_.size() < kMostRunning) {
			running_.push_back({script, i, 0, 0, at, way, depth});
		}
	}
}

void Effects::source(const sim::Lit &lit) {
	const auto found = scripts_.find(lit.script);
	if (found == scripts_.end() || lit.block >= found->second.size() || lit.command >= found->second[lit.block].lines.size()) {
		return;
	}
	const Line &line = found->second[lit.block].lines[lit.command];
	if (line.what == Line::What::Emit) {
		emit(line.emitter, lit.at, {0, 1, 0}, line.number);
	}
}

bool Effects::run(Running &running) {
	// Not a reference into what begin makes longer.
	const std::vector<Line> &lines = scripts_.at(running.script)[running.block].lines;
	// Ones that are in an If lead on, so this ends.
	while (running.line < lines.size()) {
		const Line &line = lines[running.line++];
		switch (line.what) {
		case Line::What::Emit: emit(line.emitter, running.at, running.way, line.number); break;
		case Line::What::Wait:
			if (line.number > 0) {
				running.wait += line.number;
				return true;
			}
			break;
		case Line::What::If:
		case Line::What::ElseIf: {
			// One that comes here from the arm before it is past all of them.
			if (line.what == Line::What::ElseIf) {
				running.line = std::max<std::size_t>(running.line, line.end);
				break;
			}
			std::size_t arm = running.line - 1;
			while (arm < lines.size() && (lines[arm].what == Line::What::If || lines[arm].what == Line::What::ElseIf) && between({0, 1}) >= lines[arm].number) {
				arm = std::max<std::size_t>(lines[arm].next, arm + 1);
			}
			running.line = std::max(arm + 1, running.line);
			break;
		}
		case Line::What::Else: running.line = std::max<std::size_t>(running.line, line.end); break;
		case Line::What::EndIf: break;
		case Line::What::Call: begin(line.script, 0, running.at, running.way, running.depth + 1); break;
		case Line::What::Sequence: begin(running.script, line.script, running.at, running.way, running.depth + 1); break;
		case Line::What::Stop: return false;
		}
	}
	return false;
}

void Effects::emit(std::size_t emitter, const Vector &at, const Vector &way, float lasts) {
	const formats::Emitter &from = emitters_[emitter];
	// docs/re/effects.md: one of one, with some time between two of them, goes on for as long. Those of hits have next to none and are one.
	constexpr std::uint32_t kMost = 256;
	constexpr float kSome = 0.1f;
	const bool goesOn = from.count == 1 && from.interval >= kSome && lasts > from.interval;
	const std::uint32_t count = goesOn ? static_cast<std::uint32_t>(std::min(lasts / from.interval, static_cast<float>(kMost))) : from.count;
	for (std::uint32_t i = 0; i < count && waiting_.size() < kMostParticles; ++i) {
		waiting_.push_back({emitter, static_cast<float>(i) * from.interval, at, way});
	}
}

void Effects::step(float seconds) {
	for (Particle &p : particles_) {
		const formats::Emitter &from = emitters_[p.emitter];
		const float keep = std::exp(-from.drag * kDrag * seconds);
		for (std::size_t k = 0; k < 3; ++k) {
			p.velocity[k] = p.velocity[k] * keep + from.pull[k] * seconds;
			p.at[k] += p.velocity[k] * seconds;
		}
		p.age += seconds;
	}
	std::erase_if(particles_, [](const Particle &p) { return p.age >= p.life; });
	// Those that run can begin others, which then run in this step too.
	for (std::size_t i = 0; i < running_.size(); ++i) {
		Running one = running_[i];
		one.wait -= seconds;
		bool goes = true;
		while (goes && one.wait <= 0) {
			goes = run(one);
		}
		one.line = goes ? one.line : std::numeric_limits<std::size_t>::max();
		running_[i] = one;
	}
	std::erase_if(running_, [](const Running &one) { return one.line == std::numeric_limits<std::size_t>::max(); });
	for (Waiting &one : waiting_) {
		one.wait -= seconds;
		if (one.wait > 0 || particles_.size() >= kMostParticles) {
			continue;
		}
		const formats::Emitter &from = emitters_[one.emitter];
		const Axes axes(one.way);
		Vector velocity = from.velocity, place = from.offset;
		for (std::size_t k = 0; k < 3; ++k) {
			velocity[k] += between(from.spread[k]);
			place[k] += between(from.around[k]);
		}
		Vector at = plus(one.at, axes.place(place));
		for (std::size_t k = 0; k < 3; ++k) {
			at[k] += between(from.box[k]);
		}
		Particle p{one.emitter, at, at, plus(axes.place(velocity), from.rising), axes.x, 0, between(from.life), between(from.size), 0};
		p.spin = between(from.spin);
		particles_.push_back(p);
	}
	std::erase_if(waiting_, [](const Waiting &one) { return one.wait <= 0; });
}

void Effects::clear() {
	running_.clear();
	waiting_.clear();
	particles_.clear();
}

Effects::Shown Effects::shown(const Vector &eye, float yaw, float pitch) const {
	const float s = std::sin(yaw), c = std::cos(yaw), sp = std::sin(pitch), cp = std::cos(pitch);
	const Vector right{-c, 0, s}, up{-s * sp, cp, -c * sp};
	std::vector<const Particle *> order;
	for (const Particle &p : particles_) {
		order.push_back(&p);
	}
	std::ranges::stable_sort(order, [&](const Particle *a, const Particle *b) { return distance(a->at, eye) > distance(b->at, eye); });
	Shown out;
	for (const Particle *one : order) {
		const Particle &p = *one;
		const formats::Emitter &from = emitters_[p.emitter];
		const float at = p.age / p.life, away = distance(p.at, eye);
		const float scale = from.scales.empty() ? 1 : blended(from.scales, at, [](const auto &a, const auto &b, float part) { return std::lerp(a.of, b.of, part); });
		std::array<float, 4> color{1, 1, 1, 1};
		if (!from.colors.empty()) {
			color = blended(from.colors, at, [](const auto &a, const auto &b, float part) {
				std::array<float, 4> mixed{};
				for (std::size_t k = 0; k < 4; ++k) {
					mixed[k] = std::lerp(a.rgba[k], b.rgba[k], part);
				}
				return mixed;
			});
		}
		if (from.seen[1] > from.seen[0]) {
			color[3] *= std::clamp((from.seen[1] - away) / (from.seen[1] - from.seen[0]), 0.0f, 1.0f);
		}
		const float size = p.size * scale;
		if (!(size > 0) || !(color[3] > 0)) {
			continue;
		}
		Vector middle = p.at, a = right, b = up;
		float longways = size;
		if (from.shape == formats::Emitter::Shape::Flat) {
			const Axes axes(p.way);
			a = axes.z;
			b = axes.y;
		} else if (from.shape == formats::Emitter::Shape::Streak) {
			// From where it began, as long as it can be.
			const Vector track{p.at[0] - p.from[0], p.at[1] - p.from[1], p.at[2] - p.from[2]};
			const float length = std::min(std::sqrt(dot(track, track)), from.longest);
			b = unit(track, up);
			a = unit(cross(b, unit(plus(eye, p.at, -1), up)), right);
			longways = std::max(length / 2, size);
			middle = plus(p.at, b, -longways);
		} else if (p.spin != 0) {
			const float turn = p.spin * p.age, st = std::sin(turn), ct = std::cos(turn);
			a = plus(plus({}, right, ct), up, st);
			b = plus(plus({}, up, ct), right, -st);
		}
		std::array<std::uint8_t, 4> rgba{};
		for (std::size_t k = 0; k < 4; ++k) {
			rgba[k] = static_cast<std::uint8_t>(std::clamp(color[k], 0.0f, 1.0f) * 255);
		}
		const auto base = static_cast<std::uint32_t>(out.vertices.size());
		for (const auto &[u, v] : {std::array{0.0f, 0.0f}, std::array{1.0f, 0.0f}, std::array{1.0f, 1.0f}, std::array{0.0f, 1.0f}}) {
			out.vertices.push_back({plus(plus(middle, a, size * (2 * u - 1)), b, longways * (1 - 2 * v)), rgba, {u, v}});
		}
		if (out.runs.empty() || out.runs.back().texture != from.texture) {
			out.runs.push_back({from.texture, static_cast<std::uint32_t>(out.indices.size()), 0});
		}
		for (const std::uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) {
			out.indices.push_back(base + k);
		}
		out.runs.back().count += 6;
	}
	return out;
}

}  // namespace socom::apps
