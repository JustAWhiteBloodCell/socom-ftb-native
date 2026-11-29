// Shows a level or model of a disc. Fireteam Bravo 2 only.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <optional>
#include <sstream>
#include <tuple>

#include "assets/library.h"
#include "formats/names.h"
#include "platform/window.h"

using namespace socom;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "%s\n", message.c_str());
	return 1;
}

render::Blend blendOf(std::uint8_t mode) {
	switch (mode) {
	case 0: return render::Blend::AddPlain;
	case 2: return render::Blend::Mix;
	case 4: return render::Blend::Add;
	case 5: return render::Blend::Subtract;
	default: return render::Blend::None;
	}
}

// An asset's triangles and textures in the renderer's terms.
struct Drawable {
	std::vector<render::Vertex> vertices;
	std::map<std::uint32_t, render::Texture> textures;
	std::vector<render::Batch> batches;
	std::vector<std::size_t> source;  // of each batch, its place in the model
	std::size_t late = 0;             // the first of the batches that are drawn at the end

	// Puts the late batches in order, the farthest first.
	void sort(const assets::Asset &asset, const std::array<float, 3> &eye) {
		const auto distance = [&](std::size_t i) {
			float sum = 0;
			for (std::size_t axis = 0; axis < 3; ++axis) {
				const float d = asset.model.batches[i].material.middle[axis] - eye[axis];
				sum += d * d;
			}
			return sum;
		};
		std::vector<std::pair<std::size_t, render::Batch>> end;
		for (std::size_t i = late; i < batches.size(); ++i) {
			end.emplace_back(source[i], batches[i]);
		}
		std::ranges::stable_sort(end, [&](const auto &a, const auto &b) { return distance(a.first) > distance(b.first); });
		for (std::size_t i = late; i < batches.size(); ++i) {
			std::tie(source[i], batches[i]) = end[i - late];
		}
	}

	// Moves the textures that move. Batches are in another order than the model's, so each knows which it is.
	void scroll(const assets::Asset &asset, float seconds) {
		for (std::size_t i = 0; i < batches.size(); ++i) {
			const auto &speed = asset.model.batches[source[i]].material.scroll;
			for (std::size_t axis = 0; axis < 2; ++axis) {
				// Kept small: far from 0 a float is too coarse for coordinates.
				batches[i].material.uvShift[axis] = std::fmod(speed[axis] * seconds, 1.0f);
			}
		}
	}

	static std::expected<Drawable, render::Error> make(render::Renderer &renderer, const assets::Asset &asset) {
		Drawable out;
		out.vertices.reserve(asset.model.vertices.size());
		for (const convert::Model::Vertex &v : asset.model.vertices) {
			out.vertices.push_back({v.position, v.color, v.uv});
		}
		for (const auto &[hash, texture] : asset.textures) {
			auto made = renderer.makeTexture({{texture.picture.width, texture.picture.height}, texture.picture.rgba},
											 {render::Filter::Linear, texture.clamped[0], texture.clamped[1]});
			if (!made) {
				return std::unexpected(made.error());
			}
			out.textures.emplace(hash, std::move(*made));
		}
		for (const convert::Model::Batch &batch : asset.model.batches) {
			const auto texture = out.textures.find(batch.material.texture);
			render::Material material{.hideClockwise = batch.material.culled, .writeDepth = batch.material.writesDepth, .fogged = batch.material.fogged, .discardClear = true};
			material.blend = render::Blend::Mix;
			if (texture != out.textures.end()) {
				material.texture = &texture->second;
				material.blend = blendOf(asset.textures.at(batch.material.texture).blend);
			}
			out.batches.push_back({batch.first, batch.count, material});
		}
		// Late batches last; they are sorted for each picture.
		for (std::size_t i = 0; i < out.batches.size(); ++i) {
			out.source.push_back(i);
		}
		const auto late = std::ranges::stable_partition(out.source, [&](std::size_t i) { return !drawnLate(asset, asset.model.batches[i]); });
		out.late = out.source.size() - late.size();
		std::vector<render::Batch> sorted;
		for (const std::size_t i : out.source) {
			sorted.push_back(out.batches[i]);
		}
		out.batches = std::move(sorted);
		return out;
	}
};

