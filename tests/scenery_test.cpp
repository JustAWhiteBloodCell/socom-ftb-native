#include <cstdio>
#include <numbers>
#include <string>

#include "apps/scenery.h"

using namespace socom;
using render::Picture;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

using Color = std::array<std::uint8_t, 4>;
constexpr Color kRed{255, 0, 0, 255}, kGreen{0, 255, 0, 255}, kBlue{0, 0, 255, 255}, kHalf{255, 255, 255, 128}, kBlack{0, 0, 0, 255};
constexpr render::Matrix kIdentity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

Color at(const Picture &p, float x, float y) {
	const auto px = static_cast<std::size_t>((x + 1) / 2 * static_cast<float>(p.extent.width));
	const auto py = static_cast<std::size_t>((y + 1) / 2 * static_cast<float>(p.extent.height));
	const std::size_t i = 4 * (py * p.extent.width + px);
	return {p.rgba[i], p.rgba[i + 1], p.rgba[i + 2], 255};
}

// A batch of one square.
convert::Model::Batch &square(assets::Asset &asset, float x0, float y0, float x1, float y1, float z, Color color) {
	convert::Model &model = asset.model;
	const auto base = static_cast<std::uint32_t>(model.vertices.size());
	model.vertices.insert(model.vertices.end(), {{{x0, y0, z}, color, {}}, {{x1, y0, z}, color, {}}, {{x1, y1, z}, color, {}}, {{x0, y1, z}, color, {}}});
	convert::Model::Batch batch{static_cast<std::uint32_t>(model.indices.size()), 6, {}};
	for (const std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) {
		model.indices.push_back(base + i);
	}
	model.batches.push_back(batch);
	return model.batches.back();
}

void test(const render::Device &device, const std::string &name) {
	auto renderer = render::Renderer::create(device, render::Settings::accurate());
	if (!renderer) {
		check(false, name + renderer.error().message);
		return;
	}
	// A red square on the left, a green one of node 7 in the middle, a blue one far outside on the right, and over the red one
	// something half transparent that is drawn at the end.
	assets::Asset level, person, thing;
	square(level, -0.9f, -0.5f, -0.5f, 0.5f, 0.5f, kRed);
	square(level, -0.2f, -0.2f, 0.2f, 0.2f, 0.5f, kGreen).below = 7;
	square(level, 5, -0.5f, 6, 0.5f, 0.5f, kBlue);
	convert::Model::Batch &late = square(level, -0.9f, -0.5f, -0.7f, 0.5f, 0.4f, kHalf);
	late.listed = true;
	late.material.translucent = true;
	square(person, 0.5f, -0.5f, 0.7f, 0.5f, 0.5f, kBlue);
	square(thing, 0.8f, -0.5f, 0.9f, 0.5f, 0.5f, kRed);
	const assets::Asset looks;
	auto scenery = apps::Scenery::make(*renderer, level, person, {{3, &thing}}, looks);
	if (!scenery) {
		check(false, name + scenery.error().message);
		return;
	}
	struct What {
		std::set<std::uint32_t> gone{};
		std::vector<sim::Ground::Turn> turns{};
		bool shown = true;
		render::Matrix seen = kIdentity;
		std::vector<apps::Crowd::Shown> others{};
	};
	std::size_t batches = 0, sent = 0;
	const auto draw = [&](const What &what) {
		scenery->update(level, person.model, what.others, what.gone, what.turns, what.shown, what.seen, 0);
		const render::Scene scene = scenery->scene(what.seen, {0, 0, 0, 1}, {});
		batches = scene.batches.size();
		sent = scene.vertices.size();
		auto drawn = renderer->render(scene);
		check(drawn.has_value(), name + (drawn ? "" : drawn.error().message));
		return drawn ? *drawn : Picture{{1, 1}, {0, 0, 0, 255}};
	};
	const Picture all = draw({});
	check(at(all, -0.6f, 0) == kRed && at(all, 0, 0) == kGreen && at(all, 0.6f, 0) == kBlue && at(all, 0.85f, 0) == kBlack, name + "the level and the character");
	check(at(all, -0.8f, 0)[0] == 255 && std::abs(at(all, -0.8f, 0)[1] - 128) < 2, name + "what is drawn late");
	check(batches == 3 && sent == 4, name + "squares of one kind are drawn together, what is not seen is not, and of the level nothing is sent");
	check(at(draw({.gone = {7}}), 0, 0) == kBlack && at(draw({}), 0, 0) == kGreen, name + "a node that is gone, and is back");
	check(at(draw({.shown = false}), 0.6f, 0) == kBlack, name + "without the character");
	check(at(draw({.others = {{3, thing.model}, {4, thing.model}}}), 0.85f, 0) == kRed, name + "others of a kind that is known");
	// Turned by a quarter about an axis at its right edge, out of where it was.
	const std::vector<sim::Ground::Turn> turns{{7, {0.2f, 0.2f, 0.5f}, {0, 0, 1}, std::numbers::pi_v<float> / 2}};
	const Picture turned = draw({.turns = turns});
	const auto &corner = sim::Ground::turned(turns[0], {0, 0, 0.5f});
	check(at(turned, corner[0], corner[1]) == kGreen, name + "a node that turns is seen");
	check(at(turned, -0.1f, -0.1f) == kBlack && sent == 10, name + "and is sent as it is");
	check(at(draw({}), -0.1f, -0.1f) == kGreen && sent == 4, name + "and turns back");
	// What was not seen comes in.
	render::Matrix right = kIdentity;
	right[12] = -5.5f;
	check(at(draw({.seen = right}), 0, 0) == kBlue, name + "elsewhere");
	const assets::Asset nothing;
	check(apps::Scenery::make(*renderer, nothing, nothing, {}, looks).has_value(), name + "an empty level");
}

}  // namespace

int main() {
	for (const auto &[api, name] : {std::pair{render::Api::Vulkan, std::string("vulkan ")}, std::pair{render::Api::OpenGl, std::string("opengl ")}}) {
		auto device = render::Device::create({.api = api, .software = true});
		if (!device) {
			std::fprintf(stderr, "%s\n", device.error().message.c_str());
			return 1;
		}
		test(**device, name);
	}
	return failures == 0 ? 0 : 1;
}
