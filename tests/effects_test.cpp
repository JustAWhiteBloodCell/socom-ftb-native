#include <bit>
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>
#include <string>

#include "apps/effects.h"
#include "formats/effects.h"
#include "sim/ground.h"
#include "sim/rules.h"

using namespace socom;
using Bytes = std::vector<std::byte>;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

bool close(float a, float b, float slack = 1e-3f) { return std::abs(a - b) < slack; }

void put(Bytes &bytes, std::size_t at, std::uint32_t value) {
	for (std::size_t i = 0; i < 4; ++i) {
		bytes[at + i] = static_cast<std::byte>(value >> (8 * i));
	}
}

constexpr std::uint32_t kGun = 0xAA, kFlash = 0xF1, kFarFlash = 0xF2, kRock = 0xE1, kTexture = 0x7E, kStone = 0x51;
constexpr std::uint32_t kEffects = 0x200, kParameters = 0x400, kOwn = 0x480, kWeapon = 0x600, kAttachment = 0x900, kEnd = 0xC00;

// A weapon with a flash for near and one for far, and what it does to stone.
Bytes makeWeapons() {
	Bytes out(kEnd);
	const auto list = [&](std::size_t at, std::uint32_t words, std::initializer_list<std::uint32_t> values) {
		put(out, at, words);
		put(out, at + 4, static_cast<std::uint32_t>(words + 4 * values.size()));
		for (const std::uint32_t value : values) {
			put(out, words, value);
			words += 4;
		}
	};
	list(0xB4, 0x100, {kEffects, kEffects + 0x40, kEffects + 0x80});
	list(0x64, 0x120, {kWeapon});
	list(0x94, 0x130, {kAttachment, kAttachment + 0x100});
	const auto effect = [&](std::uint32_t i, std::uint32_t range, std::uint32_t sort, std::uint32_t script, std::uint32_t material) {
		const std::uint32_t at = kEffects + 0x40 * i;
		put(out, at, at);
		put(out, at + 4, range);
		put(out, at + 0x18, 0xABCD0000 | sort);
		put(out, at + 0x20, script);
		put(out, at + 0x30, material);
	};
	effect(0, 150u << 16, formats::kEffectFlash, kFlash, 0);
	effect(1, 1000u << 16 | 150, formats::kEffectFlash, kFarFlash, 0);
	effect(2, 1000u << 16, formats::kEffectImpact, kRock, kStone);
	put(out, kWeapon + 0x190, kGun);
	put(out, kWeapon + 0x19C, kParameters);
	list(kParameters + 0x40, kOwn, {0, 1, 2});
	put(out, kAttachment + 0x190, 0x5Au);
	put(out, kAttachment + 0x1A0, 0x6B0C6607u);
	put(out, kAttachment + 0x290, 0x5Bu);
	put(out, kAttachment + 0x2A0, 0x1u);
	return out;
}

Bytes makeMaterials() {
	Bytes out(0x30 + 2 * 92);
	put(out, 0x1C, 0x30);
	for (std::uint32_t i = 0; i < 2; ++i) {
		put(out, 0x28 + 4 * i, 0x30 + 92 * i);
		put(out, 0x30 + 92 * i, kStone - 1 + i);
	}
	return out;
}

std::uint32_t bits(float value) { return std::bit_cast<std::uint32_t>(value); }

// So many of them, straight to the front at 100, for half a second, from white to clear and three times as large.
formats::Command particles(std::uint32_t count, std::uint32_t shape = 1) {
	formats::Command out;
	out.number = 0x1E;
	out.operands.assign(58, 0);
	auto &w = out.operands;
	w[2] = count << 16 | 0x0102;
	w[3] = 0x02020101;
	w[4] = shape;
	w[5] = bits(2);
	w[8] = bits(100);
	w[34] = bits(-8);
	w[36] = bits(20);
	w[40] = bits(0.5f);
	w[41] = bits(0.5f);
	w[44] = w[45] = bits(0.5f);
	w[48] = bits(300);
	w[49] = bits(400);
	const auto at = [&] { return static_cast<std::uint32_t>(4 * (w.size() + 1)); };
	const std::uint32_t spin = at();
	for (const float value : {10.0f, 1.0f, 0.0f, 0.0f}) {
		w.push_back(bits(value));
	}
	w[51] = at() << 16;
	for (const float value : {0.0f, 1.0f, 1.0f, 1.9f, 1.0f, 1.0f, 1.0f, 1.0f, 1.9f, 0.0f}) {
		w.push_back(bits(value));
	}
	w[52] = spin << 16 | at();
	w[53] = spin;
	for (const float value : {0.0f, 1.0f, 1.0f, 3.0f}) {
		w.push_back(bits(value));
	}
	return out;
}

