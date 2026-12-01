#include "render/renderer.h"

#include <algorithm>
#include <cstdlib>

#if SOCOM_OPENGL
#include "render/gl.h"
#endif
#include "render/vulkan.h"

namespace socom::render {

std::expected<Api, Error> apiOfEnvironment() {
	const char *text = std::getenv("SOCOM_RENDERER");
	const std::string_view name = text != nullptr ? text : "";
	if (name.empty() || name == "auto") {
		return Api::Automatic;
	}
#if !SOCOM_OPENGL
	if (name == "opengl") {
		return std::unexpected(Error{"SOCOM_RENDERER is opengl, which this was built without"});
	}
#endif
	if (name == "vulkan" || name == "opengl") {
		return name == "vulkan" ? Api::Vulkan : Api::OpenGl;
	}
	return std::unexpected(Error{"SOCOM_RENDERER is neither auto, vulkan nor opengl"});
}

std::expected<Api, Error> choose() {
	const auto asked = apiOfEnvironment();
	if (!asked || *asked != Api::Automatic) {
		return asked;
	}
	const auto vulkan = VulkanDevice::make({}, false);
	if (vulkan && (*vulkan)->hardware()) {
		return Api::Vulkan;
	}
#if SOCOM_OPENGL
	const auto gl = GlDevice::withoutWindow(false);
	if (gl && ((*gl)->hardware() || !vulkan)) {
		return Api::OpenGl;
	}
	return vulkan ? std::expected<Api, Error>(Api::Vulkan) : std::unexpected(Error{vulkan.error().message + "; " + gl.error().message});
#else
	return vulkan ? std::expected<Api, Error>(Api::Vulkan) : std::unexpected(vulkan.error());
#endif
}

std::expected<std::unique_ptr<Device>, Error> Device::create(const Options &options) {
	Api api = options.api;
	if (api == Api::Automatic) {
		const auto chosen = choose();
		if (!chosen) {
			return std::unexpected(chosen.error());
		}
		api = *chosen;
	}
	if (api == Api::OpenGl) {
#if SOCOM_OPENGL
		return GlDevice::withoutWindow(options.software);
#else
		return std::unexpected(Error{"OpenGL, which this was built without"});
#endif
	}
	return VulkanDevice::make({}, options.software);
}

std::expected<void, Error> checkTriangles(std::size_t vertices, std::span<const std::uint32_t> indices) {
	if (indices.size() % 3 != 0) {
		return std::unexpected(Error{"indices are not whole triangles"});
	}
	for (const std::uint32_t index : indices) {
		if (index >= vertices) {
			return std::unexpected(Error{"index past the last vertex"});
		}
	}
	return {};
}

std::expected<void, Error> checkScene(const Scene &scene) {
	if (auto fine = checkTriangles(scene.vertices.size(), scene.indices); !fine) {
		return fine;
	}
	for (const Batch &batch : scene.batches) {
		const std::size_t all = batch.geometry != nullptr ? batch.geometry->indices() : scene.indices.size();
		if (batch.first > all || batch.count > all - batch.first || batch.count % 3 != 0) {
			return std::unexpected(Error{"batch is not whole triangles of the scene"});
		}
		const std::size_t rows = batch.geometry != nullptr ? batch.geometry->rows() : 0;
		if (rows != 0 && (batch.body > scene.rows.size() || rows > scene.rows.size() - batch.body)) {
			return std::unexpected(Error{"batch without the rows of its body"});
		}
	}
	return {};
}

std::expected<Renderer, Error> Renderer::create(const Device &device, const Settings &settings) {
	if (settings.scale < 1 || settings.scale > 8) {
		return std::unexpected(Error{"scale must be 1 to 8"});
	}
	auto backend = device.makeBackend(settings);
	if (!backend) {
		return std::unexpected(backend.error());
	}
	return Renderer(settings, std::move(*backend));
}

std::expected<Texture, Error> Renderer::makeTexture(const Picture &picture, const Sampling &sampling) {
	const auto [width, height] = picture.extent;
	if (width == 0 || height == 0 || width > 4096 || height > 4096 || picture.rgba.size() != std::size_t{width} * height * 4) {
		return std::unexpected(Error{"texture size"});
	}
	auto data = backend_->makeTexture(picture, sampling);
	if (!data) {
		return std::unexpected(data.error());
	}
	return Texture(std::move(*data));
}

std::expected<Geometry, Error> Renderer::makeGeometry(std::span<const std::byte> vertices, std::size_t count, std::span<const std::uint32_t> indices, std::size_t rows) {
	if (auto fine = checkTriangles(count, indices); !fine) {
		return std::unexpected(fine.error());
	}
	if (indices.empty()) {
		return std::unexpected(Error{"geometry without triangles"});
	}
	auto data = backend_->makeGeometry(vertices, indices, rows != 0);
	if (!data) {
		return std::unexpected(data.error());
	}
	return Geometry(std::move(*data), indices.size(), rows);
}

std::expected<Geometry, Error> Renderer::makeGeometry(std::span<const Vertex> vertices, std::span<const std::uint32_t> indices) {
	return makeGeometry(std::as_bytes(vertices), vertices.size(), indices, 0);
}

std::expected<Geometry, Error> Renderer::makeGeometry(std::span<const BodyVertex> vertices, std::span<const std::uint32_t> indices) {
	std::size_t matrices = 1;
	for (const BodyVertex &vertex : vertices) {
		for (const std::uint16_t bone : vertex.bones) {
			matrices = std::max<std::size_t>(matrices, std::size_t{bone} + 1);
		}
	}
	return makeGeometry(std::as_bytes(vertices), vertices.size(), indices, kBodyRows + kMatrixRows * matrices);
}

}  // namespace socom::render
