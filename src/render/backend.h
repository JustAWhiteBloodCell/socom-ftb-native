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

// What triangles are to the backend that made them.
struct GeometryData {
	virtual ~GeometryData() = default;
};

// Triangles that stay on the device as they are. Must be destroyed before its renderer.
class Geometry {
public:
	Geometry(std::unique_ptr<GeometryData> data, std::size_t indices, std::size_t rows) : data_(std::move(data)), indices_(indices), rows_(rows) {}
	const GeometryData &data() const { return *data_; }
	std::size_t indices() const { return indices_; }
	// How many rows a body of it has. None: it is no body.
	std::size_t rows() const { return rows_; }

private:
	std::unique_ptr<GeometryData> data_;
	std::size_t indices_, rows_;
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
	// Of type Vertex, or BodyVertex. There are some, and they have been checked.
	[[nodiscard]] virtual std::expected<std::unique_ptr<GeometryData>, Error> makeGeometry(std::span<const std::byte> vertices, std::span<const std::uint32_t> indices, bool bodies) = 0;
	[[nodiscard]] virtual std::expected<Picture, Error> render(const Scene &scene) = 0;
	// Draws, and waits until it is done.
	[[nodiscard]] virtual std::expected<void, Error> finish(const Scene &scene) = 0;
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
// Whether indices are whole triangles of so many vertices.
[[nodiscard]] std::expected<void, Error> checkTriangles(std::size_t vertices, std::span<const std::uint32_t> indices);
// Whether the indices and batches of a scene are in it.
[[nodiscard]] std::expected<void, Error> checkScene(const Scene &scene);

}  // namespace socom::render