formats::Command command(formats::Op op, std::vector<std::uint32_t> operands = {}) {
	formats::Command out;
	out.number = static_cast<std::uint16_t>(op);
	out.operands = std::move(operands);
	return out;
}

formats::Script script(std::uint32_t name, std::vector<formats::Command> commands, std::uint32_t other = 0) { return {name, false, {name, kTexture, other}, {{1, true, std::move(commands)}}}; }

void testParsing() {
	const auto read = formats::parseFtb2WeaponEffects(makeWeapons());
	check(read.has_value(), read ? "" : read.error().message);
	if (read) {
		check(read->effects.size() == 3 && read->effects[1].nearest == 150 && read->effects[1].farthest == 1000 && read->effects[1].sort == formats::kEffectFlash && read->effects[1].script == kFarFlash, "effects");
		check(read->effects[2].material == kStone, "for a material");
		check(read->weapons.size() == 1 && read->weapons[0].name == kGun && read->weapons[0].effects == std::vector<std::size_t>{0, 1, 2}, "of a weapon");
		check(read->barrels == std::vector<std::uint32_t>{0x5A}, "what goes on a barrel");
	}
	const auto materials = formats::parseMaterials(makeMaterials());
	check(materials && *materials == std::vector<std::uint32_t>{kStone - 1, kStone}, "materials");

	Bytes bad = makeWeapons();
	put(bad, kOwn, 3);
	check(!formats::parseFtb2WeaponEffects(bad), "an effect that is not there");
	bad = makeWeapons();
	put(bad, kEffects + 0x40, 1);
	check(!formats::parseFtb2WeaponEffects(bad), "an effect with another offset");
	bad = makeWeapons();
	put(bad, kWeapon + 0x19C, 0xFFFFFFFF);
	check(!formats::parseFtb2WeaponEffects(bad), "parameters outside");
	bad = makeMaterials();
	put(bad, 0x2C, 0x30);
	check(!formats::parseMaterials(bad), "materials in no order");
	bad = makeMaterials();
	put(bad, 0x1C, 0xFFFFFFFF);
	check(!formats::parseMaterials(bad), "materials without an end");
	for (std::size_t size = 0; size < kEnd; size += 3) {
		const Bytes whole = makeWeapons(), materialsToo = makeMaterials();
		(void)formats::parseFtb2WeaponEffects(std::span(whole).first(size));
		(void)formats::parseMaterials(std::span(materialsToo).first(std::min(size, materialsToo.size())));
	}
	std::mt19937 random(3);
	for (int i = 0; i < 4000; ++i) {
		Bytes broken = makeWeapons(), materialsToo = makeMaterials();
		for (int k = 0; k < 4; ++k) {
			broken[random() % broken.size()] = static_cast<std::byte>(random());
			materialsToo[random() % materialsToo.size()] = static_cast<std::byte>(random());
		}
		(void)formats::parseFtb2WeaponEffects(broken);
		(void)formats::parseMaterials(materialsToo);
	}
}

