// A window to choose the disc image and settings in, which runs socom_menu with them.
// It is SDL's own drawing only, so that it opens and can tell what is wrong where the engine's graphics cannot start.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "launcher/form.h"
#include "platform/controls_page.h"
#include "user/directories.h"

using namespace socom;

namespace {

struct Destroy {
	void operator()(SDL_Window *window) const { SDL_DestroyWindow(window); }
	void operator()(SDL_Renderer *renderer) const { SDL_DestroyRenderer(renderer); }
	void operator()(SDL_Process *process) const { SDL_DestroyProcess(process); }
	void operator()(SDL_Gamepad *gamepad) const { SDL_CloseGamepad(gamepad); }
	void operator()(SDL_IOStream *stream) const { SDL_CloseIO(stream); }
	void operator()(SDL_Environment *environment) const { SDL_DestroyEnvironment(environment); }
	void operator()(SDL_Surface *surface) const { SDL_DestroySurface(surface); }
};
template <typename T>
using Owned = std::unique_ptr<T, Destroy>;

struct Sdl {
	Sdl() = default;
	Sdl(const Sdl &) = delete;
	Sdl &operator=(const Sdl &) = delete;
	~Sdl() { SDL_Quit(); }
};

int fail(const std::string &message) {
	std::fprintf(stderr, "%s\n", message.c_str());
	SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "socom-me", message.c_str(), nullptr);
	return 1;
}

platform::Scheme schemeOf(const launcher::Settings &settings) { return settings.controls == launcher::Controls::Legacy ? platform::Scheme::Legacy : platform::Scheme::Modern; }

launcher::Page pageOf(platform::ControlsPage &page) {
	auto list = page.list(launcher::Page::kRows);
	return {std::move(list.title), std::move(list.message), std::move(list.rows), list.at, std::move(list.keys)};
}

void draw(SDL_Renderer *renderer, const std::vector<launcher::Shape> &shapes) {
	SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
	SDL_RenderClear(renderer);
	for (const launcher::Shape &shape : shapes) {
		SDL_SetRenderDrawColor(renderer, shape.color.r, shape.color.g, shape.color.b, 255);
		if (shape.text.empty()) {
			const SDL_FRect box{shape.box.x, shape.box.y, shape.box.width, shape.box.height};
			SDL_RenderFillRect(renderer, &box);
			continue;
		}
		SDL_SetRenderScale(renderer, shape.size, shape.size);
		SDL_RenderDebugText(renderer, shape.box.x / shape.size, shape.box.y / shape.size, shape.text.c_str());
		SDL_SetRenderScale(renderer, 1, 1);
	}
}

// The answer of the dialog, which may come on another thread and after the window is gone.
void chosen(void *userdata, const char *const *files, int) {
	SDL_Event event{};
	event.type = static_cast<Uint32>(reinterpret_cast<std::uintptr_t>(userdata));
	event.user.code = files == nullptr ? 1 : 0;
	const char *said = files == nullptr ? SDL_GetError() : *files;
	event.user.data1 = said != nullptr ? SDL_strdup(said) : nullptr;
	if (!SDL_PushEvent(&event)) {
		SDL_free(event.user.data1);
	}
}

void browse(SDL_Window *window, const launcher::Settings &settings, Uint32 answer) {
	static constexpr SDL_DialogFileFilter kFilters[]{{"Disc images (ISO, CSO)", "iso;ISO;cso;CSO"}, {"All files", "*"}};
	const auto last = settings.images.empty() ? std::nullopt : launcher::pathOf(settings.images.front());
	const std::string before = last ? last->parent_path().string() : "";
	SDL_ShowOpenFileDialog(chosen, reinterpret_cast<void *>(static_cast<std::uintptr_t>(answer)), window, kFilters, static_cast<int>(std::size(kFilters)),
						   before.empty() ? nullptr : before.c_str(), false);
}

// The last line that a program wrote.
std::string lastLine(const std::filesystem::path &log) {
	std::ifstream in(log, std::ios::binary);
	std::string line, last;
	while (std::getline(in, line)) {
		if (!line.empty()) {
			last = line;
		}
	}
	return last;
}

// The programs that play are beside this one. What they write goes to the log, if there is one.
std::expected<Owned<SDL_Process>, std::string> run(const launcher::Form &form, const std::filesystem::path &log) {
	const char *base = SDL_GetBasePath();
	std::string program = std::string(base != nullptr ? base : "") + "socom_menu";
#ifdef _WIN32
	program += ".exe";
#endif
	std::vector<std::string> words = launcher::arguments(form.settings(), form.newCampaign());
	std::vector<const char *> pointers{program.c_str()};
	for (const std::string &word : words) {
		pointers.push_back(word.c_str());
	}
	pointers.push_back(nullptr);
	const Owned<SDL_Environment> environment(SDL_CreateEnvironment(true));
	if (environment == nullptr || !SDL_SetEnvironmentVariable(environment.get(), "SOCOM_RENDERER", launcher::renderer(form.settings().graphics), true)) {
		return std::unexpected(std::string(SDL_GetError()));
	}
	const Owned<SDL_IOStream> out(log.empty() ? nullptr : SDL_IOFromFile(log.string().c_str(), "wb"));
	const SDL_PropertiesID properties = SDL_CreateProperties();
	SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, pointers.data());
	SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, environment.get());
	if (out != nullptr) {
		SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_REDIRECT);
		SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_POINTER, out.get());
		SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
	}
	Owned<SDL_Process> process(SDL_CreateProcessWithProperties(properties));
	const std::string error = SDL_GetError();
	SDL_DestroyProperties(properties);
	if (process == nullptr) {
		return std::unexpected("cannot run " + program + ": " + error);
	}
	return process;
}

}  // namespace

