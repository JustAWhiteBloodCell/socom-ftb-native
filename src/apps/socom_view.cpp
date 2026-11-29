// Shows a turning textured cube, to exercise the renderer and the window. M switches mode, Escape quits.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>

#include "cube.h"
#include "platform/window.h"

using namespace socom;
using namespace socom::cube;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "%s\n", message.c_str());
	return 1;
}

}  // namespace

int main(int argc, char **argv) {
	long frames = -1;
	for (int i = 1; i < argc; ++i) {
		if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
			frames = std::strtol(argv[++i], nullptr, 10);
		} else {
			return fail("usage: socom_view [--frames N]   (with N, switches mode halfway and exits)");
		}
	}
	auto window = platform::Window::create("socom-me", {960, 544});
	if (!window) {
		return fail(window.error().message);
	}
	auto renderer = render::Renderer::create((*window)->device(), render::Settings::accurate());
	if (!renderer) {
		return fail(renderer.error().message);
	}
	std::printf("%s\n", (*window)->device().name().c_str());
	std::optional<render::Texture> pattern;
	const auto makeTextures = [&]() -> std::expected<void, render::Error> {
		auto made = renderer->makeTexture(makePattern(), {});
		if (!made) {
			return std::unexpected(made.error());
		}
		pattern = std::move(*made);
		return {};
	};
	if (auto done = makeTextures(); !done) {
		return fail(done.error().message);
	}
	const Cube cube = makeCube();
	const auto toggle = [&]() -> std::expected<void, render::Error> {
		const bool accurate = renderer->settings() == render::Settings::accurate();
		auto next = render::Renderer::create((*window)->device(), accurate ? render::Settings::enhanced() : render::Settings::accurate());
		if (!next) {
			return std::unexpected(next.error());
		}
		pattern.reset();
		*renderer = std::move(*next);
		if (auto done = makeTextures(); !done) {
			return done;
		}
		std::printf("%s: %ux%u, %u samples\n", accurate ? "enhanced" : "accurate", renderer->extent().width,
					renderer->extent().height, renderer->samples());
		return {};
	};
	for (long frame = 0; frames < 0 || frame < frames; ++frame) {
		bool wantToggle = frames > 0 && frame == frames / 2;
		SDL_Event event;
		while (SDL_PollEvent(&event)) {
			if (event.type == SDL_EVENT_QUIT || (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE)) {
				return 0;
			}
			wantToggle |= event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_M && !event.key.repeat;
		}
		if (wantToggle) {
			if (auto done = toggle(); !done) {
				return fail(done.error().message);
			}
		}
		const render::Batch batch{0, static_cast<std::uint32_t>(cube.indices.size()), {.texture = &*pattern}};
		const render::Scene scene{cube.vertices, cube.indices, makeTransform(static_cast<float>(frame) * 0.02f), {0.05f, 0.06f, 0.08f, 1}, {&batch, 1}, {}};
		if (auto done = (*window)->present(*renderer, scene); !done) {
			return fail(done.error().message);
		}
	}
	return 0;
}