void testEmitter() {
	const formats::Script one = script(kFlash, {});
	const auto read = formats::parseEmitter(one, particles(3));
	check(read.has_value(), read ? "" : read.error().message);
	if (read) {
		check(read->texture == kTexture && read->count == 3 && read->shape == formats::Emitter::Shape::Facing, "what");
		check(read->offset[0] == 2 && read->velocity[0] == 100 && read->pull[1] == -8 && read->drag == 20, "how it goes");
		check(read->colors.size() == 2 && read->colors[1].at == 1 && read->colors[0].rgba[2] == 1.9f && read->colors[1].rgba[3] == 0, "colors");
		check(read->scales.size() == 2 && read->scales[1].of == 3 && read->spin == formats::Emitter::Range{1, 10}, "size and turning");
	}
	{
		formats::Command boxed = particles(2, 21);
		boxed.operands[50] = 1u << 16 | static_cast<std::uint32_t>(4 * (boxed.operands.size() + 1));
		for (const float value : {-40.0f, 10.0f, -30.0f, 80.0f, 0.0f, 60.0f}) {
			boxed.operands.push_back(bits(value));
		}
		const auto in = formats::parseEmitter(one, boxed);
		check(in && in->shape == formats::Emitter::Shape::Round && in->box[0] == formats::Emitter::Range{-40, 40} && in->box[1] == formats::Emitter::Range{10, 10} && in->box[2] == formats::Emitter::Range{-30, 30}, "a box that they begin in");
		boxed.operands.pop_back();
		check(!formats::parseEmitter(one, boxed), "one that is cut off");
		check(formats::parseEmitter(one, particles(1, 5))->box == std::array<formats::Emitter::Range, 3>{}, "or none");
	}
	const auto streak = formats::parseEmitter(one, particles(1, 3));
	check(streak && streak->longest == 10, "a streak");
	check(formats::parseEmitter(one, particles(1000))->count == 64, "not more at once");
	const auto refused = [&](auto change) {
		formats::Command command = particles(1);
		change(command.operands);
		return !formats::parseEmitter(one, command);
	};
	using Words = std::vector<std::uint32_t>;
	check(refused([](Words &w) { w[4] = 22; }), "a shape that is not known");
	check(refused([](Words &w) { w[3] |= 0xFF; }), "a texture that is no symbol");
	check(refused([](Words &w) { w[3] |= 0xFF0000; }), "too many colors");
	check(refused([](Words &w) { w[51] = 0xFFFC0000; }), "colors outside");
	check(refused([](Words &w) { w[8] = bits(std::numeric_limits<float>::quiet_NaN()); }), "not a number");
	check(refused([](Words &w) { w[44] = w[45] = 0; }), "no life");
	check(refused([](Words &w) { w[45] = bits(1000); }), "too long a life");
	check(refused([](Words &w) { w.resize(40); }), "too short");
	std::mt19937 random(5);
	for (int i = 0; i < 20000; ++i) {
		formats::Command broken = particles(1, i % 2 == 0 ? 1 : 3);
		for (int k = 0; k < 3; ++k) {
			broken.operands[random() % broken.operands.size()] = static_cast<std::uint32_t>(random());
		}
		(void)formats::parseEmitter(one, broken);
	}
}

apps::Effects make(std::vector<formats::Script> scripts) { return apps::Effects({*formats::parseFtb2WeaponEffects(makeWeapons()), *formats::parseMaterials(makeMaterials())}, {std::move(scripts)}); }