int main(int argc, char **argv) {
	std::string image, picture;
	bool now = false, keys = false;
	for (int i = 1; i < argc; ++i) {
		const std::string arg = argv[i];
		if (arg == "--picture" && i + 1 < argc) {
			picture = argv[++i];
		} else if (arg == "--keys") {
			keys = true;
		} else if (arg == "--play") {
			now = true;
		} else if (image.empty() && !arg.starts_with("--")) {
			image = arg;
		} else {
			std::fprintf(stderr, "usage: socom_launcher [IMAGE] [--play] [--picture OUT.bmp] [--keys]\n  --play plays at once, as chosen before. --picture draws the window once and ends, with --keys the page of keys.\n");
			return 1;
		}
	}
	const Sdl sdl;
	if (!SDL_Init(SDL_INIT_VIDEO)) {
		return fail(std::string("no window: ") + SDL_GetError());
	}
	// Without gamepads there are still keys and a pointer.
	SDL_InitSubSystem(SDL_INIT_GAMEPAD);
	const auto directory = user::dataDirectory();
	const auto file = directory ? *directory / "launcher.cfg" : std::filesystem::path();
	const auto log = directory ? *directory / "last-run.log" : std::filesystem::path();
	launcher::Form form(file.empty() ? launcher::Settings{} : launcher::readFile(file));
	if (!image.empty()) {
		std::error_code error;
		const auto whole = std::filesystem::absolute(image, error);
		form.use(error ? image : whole.string());
	}

	constexpr int kTimes = 2;
	const Owned<SDL_Window> window(SDL_CreateWindow("socom-me", static_cast<int>(launcher::Form::kWidth) * kTimes, static_cast<int>(launcher::Form::kHeight) * kTimes,
													SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY));
	const Owned<SDL_Renderer> renderer(window != nullptr ? SDL_CreateRenderer(window.get(), nullptr) : nullptr);
	if (renderer == nullptr) {
		return fail(std::string("no window: ") + SDL_GetError());
	}
	SDL_SetRenderVSync(renderer.get(), 1);
	SDL_SetRenderLogicalPresentation(renderer.get(), static_cast<int>(launcher::Form::kWidth), static_cast<int>(launcher::Form::kHeight), SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
	if (!picture.empty()) {
		platform::Layout layout(schemeOf(form.settings()));
		platform::ControlsPage page(layout);
		draw(renderer.get(), keys ? launcher::draw(pageOf(page)) : form.draw());
		const Owned<SDL_Surface> drawn(SDL_RenderReadPixels(renderer.get(), nullptr));
		return drawn != nullptr && SDL_SaveBMP(drawn.get(), picture.c_str()) ? 0 : fail(std::string(picture) + ": " + SDL_GetError());
	}

	const Uint32 answer = SDL_RegisterEvents(1);
	Owned<SDL_Process> process;
	Owned<SDL_Gamepad> gamepad;
	bool open = true, dialog = false;
	const auto store = [&] {
		if (!file.empty()) {
			if (const std::string problem = launcher::writeFile(file, form.settings()); !problem.empty()) {
				form.say("the settings are not kept: " + problem);
			}
		}
	};
	// The page of keys, while it is open.
	std::optional<platform::Layout> layout;
	std::optional<platform::ControlsPage> page;
	const auto controlsFile = directory ? std::optional(*directory / "controls.conf") : std::nullopt;
	const auto closePage = [&] {
		if (page && page->takeChanged()) {
			const std::string problem = controlsFile ? platform::writeLayout(*controlsFile, *layout) : "no directory for them";
			form.say(problem.empty() ? "" : "the keys are not kept: " + problem);
		}
		page.reset();
		layout.reset();
	};
	const auto act = [&](launcher::Asked asked) {
		if (asked == launcher::Asked::Quit) {
			open = false;
		} else if (asked == launcher::Asked::Keys || asked == launcher::Asked::MenuKeys) {
			const auto scheme = asked == launcher::Asked::MenuKeys ? platform::Scheme::Menus : schemeOf(form.settings());
			layout = controlsFile ? platform::readLayout(*controlsFile, scheme) : platform::Layout(scheme);
			page.emplace(*layout);
		} else if (asked == launcher::Asked::Browse && !dialog) {
			dialog = true;
			browse(window.get(), form.settings(), answer);
		} else if (asked == launcher::Asked::Play) {
			form.say("");
			store();
			auto started = run(form, log);
			if (!started) {
				form.say(started.error());
				return;
			}
			process = std::move(*started);
			form.played();
			// Both would listen to one gamepad.
			gamepad.reset();
			SDL_HideWindow(window.get());
		}
	};
	if (now) {
		if (form.disc().playable()) {
			act(launcher::Asked::Play);
		} else {
			form.say("no image to play");
		}
	}
	while (open || process != nullptr) {
		SDL_Event event;
		// Often enough to see that the game ended.
		constexpr Sint32 kWait = 100;
		for (bool any = SDL_WaitEventTimeout(&event, kWait); any; any = SDL_PollEvent(&event)) {
			if (event.type == answer) {
				char *said = static_cast<char *>(event.user.data1);
				dialog = false;
				if (said != nullptr && event.user.code == 0) {
					form.use(said);
					store();
				} else if (said != nullptr) {
					form.say(std::string("no file dialog: ") + said + ". Drop the file here instead");
				}
				SDL_free(said);
				continue;
			}
			if (event.type == SDL_EVENT_QUIT) {
				open = false;
			}
			if (process != nullptr) {
				continue;
			}
			SDL_ConvertEventToRenderCoordinates(renderer.get(), &event);
			if (page && event.type != SDL_EVENT_DROP_FILE && event.type != SDL_EVENT_GAMEPAD_ADDED && event.type != SDL_EVENT_GAMEPAD_REMOVED) {
				const bool left = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT && !page->waiting();
				if (event.type == SDL_EVENT_MOUSE_MOTION || left) {
					const auto row = event.type == SDL_EVENT_MOUSE_MOTION ? launcher::rowAt(event.motion.x, event.motion.y) : launcher::rowAt(event.button.x, event.button.y);
					// A click beside the list is for nothing.
					if (!row || !page->point(*row) || !left) {
						continue;
					}
				}
				if (page->handle(event) == platform::ControlsPage::Result::Closed) {
					closePage();
				}
				continue;
			}
			switch (event.type) {
			case SDL_EVENT_DROP_FILE: form.use(event.drop.data); store(); break;
			case SDL_EVENT_MOUSE_MOTION: form.point(event.motion.x, event.motion.y); break;
			case SDL_EVENT_MOUSE_BUTTON_DOWN:
				if (event.button.button == SDL_BUTTON_LEFT) {
					act(form.click(event.button.x, event.button.y));
				}
				break;
			case SDL_EVENT_GAMEPAD_ADDED:
				if (gamepad == nullptr) {
					gamepad.reset(SDL_OpenGamepad(event.gdevice.which));
				}
				break;
			case SDL_EVENT_GAMEPAD_REMOVED:
				if (gamepad != nullptr && SDL_GetGamepadID(gamepad.get()) == event.gdevice.which) {
					gamepad.reset();
				}
				break;
			case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
				switch (event.gbutton.button) {
				case SDL_GAMEPAD_BUTTON_DPAD_UP: form.move(-1); break;
				case SDL_GAMEPAD_BUTTON_DPAD_DOWN: form.move(1); break;
				case SDL_GAMEPAD_BUTTON_DPAD_LEFT: form.change(-1); break;
				case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: form.change(1); break;
				case SDL_GAMEPAD_BUTTON_SOUTH:
				case SDL_GAMEPAD_BUTTON_START: act(form.choose()); break;
				default: break;
				}
				break;
			case SDL_EVENT_KEY_DOWN:
				switch (event.key.key) {
				case SDLK_UP: form.move(-1); break;
				case SDLK_DOWN: form.move(1); break;
				case SDLK_TAB: form.move((event.key.mod & SDL_KMOD_SHIFT) != 0 ? -1 : 1); break;
				case SDLK_LEFT: form.change(-1); break;
				case SDLK_RIGHT: form.change(1); break;
				case SDLK_RETURN:
				case SDLK_KP_ENTER:
				case SDLK_SPACE:
					if (!event.key.repeat) {
						act(form.choose());
					}
					break;
				case SDLK_ESCAPE: open = false; break;
				default: break;
				}
				break;
			default: break;
			}
		}
		if (!open) {
			closePage();
		}
		int code = 0;
		if (process != nullptr && SDL_WaitProcess(process.get(), false, &code)) {
			process.reset();
			if (code != 0) {
				const std::string last = lastLine(log);
				form.say(last.empty() ? "The game ended with " + std::to_string(code) : last);
			}
			int count = 0;
			SDL_JoystickID *pads = SDL_GetGamepads(&count);
			if (count > 0) {
				gamepad.reset(SDL_OpenGamepad(pads[0]));
			}
			SDL_free(pads);
			if (open) {
				SDL_ShowWindow(window.get());
				SDL_RaiseWindow(window.get());
			}
		}
		if (process == nullptr && open) {
			draw(renderer.get(), page ? launcher::draw(pageOf(*page)) : form.draw());
			SDL_RenderPresent(renderer.get());
		}
	}
	store();
	return 0;
}