// Where a transform looks from: the point it gives x, y and w of 0.
std::array<float, 3> eyeOf(const render::Matrix &m) {
	const std::array<std::array<float, 4>, 3> rows{{{m[0], m[4], m[8], m[12]}, {m[1], m[5], m[9], m[13]}, {m[3], m[7], m[11], m[15]}}};
	const auto determinant = [&](std::size_t a, std::size_t b, std::size_t c) {
		return rows[0][a] * (rows[1][b] * rows[2][c] - rows[1][c] * rows[2][b]) - rows[0][b] * (rows[1][a] * rows[2][c] - rows[1][c] * rows[2][a]) +
			   rows[0][c] * (rows[1][a] * rows[2][b] - rows[1][b] * rows[2][a]);
	};
	const float all = determinant(0, 1, 2);
	if (!std::isnormal(all)) {
		return {};
	}
	return {-determinant(3, 1, 2) / all, -determinant(0, 3, 2) / all, -determinant(0, 1, 3) / all};
}

struct Camera {
	std::array<float, 3> position{};
	float yaw = 0;    // around y; 0 looks along -z
	float pitch = 0;  // up is positive
	float speed = 1;
	float size = 1;  // of what is shown

	std::array<float, 3> forward() const {
		return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
	}
	void move(float ahead, float right, float up) {
		const auto f = forward();
		for (std::size_t i = 0; i < 3; ++i) {
			const float r = i == 0 ? std::cos(yaw) : i == 2 ? std::sin(yaw) : 0;
			position[i] += (f[i] * ahead + r * right + (i == 1 ? up : 0)) * speed;
		}
	}

	// Looks at the middle of a model. The distance is in sizes of it. Medians: a level's sky reaches far out.
	static Camera over(const convert::Model &model, float yaw, float pitch, float distance) {
		Camera camera;
		if (model.vertices.empty()) {
			return camera;
		}
		std::array<float, 3> middle{};
		float spread = 0;
		for (std::size_t axis = 0; axis < 3; ++axis) {
			std::vector<float> values;
			for (const auto &v : model.vertices) {
				if (std::isfinite(v.position[axis])) {
					values.push_back(v.position[axis]);
				}
			}
			if (values.empty()) {
				continue;
			}
			std::ranges::sort(values);
			middle[axis] = values[values.size() / 2];
			spread = std::max(spread, values[values.size() * 9 / 10] - values[values.size() / 10]);
		}
		camera.size = std::max(spread, 0.01f);
		camera.speed = camera.size * 0.01f;
		camera.yaw = yaw;
		camera.pitch = pitch;
		camera.position = middle;
		const auto f = camera.forward();
		for (std::size_t i = 0; i < 3; ++i) {
			camera.position[i] -= f[i] * camera.size * distance;
		}
		return camera;
	}

	render::Matrix matrix() const {
		const float near = size * 0.005f, far = size * 12, focal = 1.6f;
		const float aspect = static_cast<float>(render::kPspScreen.width) / static_cast<float>(render::kPspScreen.height);
		const auto f = forward();
		const std::array<float, 3> r{std::cos(yaw), 0, std::sin(yaw)};
		const std::array<float, 3> u{r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]};
		render::Matrix m{};
		for (std::size_t c = 0; c < 3; ++c) {
			m[4 * c + 0] = focal / aspect * r[c];
			m[4 * c + 1] = -focal * u[c];
			m[4 * c + 2] = far / (far - near) * f[c];
			m[4 * c + 3] = f[c];
		}
		const auto dot = [&](const std::array<float, 3> &a) { return a[0] * position[0] + a[1] * position[1] + a[2] * position[2]; };
		m[12] = -focal / aspect * dot(r);
		m[13] = focal * dot(u);
		m[14] = -far / (far - near) * (dot(f) + near);
		m[15] = -dot(f);
		return m;
	}
};