void testShowing() {
	constexpr float kStep = 1 / 60.0f;
	const sim::Vector eye{0, 0, -50}, here{0, 0, 0}, way{0, 0, 1};
	apps::Effects effects = make({script(kFlash, {particles(2)}), script(kFarFlash, {particles(1)}), script(kRock, {particles(5)})});
	check(effects.textures() == std::set<std::uint32_t>{kTexture}, "textures");
	effects.flash(kGun, here, way, eye);
	effects.step(kStep);
	check(effects.alive() == 2, "near");
	auto shown = effects.shown(eye, 0, 0);
	check(shown.vertices.size() == 8 && shown.indices.size() == 12 && shown.runs.size() == 1 && shown.runs[0].texture == kTexture && shown.runs[0].count == 12, "drawn");
	check(close(shown.vertices[0].position[2], 2) && shown.vertices[0].color == std::array<std::uint8_t, 4>{255, 255, 255, 255}, "in front, and no more than white");
	// 100 a second to the front, of which half of 20 as a share goes in a second.
	float gone = 0, speed = 100;
	for (int i = 0; i < 15; ++i) {
		effects.step(kStep);
		speed *= std::exp(-10 * kStep);
		gone += speed * kStep;
	}
	shown = effects.shown(eye, 0, 0);
	const auto &v = shown.vertices;
	const float middle = (v[0].position[2] + v[2].position[2]) / 2, edge = std::hypot(v[0].position[0] - v[1].position[0], v[0].position[1] - v[1].position[1], v[0].position[2] - v[1].position[2]);
	check(close(middle, 2 + gone, 0.01f), "how far it goes");
	check(close(edge, 2 * 0.5f * 2, 0.01f) && std::abs(static_cast<int>(v[0].color[3]) - 127) <= 1, "half way between its sizes and colors");
	for (int i = 0; i < 20; ++i) {
		effects.step(kStep);
	}
	check(effects.alive() == 0 && effects.shown(eye, 0, 0).vertices.empty(), "then it is gone");

	effects.flash(kGun, {0, 0, 200}, way, eye);
	effects.step(kStep);
	check(effects.alive() == 1, "far");
	effects.clear();
	check(effects.alive() == 0, "cleared");
	effects.flash(kGun, {0, 0, 2000}, way, eye);
	effects.flash(kGun + 1, here, way, eye);
	effects.strike(kGun, 0, here, way, eye);
	effects.strike(kGun, 99, here, way, eye);
	effects.step(kStep);
	check(effects.alive() == 0, "too far, of another weapon, on another material, and on none");
	effects.strike(kGun, 1, here, {0, 1, 0}, eye);
	effects.step(kStep);
	check(effects.alive() == 5 && close(effects.shown(eye, 0, 0).vertices[0].position[1] + effects.shown(eye, 0, 0).vertices[2].position[1], 4, 0.5f), "away from what is struck");

	// From far away it fades.
	effects.clear();
	effects.strike(kGun, 1, here, {0, 1, 0}, {0, 0, -350});
	effects.step(kStep);
	check(std::abs(static_cast<int>(effects.shown({0, 0, -350}, 0, 0).vertices[0].color[3]) - 127) < 3 && effects.shown({0, 0, -450}, 0, 0).vertices.empty(), "fades");
}

void testScripts() {
	constexpr float kStep = 1 / 60.0f;
	const sim::Vector eye{0, 0, -50};
	const auto count = [&](std::vector<formats::Script> scripts, int steps = 1) {
		apps::Effects effects = make(std::move(scripts));
		effects.flash(kGun, {}, {0, 0, 1}, eye);
		std::size_t most = 0;
		for (int i = 0; i < steps; ++i) {
			effects.step(kStep);
			most = std::max(most, effects.alive());
		}
		return most;
	};
	using formats::Op;
	const auto wait = command(Op::Wait, {9, bits(0.25f)});
	check(count({script(kFlash, {wait, particles(1)})}) == 0 && count({script(kFlash, {wait, particles(1)})}, 20) == 1, "waits");
	check(count({script(kFlash, {command(Op::CallAnimation, {0x02000001}), particles(1)}, kRock), script(kRock, {particles(3)})}, 2) == 4, "calls another");
	check(count({script(kFlash, {command(Op::CallAnimation, {0x00000001})}), script(kRock, {})}, 100) == 0, "one that calls itself");
	check(count({script(kFlash, {command(Op::Loop, {1, 0xFFFFFFFF}), particles(1)})}) == 0, "does not go round");
	formats::Script blocks = script(kFlash, {command(Op::CallSequence, {1})});
	blocks.blocks.push_back({kTexture, false, {particles(2)}});
	blocks.blocks.push_back({9, false, {particles(7)}});
	check(count({blocks}, 2) == 2, "a block that is called, and not one that is not");
	// One source of one goes on for as long as is waited then, if there is a time between two.
	formats::Command source = particles(1);
	source.operands[32] = bits(0.125f);
	source.operands[44] = source.operands[45] = bits(5);
	const auto longer = command(Op::Wait, {9, bits(0.5f)});
	check(count({script(kFlash, {source, longer})}, 60) == 4 && count({script(kFlash, {source})}, 60) == 1 && count({script(kFlash, {source, particles(1), longer})}, 60) == 2, "goes on while it waits");
	formats::Command quick = source;
	quick.operands[32] = bits(0.001f);
	check(count({script(kFlash, {quick, longer})}, 60) == 1, "not one with next to no time between two, as of hits");
	formats::Command several = particles(3);
	several.operands[32] = bits(0.125f);
	several.operands[44] = several.operands[45] = bits(5);
	check(count({script(kFlash, {several, longer})}, 60) == 3, "not one of several");
	// One of two arms.
	const auto chosen = [&](float first) {
		formats::Command a = command(Op::If), b = command(Op::ElseIf), c = command(Op::Else), end = command(Op::EndIf);
		a.conditions = {command(Op::Random, {bits(first)})};
		b.conditions = {command(Op::Random, {bits(0)})};
		a.next = 2;
		a.end = b.end = c.end = 6;
		b.next = 4;
		c.next = 6;
		return count({script(kFlash, {a, particles(1), b, particles(2), c, particles(4), end, particles(8)})});
	};
	check(chosen(1) == 9 && chosen(0) == 12, "arms");
	check(count({script(kFlash, std::vector<formats::Command>(200, particles(64)))}, 3) <= 1024, "no more than there is room for");
}

