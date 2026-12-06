// Fireteam Bravo 1's scenes of menus: scripts that show and hide objects, and what is drawn of them.
#include <bit>
#include <cstdio>
#include <string>

#include "apps/ftb1_scene.h"

using namespace socom;
using formats::Op;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

constexpr std::uint32_t kLogo = 0x100, kPicture = 0x200, kGroup = 0x300, kOther = 0x400, kRequest = 0x500;

formats::Command command(std::uint16_t number, std::vector<std::uint32_t> operands) {
	formats::Command out;
	out.number = number;
	out.operands = std::move(operands);
	return out;
}
formats::Command active(std::uint32_t object, bool on) { return command(static_cast<std::uint16_t>(Op::Active), {object << 16 | (on ? 1u : 0u)}); }

}  // namespace

int main() {
	// One script that starts with the scene: it hides the group, shows the picture, fades for half a second, then shows the group,
	// asks the program for something and shows an object that is not there.
	formats::Script script;
	script.name = 0xA;
	script.starts = true;
	script.symbols = {0, 0xA, 0, kRequest};
	script.objects = {0x2EF8, kGroup, kPicture, kOther + 1};  // the first is the scene itself
	script.blocks.push_back(formats::Block{0, true,
							 {active(1, false), active(2, true), command(0x4A, {0x205, 0xFFFFFFFF, std::bit_cast<std::uint32_t>(0.5f)}), active(1, true),
							  command(static_cast<std::uint16_t>(Op::Program), {3, 0}), active(3, true), active(4, true), command(0x99, {})}});
	formats::Program program;
	program.scripts.push_back(script);

	std::map<std::uint32_t, formats::Apart> objects;
	objects[kGroup] = {.above = 0, .shown = true};
	objects[kLogo] = {.above = kGroup, .shown = true};
	objects[kPicture] = {.above = 0, .shown = false};
	const std::vector<std::pair<std::uint32_t, std::uint32_t>> variables{{0x600, 99}};
	apps::Ftb1Scene scene(program, objects, variables);
	check(scene.scripts().variable(0x600) == 99, "variables start as they are given");
	check(scene.shown(kLogo) && !scene.shown(kPicture) && scene.shown(0) && scene.shown(kOther), "as the file has them, before a step");

	scene.step();
	check(!scene.shown(kGroup) && !scene.shown(kLogo) && scene.shown(kPicture), "hidden with what is above it, and shown");
	for (int i = 0; i < 29; ++i) {
		scene.step();
	}
	check(!scene.shown(kLogo), "a fade takes half a second");
	scene.step();
	scene.step();
	check(scene.shown(kGroup) && scene.shown(kLogo), "and then the rest runs");
	const auto &asked = scene.asked();
	check(asked.requests.size() == 1 && asked.requests.count(kRequest) == 1, "requests to the program are told");
	check(asked.objects == 2, "objects that are not in the scene, or not of the script, are told");
	check(asked.commands.count(0x4A) == 1 && asked.commands.count(0x99) == 1, "commands that are not done are told");

	if (failures == 0) {
		std::printf("ftb1_scene: all passed\n");
	}
	return failures == 0 ? 0 : 1;
}