const char *const kUsage =
	"usage: socom_assets_view IMAGE                         lists the files with models\n"
	"       socom_assets_view IMAGE FILE [--mesh N] [--mode accurate|enhanced] [--play] [--names FILE] [--clip TEXT] [--action NAME [--kind N] [--style NAME]] [--no-fog] [--look YAW PITCH DISTANCE] [--frames N] [--picture OUT.ppm [--at SECONDS] [--matrix 16 NUMBERS]]\n"
	"  --names reads names of animations, one a line; --clip plays the first whose name has TEXT in\n"
	"  it, or the one with that number.\n"
	"  --action plays what a kind of character (the first that can) does for an action: its name, or its hash as 0x and eight digits.\n"
	"  --look sets where the camera starts: angles in radians, and how many sizes of the model away.\n"
	"  --picture draws one picture without a window, at a time (0); --matrix gives its transform, column by column.\n"
	"  FILE is any part of a path in the list. Drag or arrow keys look, W A S D Q E move, wheel changes speed,\n"
	"  N P step through entries, K L through an entry's meshes, M changes mode, R resets the camera, H shows or\n"
	"  hides what a mission starts without, T G play the next or previous animation, B stops it, F turns\n"
	"  fog on and off, Escape quits.\n";

}  // namespace

int main(int argc, char **argv) {
	long frames = -1;
	std::optional<unsigned long> kind;
	std::optional<std::size_t> mesh;
	float pictureTime = 0, yaw = 0, pitch = -0.45f, distance = 1.2f;
	bool play = false, foggy = true;
	std::string image, wanted, picture, namesFile, clipText, actionText, styleText;
	std::optional<render::Matrix> matrix;
	auto settings = render::Settings::enhanced();
	for (int i = 1; i < argc; ++i) {
		const std::string arg = argv[i];
		if (arg == "--no-fog") {
			foggy = false;
		} else if (arg == "--play") {
			play = true;
		} else if (arg == "--names" && i + 1 < argc) {
			namesFile = argv[++i];
		} else if (arg == "--clip" && i + 1 < argc) {
			clipText = argv[++i];
		} else if (arg == "--frames" && i + 1 < argc) {
			frames = std::strtol(argv[++i], nullptr, 10);
		} else if (arg == "--picture" && i + 1 < argc) {
			picture = argv[++i];
		} else if (arg == "--mesh" && i + 1 < argc) {
			const long number = std::strtol(argv[++i], nullptr, 10);
			if (number < 1) {
				return fail(kUsage);
			}
			mesh = static_cast<std::size_t>(number) - 1;
		} else if (arg == "--action" && i + 1 < argc) {
			actionText = argv[++i];
		} else if (arg == "--style" && i + 1 < argc) {
			styleText = argv[++i];
		} else if (arg == "--kind" && i + 1 < argc) {
			kind = std::strtoul(argv[++i], nullptr, 10);
		} else if (arg == "--look" && i + 3 < argc) {
			yaw = std::strtof(argv[++i], nullptr);
			pitch = std::strtof(argv[++i], nullptr);
			distance = std::strtof(argv[++i], nullptr);
		} else if (arg == "--at" && i + 1 < argc) {
			pictureTime = std::strtof(argv[++i], nullptr);
		} else if (arg == "--matrix" && i + 16 < argc) {
			matrix.emplace();
			for (float &value : *matrix) {
				value = std::strtof(argv[++i], nullptr);
			}
		} else if (arg == "--mode" && i + 1 < argc) {
			settings = std::strcmp(argv[++i], "accurate") == 0 ? render::Settings::accurate() : render::Settings::enhanced();
		} else if (image.empty() && !arg.starts_with("--")) {
			image = arg;
		} else if (wanted.empty() && !arg.starts_with("--")) {
			wanted = arg;
		} else {
			return fail(kUsage);
		}
	}
	if (image.empty()) {
		return fail(kUsage);
	}
	formats::Names names;
	if (!namesFile.empty()) {
		std::ifstream in(namesFile, std::ios::binary);
		std::ostringstream text;
		if (!in || !(text << in.rdbuf())) {
			return fail("cannot read names from " + namesFile);
		}
		names = formats::parseNames(text.str());
	}
	const auto nameOf = [&names](std::uint32_t hash) {
		const auto found = names.find(hash);
		return found == names.end() ? std::string("no name") : found->second;
	};
	const auto directory = cache::userCacheDirectory();
	auto store = directory ? cache::Store::open(*directory) : std::unexpected(std::string("no cache directory: set XDG_CACHE_HOME or HOME"));
	if (!store) {
		return fail(store.error());
	}
	auto opened = assets::Library::open(image, std::move(*store));
	if (!opened) {
		return fail(opened.error().message);
	}
	assets::Library &library = **opened;
	if (wanted.empty()) {
		for (const std::string &file : library.files()) {
			const auto entries = library.entries(file);
			if (entries && !entries->empty()) {
				const auto levels = std::ranges::count(*entries, std::string("ISLE"), &assets::EntryInfo::type);
				std::printf("%s: %zu entries%s\n", file.c_str(), entries->size(), levels != 0 ? ", a level" : "");
			}
		}
		return 0;
	}
	std::string file;
	std::vector<assets::EntryInfo> entries;
	for (const std::string &candidate : library.files()) {
		const auto found = candidate.contains(wanted) ? library.entries(candidate) : std::unexpected(disc::Error{});
		if (found && !found->empty()) {
			file = candidate;
			entries = *found;
			break;
		}
	}
	if (entries.empty()) {
		return fail("no file with models has \"" + wanted + "\" in its path");
	}

	std::size_t entry = 0;
	bool atStart = true;
	std::optional<std::size_t> clip = play && !library.clips().empty() ? std::optional<std::size_t>(0) : std::nullopt;
	if (!clipText.empty()) {
		const auto &all = library.clips();
		const auto found = std::ranges::find_if(all, [&](const formats::Clip &c) { return std::to_string(c.number) == clipText || (names.contains(c.hash) && names.at(c.hash).contains(clipText)); });
		if (found == all.end()) {
			return fail("no animation has \"" + clipText + "\" in its name, or as its number; names come from --names");
		}
		clip = static_cast<std::size_t>(found - all.begin());
	}
	if (!actionText.empty()) {
		const auto &set = library.animationSet();
		if (!set) {
			return fail(set.error().message);
		}
		const auto hashOf = [](const std::string &text) {
			return text.size() == 10 && text.starts_with("0x") ? static_cast<std::uint32_t>(std::strtoul(text.c_str(), nullptr, 16)) : formats::nameHash(text);
		};
		const formats::AnimationSet::Record *record = nullptr;
		for (std::uint32_t k = 0; k < set->kinds.size() && record == nullptr; ++k) {
			record = !kind || *kind == k ? set->find(k, hashOf(actionText)) : nullptr;
		}
		if (record == nullptr) {
			return fail("the action " + actionText + " is not one of " + (kind ? "kind " + std::to_string(*kind) : std::string("any kind")));
		}
		// Without a style its hash is of an empty name, which is none of the styles: so the first.
		const auto choices = set->choices(*record, hashOf(styleText));
		for (const auto &choice : choices) {
			const auto place = library.clipOf(choice.clip);
			std::printf("%s plays number %u, weight %.3f: %s\n", actionText.c_str(), choice.clip, static_cast<double>(choice.weight),
						place ? nameOf(library.clips()[*place].hash).c_str() : "no clip, or an empty one");
		}
		clip = library.clipOf(formats::pick(choices, 0));
		if (!clip) {
			return fail("nothing to play: the clip is empty or not on the disc");
		}
	}
	assets::Asset asset;
	const auto loadAsset = [&]() -> std::expected<void, std::string> {
		auto loaded = library.load(file, entries[entry].index, mesh, atStart);
		if (!loaded) {
			return std::unexpected(loaded.error().message);
		}
		asset = std::move(*loaded);
		std::printf("%s, entry %zu of %zu, %s %s", file.c_str(), entry + 1, entries.size(), entries[entry].type.c_str(), entries[entry].name.c_str());
		std::printf(mesh ? ", mesh %zu of %zu" : "", mesh ? *mesh + 1 : 0, asset.meshes);
		std::printf(": %zu triangles, %zu textures, %zu missing", asset.model.indices.size() / 3, asset.textures.size(), asset.missingTextures);
		std::printf(asset.placements + asset.objects != 0 ? ", %zu placements, %zu objects, %zu hidden\n" : "\n", asset.placements, asset.objects, asset.hidden);
		if (!asset.lights.empty()) {
			std::printf("  lit as in %s\n", asset.lights.c_str());
		}
		for (const auto &[reason, count] : asset.refused) {
			std::printf("  refused %d: %s\n", count, reason.c_str());
		}
		std::fflush(stdout);
		return {};
	};
	if (auto done = loadAsset(); !done) {
		return fail(done.error());
	}
	if (mesh && *mesh >= asset.meshes) {
		return fail("there is no mesh " + std::to_string(*mesh + 1) + ", only " + std::to_string(asset.meshes));
	}
	Camera camera = Camera::over(asset.model, yaw, pitch, distance);
	const auto fog = [&]() -> render::Fog {
		return foggy && asset.fog ? render::Fog{asset.fog->color, asset.fog->start, asset.fog->end} : render::Fog{};
	};
	// What is too far to see looks like the fog.
	const auto clear = [&]() -> std::array<float, 4> {
		const auto c = asset.fog ? asset.fog->color : std::array{0.25f, 0.3f, 0.35f};
		return {c[0], c[1], c[2], 1};
	};

	const auto animate = [&](Drawable &drawable, const render::Matrix &seen, float seconds) {
		// Only vertices move: the triangles and materials stay as they are.
		const convert::Model moved = clip && !asset.pieces.empty() ? assets::posed(asset, library.clips()[*clip], seconds) : convert::Model{};
		const convert::Model &shown = moved.vertices.empty() ? asset.model : moved;
		for (std::size_t i = 0; i < drawable.vertices.size(); ++i) {
			drawable.vertices[i].position = shown.vertices[i].position;
			drawable.vertices[i].color = shown.vertices[i].color;
		}
		drawable.sort(asset, eyeOf(seen));
		drawable.scroll(asset, seconds);
	};

	if (!picture.empty()) {
		auto device = render::Device::create({.instanceExtensions = {}});
		if (!device) {
			return fail(device.error().message);
		}
		auto renderer = render::Renderer::create(**device, settings);
		auto drawable = renderer ? Drawable::make(*renderer, asset) : std::unexpected(renderer.error());
		if (drawable) {
			animate(*drawable, matrix.value_or(camera.matrix()), pictureTime);
		}
		auto drawn = drawable ? renderer->render({drawable->vertices, asset.model.indices, matrix.value_or(camera.matrix()), clear(), drawable->batches, fog()})
							  : std::unexpected(drawable.error());
		if (!drawn) {
			return fail(drawn.error().message);
		}
		std::ofstream out(picture, std::ios::binary);
		out << "P6\n" << drawn->extent.width << ' ' << drawn->extent.height << "\n255\n";
		for (std::size_t i = 0; i < drawn->rgba.size(); ++i) {
			if (i % 4 != 3) {
				out.put(static_cast<char>(drawn->rgba[i]));
			}
		}
		return out.flush() ? 0 : fail(picture + ": cannot write");
	}

	auto window = platform::Window::create("socom-me", {960, 544});
	if (!window) {
		return fail(window.error().message);
	}
	std::printf("%s\n", (*window)->device().name().c_str());
	std::optional<render::Renderer> renderer;
	std::optional<Drawable> drawable;
	const auto remake = [&](bool newRenderer) -> std::expected<void, render::Error> {
		drawable.reset();
		if (newRenderer) {
			renderer.reset();
			auto made = render::Renderer::create((*window)->device(), settings);
			if (!made) {
				return std::unexpected(made.error());
			}
			renderer.emplace(std::move(*made));
			std::printf("%ux%u, %u samples\n", renderer->extent().width, renderer->extent().height, renderer->samples());
			std::fflush(stdout);
		}
		auto made = Drawable::make(*renderer, asset);
		if (!made) {
			return std::unexpected(made.error());
		}
		drawable.emplace(std::move(*made));
		return {};
	};
	if (auto done = remake(true); !done) {
		return fail(done.error().message);
	}
	for (long frame = 0; frames < 0 || frame < frames; ++frame) {
		bool clipChanged = frame == 0 && clip;
		bool reload = false, keepCamera = false, remakeRenderer = false;
		SDL_Event event;
		while (SDL_PollEvent(&event)) {
			switch (event.type) {
			case SDL_EVENT_QUIT: return 0;
			case SDL_EVENT_MOUSE_MOTION:
				if ((event.motion.state & SDL_BUTTON_LMASK) != 0) {
					camera.yaw += event.motion.xrel * 0.005f;
					camera.pitch = std::clamp(camera.pitch - event.motion.yrel * 0.005f, -1.55f, 1.55f);
				}
				break;
			case SDL_EVENT_MOUSE_WHEEL: camera.speed *= std::pow(1.2f, event.wheel.y); break;
			case SDL_EVENT_KEY_DOWN:
				switch (event.key.key) {
				case SDLK_ESCAPE: return 0;
				case SDLK_M:
					settings = settings == render::Settings::accurate() ? render::Settings::enhanced() : render::Settings::accurate();
					remakeRenderer = true;
					break;
				case SDLK_H:
					atStart = !atStart;
					reload = true;
					keepCamera = true;
					break;
				case SDLK_T:
				case SDLK_G:
					if (const std::size_t count = library.clips().size(); count != 0) {
						const std::size_t step = event.key.key == SDLK_T ? 1 : count - 1;
						clip = clip ? (*clip + step) % count : 0;
						clipChanged = true;
					}
					break;
				case SDLK_F: foggy = !foggy; break;
				case SDLK_B: clip.reset(); break;
				case SDLK_R: camera = Camera::over(asset.model, yaw, pitch, distance); break;
				case SDLK_N:
				case SDLK_P:
					entry = (entry + (event.key.key == SDLK_N ? 1 : entries.size() - 1)) % entries.size();
					mesh.reset();
					reload = true;
					break;
				case SDLK_K:
				case SDLK_L:
					// Before the first mesh, and after the last, come all of them.
					if (asset.meshes != 0) {
						const std::size_t count = asset.meshes + 1, now = mesh ? *mesh + 1 : 0;
						const std::size_t next = (now + (event.key.key == SDLK_L ? 1 : count - 1)) % count;
						mesh = next == 0 ? std::nullopt : std::optional(next - 1);
						reload = true;
					}
					break;
				default: break;
				}
				break;
			default: break;
			}
		}
		if (reload) {
			if (auto done = loadAsset(); !done) {
				return fail(done.error());
			}
			if (!keepCamera) {
				camera = Camera::over(asset.model, yaw, pitch, distance);
			}
		}
		if (reload || remakeRenderer) {
			if (auto done = remake(remakeRenderer); !done) {
				return fail(done.error().message);
			}
		}
		if (clipChanged) {
			const formats::Clip &now = library.clips()[*clip];
			std::printf("animation %zu of %zu: %s, number %u, %08x, %zu frames, %.2f seconds\n", *clip + 1, library.clips().size(),
						nameOf(now.hash).c_str(), now.number, now.hash, now.frames,
						static_cast<double>(now.seconds));
			std::fflush(stdout);
		}
		animate(*drawable, camera.matrix(), static_cast<float>(SDL_GetTicks()) / 1000);
		const bool *keys = SDL_GetKeyboardState(nullptr);
		const auto axis = [&](SDL_Scancode plus, SDL_Scancode minus) { return (keys[plus] ? 1.0f : 0.0f) - (keys[minus] ? 1.0f : 0.0f); };
		camera.move(axis(SDL_SCANCODE_W, SDL_SCANCODE_S), axis(SDL_SCANCODE_D, SDL_SCANCODE_A), axis(SDL_SCANCODE_E, SDL_SCANCODE_Q));
		camera.yaw += axis(SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT) * 0.03f;
		camera.pitch = std::clamp(camera.pitch + axis(SDL_SCANCODE_UP, SDL_SCANCODE_DOWN) * 0.03f, -1.55f, 1.55f);
		if (auto done = (*window)->present(*renderer, {drawable->vertices, asset.model.indices, camera.matrix(), clear(), drawable->batches, fog()}); !done) {
			return fail(done.error().message);
		}
	}
	return 0;
}
