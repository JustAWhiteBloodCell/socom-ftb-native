#pragma once

#include <GL/glcorearb.h>

#include <functional>

#include "render/backend.h"

namespace socom::render {

// The functions of OpenGL 3.3 that are used. They are found at run time.
struct GlFunctions {
#define SOCOM_GL(type, name) type name = nullptr;
#include "render/gl_functions.h"
#undef SOCOM_GL
};

// An OpenGL 3.3 context. Everything made from a device must be destroyed before it, and on the thread it was made on.
class GlDevice final : public Device {
public:
	// What a context needs of whoever made it.
	struct Context {
		std::function<bool()> makeCurrent;
		std::function<void()> destroy;
		std::function<void *(const char *)> find;  // a function by its name
	};
	[[nodiscard]] static std::expected<std::unique_ptr<GlDevice>, Error> make(Context context);
	// Draws only into its own images. One of these at a time. Software: not on a graphics card, for tests.
	[[nodiscard]] static std::expected<std::unique_ptr<GlDevice>, Error> withoutWindow(bool software);
	~GlDevice() override;

	const std::string &name() const override { return name_; }
	Api api() const override { return Api::OpenGl; }
	bool hardware() const override { return hardware_; }
	[[nodiscard]] std::expected<std::unique_ptr<Backend>, Error> makeBackend(const Settings &settings) const override;

	// Only one context of a thread is in use at a time.
	[[nodiscard]] std::expected<void, Error> use() const;
	const GlFunctions &gl() const { return gl_; }

private:
	GlDevice() = default;
	Context context_;
	GlFunctions gl_;
	std::string name_;
	bool hardware_ = false;
};

class GlRenderer final : public Backend {
public:
	[[nodiscard]] static std::expected<std::unique_ptr<GlRenderer>, Error> make(const GlDevice &device, const Settings &settings);
	~GlRenderer() override;

	std::uint32_t samples() const override { return samples_; }
	[[nodiscard]] std::expected<std::unique_ptr<TextureData>, Error> makeTexture(const Picture &picture, const Sampling &sampling) override;
	[[nodiscard]] std::expected<std::unique_ptr<GeometryData>, Error> makeGeometry(std::span<const std::byte> vertices, std::span<const std::uint32_t> indices, bool bodies) override;
	[[nodiscard]] std::expected<Picture, Error> render(const Scene &scene) override;
	[[nodiscard]] std::expected<void, Error> finish(const Scene &scene) override;

	// Checks the scene and draws it. The result is left in framebuffer(), its first row the uppermost.
	[[nodiscard]] std::expected<void, Error> draw(const Scene &scene);
	GLuint framebuffer() const { return samples_ > 1 ? resolvedFrame_ : frame_; }

private:
	explicit GlRenderer(const GlDevice &device) : device_(&device) {}
	[[nodiscard]] std::expected<void, Error> makeImages();
	struct Program {
		GLuint name = 0;
		GLint transform = -1, fog = -1, uvShift = -1, fogColor = -1, body = -1;
	};
	[[nodiscard]] std::expected<void, Error> makeProgram(Program &program, bool bodies, float leastAlpha);
	void makeArray(GLuint array, GLuint vertices, GLuint indices, bool bodies);

	const GlDevice *device_;
	Settings settings_;
	Extent extent_;
	std::uint32_t samples_ = 1;
	GLuint frame_ = 0, color_ = 0, depth_ = 0;
	GLuint resolvedFrame_ = 0, resolved_ = 0;  // only with more than one sample
	// A buffer and what is in it. Most of a scene is the same in the next frame, and sending it again can be slow.
	struct Stored {
		GLuint name = 0;
		std::vector<std::byte> bytes;
	};
	void store(Stored &buffer, GLenum target, std::span<const std::byte> bytes);

	std::array<std::array<Program, kLeastAlpha.size()>, 2> programs_;  // by whether they are for bodies, and Discard
	GLuint array_ = 0, rows_ = 0, rowsTexture_ = 0;
	std::size_t mostRows_ = 0;
	Stored vertices_, indices_;
	std::unique_ptr<TextureData> white_;
};

}  // namespace socom::render
