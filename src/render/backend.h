#pragma once

#include <expected>
#include <memory>

#include "render/types.h"

namespace socom::render {

// What a texture is to the backend that made it.
struct TextureData {
	virtual ~TextureData() = default;
};

// An image on the device that repeats outside 0 to 1. Must be destroyed before its renderer.
class Texture {
public:
	explicit Texture(std::unique_ptr<TextureData> data) : data_(std::move(data)) {}
	const TextureData &data() const { return *data_; }

private:
	std::unique_ptr<TextureData> data_;
};

// Draws scenes into its own image, with one graphics interface.
class Backend {
public:
	Backend() = default;
	Backend(const Backend &) = delete;
	Backend &operator=(const Backend &) = delete;
	virtual ~Backend() = default;
	virtual std::uint32_t samples() const = 0;
	// The picture's size has been checked.
	[[nodiscard]] virtual std::expected<std::unique_ptr<TextureData>, Error> makeTexture(const Picture &picture, const Sampling &sampling) = 0;
	[[nodiscard]] virtual std::expected<Picture, Error> render(const Scene &scene) = 0;
};

enum class Api {
	Automatic,  // Vulkan on a graphics card, or OpenGL on one, or Vulkan without one
	Vulkan,
	OpenGl,
};

// A graphics card, or a program that stands in for one, through one graphics interface.
class Device {
public:
	struct Options {
		Api api = Api::Automatic;
		bool software = false;  // for tests: no graphics card
	};
	// Without a window. Automatic is what SOCOM_RENDERER says, if it says anything.
	[[nodiscard]] static std::expected<std::unique_ptr<Device>, Error> create(const Options &options);
	Device(const Device &) = delete;
	Device &operator=(const Device &) = delete;
	virtual ~Device() = default;

	virtual const std::string &name() const = 0;
	virtual Api api() const = 0;
	virtual bool hardware() const = 0;
	// The settings have been checked.
	[[nodiscard]] virtual std::expected<std::unique_ptr<Backend>, Error> makeBackend(const Settings &settings) const = 0;

protected:
	Device() = default;
};

// What SOCOM_RENDERER says: auto, vulkan or opengl.
[[nodiscard]] std::expected<Api, Error> apiOfEnvironment();
// What Automatic comes to here.
[[nodiscard]] std::expected<Api, Error> choose();

[[nodiscard]] constexpr Extent extentOf(const Settings &settings) { return {kPspScreen.width * settings.scale, kPspScreen.height * settings.scale}; }
// Whether the indices and batches of a scene are in it.
[[nodiscard]] std::expected<void, Error> checkScene(const Scene &scene);

}  // namespace socom::render
