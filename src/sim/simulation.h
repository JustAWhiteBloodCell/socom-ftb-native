#pragma once

#include "sim/ground.h"

namespace socom::sim {

enum class Stance : std::uint8_t { Standing, Crouching, Prone };

// What a player does in one step: the stick as the PSP reads it, and buttons that are down.
struct Input {
	std::uint8_t stickX = 128, stickY = 128;  // 0 is left and up
	bool strafe = false;    // L: the stick's x steps aside
	bool lock = false;      // R
	bool stance = false;    // triangle
	bool freeLook = false;  // right on the pad
	bool operator==(const Input &) const = default;
};

struct Player {
	Vector position{};          // of the feet
	std::array<float, 2> velocity{};  // to the right and back, in the player's own frame
	float fall = 0;             // upwards
	float yaw = 0;              // of where they look, from +z to +x
	float pitch = 0;            // of the camera, up
	Stance stance = Stance::Standing;
	Stance next = Stance::Standing;  // what it is changed to
	float change = 0;           // how long that still takes
	bool grounded = false;
	float slide = 0;            // down what is too steep, along it
	Vector tilt{0, 1, 0};       // the direction up from the slope that counts for their speed
	bool backing = false;       // rather than stepping aside, when going both ways
	bool across = false;        // crawling aside rather than ahead or back
	bool freeLook = false;
	bool heldStance = false, heldFreeLook = false;  // in the step before
	bool operator==(const Player &) const = default;
};

// Someone else in the mission. They only stand there yet.
struct Person {
	std::uint32_t name = 0;  // CRC-32 of it
	std::uint32_t type = 0;  // which of the mission's characters they are, by its name
	Vector position{};       // of the feet
	float yaw = 0;           // as a player's
	bool operator==(const Person &) const = default;
};
inline constexpr std::size_t kMostPeople = 256;

// Everything the simulation reads besides the ground and the input. A new field needs its line in save.cpp.
struct State {
	std::uint64_t tick = 0;
	Player player;
	std::vector<Person> people;
	bool operator==(const State &) const = default;
};

// A player who stands at a place, or on what is below it.
[[nodiscard]] State start(const Ground &ground, const Vector &position, float yaw, Stance stance = Stance::Standing);

// Goes on by one step.
void step(const Ground &ground, State &state, const Input &input);

// What a stick byte means: -1 to 1, 0 in the dead zone.
[[nodiscard]] float deflection(std::uint8_t byte);

// How fast the player wants to go, to the right and back.
[[nodiscard]] std::array<float, 2> wanted(const Player &player, const Input &input);

// Radians a second to the left. deflection: of the stick's x, right is positive. forward: of its y, up is positive.
[[nodiscard]] float turnRate(Stance stance, float deflection, float forward);

}  // namespace socom::sim
