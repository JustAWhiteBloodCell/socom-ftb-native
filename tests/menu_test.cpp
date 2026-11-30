// What menus get from the program, and what is pressed without a hand.
#include <cstdio>
#include <string>

#include "apps/menu.h"
#include "apps/screen.h"

using namespace socom;
using apps::MenuProgram;
using apps::parsePress;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

void testVariables() {
	MenuProgram program;
	check(!program.get("loc_x") && !program.get("valve") && !program.get("Valve_x"), "the movie's own");
	check(!program.set("loc_x", 1.0) && program.values().size() == 6, "and not kept");
	check(program.get("valve_x") == ui::Value{std::string{}}, "nothing yet");
	check(program.set("valve_x", 3.0) && program.get("valve_x") == ui::Value{3.0}, "kept");
	check(program.get("uivar_MUSIC_VOLUME") == ui::Value{85.0}, "an option");
	for (int i = 0; i < 90; ++i) {
		program.step();
	}
	check(ui::toText(*program.get("game_time")) == "1.5", "seconds");
	program.step();
	check(ui::toText(*program.get("game_time")) == "1.517", "to a thousandth");
	for (int i = 0; i < 6000; ++i) {
		program.set("valve_" + std::to_string(i), 1.0);
	}
	check(program.values().size() == 4096 && program.set("valve_x", 4.0) && program.get("valve_x") == ui::Value{4.0}, "not without end");
}

void testCalls() {
	MenuProgram program;
	program.call("sound_Play", ".A");
	program.call("sound_Play", ".A");
	program.call("game_Memcard", "");
	check(program.undone().size() == 2 && program.undone().at("sound_Play .A") == 2 && program.undone().contains("game_Memcard"), "counted");
	for (int i = 0; i < 1000; ++i) {
		program.call("zanim_Play", std::to_string(i));
	}
	check(program.undone().size() == 512, "not without end");
}

void testPresses() {
	using Press = std::pair<std::uint32_t, std::uint32_t>;
	check(parsePress("100:down") == Press{100, ui::kDown} && parsePress("0:l+cross") == Press{0, ui::kLeftShoulder | ui::kCross}, "presses");
	for (const char *bad : {"", "100", ":down", "100:", "100:nothing", "100:down+", "100:+down", "x:down", "-1:down", "99999999999:down", "1 :down"}) {
		check(!parsePress(bad), std::string("no press: ") + bad);
	}
}

void testScreen() {
	apps::Screen screen;
	ui::Draw draw{};
	draw.texture = 7;  // that is not there
	draw.color = {1, 2, 3, 4};
	draw.vertices = {{0, 0, 0, 0}, {9600, 0, 1, 0}, {0, 5440, 0, 1}};
	for (int i = 0; i < 2; ++i) {
		const render::Scene scene = screen.scene({draw});
		check(scene.batches.size() == 1 && scene.vertices.size() == 3 && scene.indices.size() == 3 && scene.batches[0].count == 3, "only this picture's");
		check(scene.batches[0].material.texture == nullptr && scene.batches[0].material.flat && scene.batches[0].material.blend == render::Blend::Mix, "how");
		check(scene.vertices[0].position == std::array{-1.f, -1.f, 0.f} && scene.vertices[1].position == std::array{1.f, -1.f, 0.f} &&
				  scene.vertices[2].position == std::array{-1.f, 1.f, 0.f} && scene.vertices[2].color == draw.color, "where");
	}
}

}  // namespace

int main() {
	testVariables();
	testCalls();
	testPresses();
	testScreen();
	return failures == 0 ? 0 : 1;
}
