#pragma once

#include <map>
#include <random>
#include <set>

#include "assets/library.h"
#include "render/types.h"
#include "sim/ground.h"
#include "sim/simulation.h"
#include "sim/story.h"

namespace socom::apps {

// Those of what was thrown before a step that go off in it.
[[nodiscard]] std::vector<sim::Thrown> wentOff(std::span<const sim::Thrown> before);

// Shows what the disc's scripts set loose when a weapon is used. Nothing in the simulation depends on it, so its randomness is its own.
class Effects {
public:
	// program: the mission's scripts, as its story has them.
	Effects(assets::Library::Effects about, const formats::Program &program);

	// Of a weapon, by its name. eye: of who looks, as some are only for near or far.
	void flash(std::uint32_t weapon, const sim::Vector &at, const sim::Vector &way, const sim::Vector &eye) { show(weapon, formats::kEffectFlash, 0, at, way, eye); }
	void smoke(std::uint32_t weapon, const sim::Vector &at, const sim::Vector &way, const sim::Vector &eye) { show(weapon, formats::kEffectSmoke, 0, at, way, eye); }
	// A shot at a muzzle: its flash and smoke, or through a suppressor no flash, and smoke only in a game whose suppressed shots smoke.
	// own: of the player, whose shots show no flash in a game that shows none for them.
	void fire(std::uint32_t weapon, bool quiet, bool own, const sim::Vector &at, const sim::Vector &way, const sim::Vector &eye);
	// material: its number. normal: away from what is struck.
	void strike(std::uint32_t weapon, std::uint32_t material, const sim::Vector &at, const sim::Vector &normal, const sim::Vector &eye);
	// At someone, towards who shot.
	void hit(std::uint32_t weapon, const sim::Vector &at, const sim::Vector &way, const sim::Vector &eye);
	void blast(std::uint32_t weapon, const sim::Vector &at, const sim::Vector &eye) { show(weapon, formats::kEffectBlast, 0, at, {0, 1, 0}, eye); }
	// One that a mission's script sets going, upwards.
	void source(const sim::Lit &lit);

	void step(float seconds);
	void clear();

	// The textures that any of it needs.
	[[nodiscard]] const std::set<std::uint32_t> &textures() const { return textures_; }

	// Triangles for who looks from a point, the farthest first.
	struct Shown {
		std::vector<render::Vertex> vertices;
		std::vector<std::uint32_t> indices;
		struct Run {
			std::uint32_t texture = 0, first = 0, count = 0;
		};
		std::vector<Run> runs;
	};
	[[nodiscard]] Shown shown(const sim::Vector &eye, float yaw, float pitch) const;

	[[nodiscard]] std::size_t alive() const { return particles_.size(); }

private:
	// One line of a block, once it is known what it is.
	struct Line {
		enum class What : std::uint8_t { Emit, Wait, If, ElseIf, Else, EndIf, Call, Sequence, Stop } what = What::Stop;
		float number = 0;          // seconds, of a source those of the wait that follows, or how likely
		std::uint32_t script = 0;  // or the name of a block
		std::size_t emitter = 0;
		std::uint32_t next = 0, end = 0;
	};
	struct Block {
		std::uint32_t name = 0;
		bool starts = false;
		std::vector<Line> lines;
	};
	struct Running {
		std::uint32_t script = 0;
		std::size_t block = 0, line = 0;
		float wait = 0;
		sim::Vector at{}, way{};
		int depth = 0;
	};
	struct Waiting {
		std::size_t emitter = 0;
		float wait = 0;
		sim::Vector at{}, way{};
	};
	struct Particle {
		std::size_t emitter = 0;
		sim::Vector at{}, from{}, velocity{}, way{};
		float age = 0, life = 1, size = 1, spin = 0;
	};

	void show(std::uint32_t weapon, std::uint32_t sort, std::uint32_t material, const sim::Vector &at, const sim::Vector &way, const sim::Vector &eye);
	void begin(std::uint32_t script, std::uint32_t block, const sim::Vector &at, const sim::Vector &way, int depth);
	// Until it waits or is over. False when it is over.
	bool run(Running &running);
	void emit(std::size_t emitter, const sim::Vector &at, const sim::Vector &way, float lasts);
	void read(const formats::Program &program, std::uint32_t script, int depth);
	float between(const formats::Emitter::Range &range);

	assets::Library::Effects about_;
	std::vector<formats::Emitter> emitters_;
	std::map<std::uint32_t, std::vector<Block>> scripts_;
	std::set<std::uint32_t> textures_;
	std::vector<Running> running_;
	std::vector<Waiting> waiting_;
	std::vector<Particle> particles_;
	std::minstd_rand random_{1};
};

}  // namespace socom::apps
