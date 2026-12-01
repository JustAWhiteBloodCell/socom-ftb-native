#pragma once

#include "render/backend.h"

namespace socom::render {

// Draws a scene into its own image. Knows nothing about windows.
class Renderer {
public:
	// The device must outlive the renderer.
	[[nodiscard]] static std::expected<Renderer, Error> create(const Device &device, const Settings &settings);

	const Settings &settings() const { return settings_; }
	Extent extent() const { return extentOf(settings_); }
	std::uint32_t samples() const { return backend_->samples(); }

	// Copies the picture to the device. Waits for it.
	[[nodiscard]] std::expected<Texture, Error> makeTexture(const Picture &picture, const Sampling &sampling);

	// The same for triangles.
	[[nodiscard]] std::expected<Geometry, Error> makeGeometry(std::span<const Vertex> vertices, std::span<const std::uint32_t> indices);
	// Of bodies, which each batch places.
	[[nodiscard]] std::expected<Geometry, Error> makeGeometry(std::span<const BodyVertex> vertices, std::span<const std::uint32_t> indices);

	// Draws and reads the picture back. Waits for the device.
	[[nodiscard]] std::expected<Picture, Error> render(const Scene &scene) { return backend_->render(scene); }

	// Draws and waits for the device, for who measures.
	[[nodiscard]] std::expected<void, Error> finish(const Scene &scene) { return backend_->finish(scene); }

	// For who shows the picture in a window.
	Backend &backend() { return *backend_; }

private:
	[[nodiscard]] std::expected<Geometry, Error> makeGeometry(std::span<const std::byte> vertices, std::size_t count, std::span<const std::uint32_t> indices, std::size_t rows);
	Renderer(const Settings &settings, std::unique_ptr<Backend> backend) : settings_(settings), backend_(std::move(backend)) {}

	Settings settings_;
	std::unique_ptr<Backend> backend_;
};

}  // namespace socom::render