// A shot: its flash and smoke, and through a suppressor in FTB2 neither, in FTB1 the smoke (docs/re/effects.md).
void testFire() {
	constexpr std::uint32_t kSmoke = 0xF3;
	const sim::Vector eye{0, 0, -50};
	const auto alive = [&](bool quiet, bool quietSmokes, bool own = false, bool ownFlash = true) {
		formats::WeaponEffects weapons;
		weapons.effects = {{0, 150, formats::kEffectFlash, kFlash, 0}, {0, 150, formats::kEffectSmoke, kSmoke, 0}};
		weapons.weapons = {{kGun, {0, 1}}};
		weapons.quietSmokes = quietSmokes;
		weapons.ownFlash = ownFlash;
		apps::Effects effects({weapons, {}}, {{script(kFlash, {particles(2)}), script(kSmoke, {particles(3)})}});
		effects.fire(kGun, quiet, own, {}, {0, 0, 1}, eye);
		effects.step(1 / 60.0f);
		return effects.alive();
	};
	check(alive(false, false) == 5 && alive(false, true) == 5, "a flash and smoke");
	check(alive(true, false) == 0, "suppressed in FTB2: neither");
	check(alive(true, true) == 3, "suppressed in FTB1: the smoke");
	check(alive(false, true, true, true) == 5 && alive(false, true, false, false) == 5, "the player's in FTB2, and others' in FTB1: a flash");
	check(alive(false, true, true, false) == 3, "the player's in FTB1: the smoke alone");
	check(formats::kEffects004.quietSmokes && !formats::kEffects190.quietSmokes && !formats::kEffects004.ownFlash && formats::kEffects190.ownFlash, "as each game's layout says");
}

void testStruck() {
	const auto wall = [](float z, std::uint32_t material) { return formats::CollisionPolygon{{{-50, 0, z}, {50, 0, z}, {50, 100, z}, {-50, 100, z}}, material}; };
	const std::vector<formats::CollisionPolygon> walls{wall(10, 2), wall(20, 7), wall(30, 15), wall(40, 11)};
	const sim::Ground ground(walls);
	const sim::Vector from{0, 50, 0}, to{0, 50, 100};
	check(close(ground.open(from, to), 0.4f), "what only stops walking, and water, stop no shot");
	const auto struck = ground.struck(from, to);
	check(struck && struck->material == 15 && close(struck->part, 0.3f) && close(struck->normal[2], -1), "water is struck");
	const auto back = ground.struck(to, from);
	check(back && back->material == 11 && close(back->normal[2], 1), "from the other side");
	check(!ground.struck(from, {0, 50, 25}), "nothing");
}

}  // namespace

void testWentOff() {
	const std::vector<sim::Thrown> all{{0, {1, 2, 3}, {}, 2}, {1, {4, 5, 6}, {}, sim::rules::kStep / 2}};
	const auto out = apps::wentOff(all);
	check(out.size() == 1 && out[0] == all[1], "what has no time left goes off");
	check(apps::wentOff({}).empty(), "nothing does when nothing flies");
}

int main() {
	testFire();
	testWentOff();
	testParsing();
	testEmitter();
	testShowing();
	testScripts();
	testStruck();
	if (failures == 0) {
		std::puts("effects: ok");
	}
	return failures == 0 ? 0 : 1;
}
