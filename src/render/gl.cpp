#include "render/gl.h"

#if SOCOM_EGL
#include <EGL/egl.h>
#include <EGL/eglext.h>
#endif

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace socom::render {

namespace {

// The same as shaders/, for what OpenGL 3.3 takes. Its depth goes from -1 to 1. Rows go upwards in its images, and so do its clip
// coordinates, so a picture comes out with its first row the uppermost without turning anything, only seen from behind.
constexpr const char *kVertexCode = R"(#version 330 core
layout(location = 0) in vec3 position;
layout(location = 1) in vec4 color;
layout(location = 2) in vec2 uv;
uniform mat4 transform;
uniform vec2 fog;
uniform vec2 uvShift;
out vec4 passedColor;
out vec2 passedUv;
out float seen;
void main() {
	gl_Position = transform * vec4(position, 1.0);
	passedColor = color;
	passedUv = uv + uvShift;
	seen = clamp(fog.x - fog.y * gl_Position.w, 0.0, 1.0);
	gl_Position.z = 2.0 * gl_Position.z - gl_Position.w;
}
)";
constexpr const char *kFragmentCode = R"(#version 330 core
in vec4 passedColor;
in vec2 passedUv;
in float seen;
uniform sampler2D image;
uniform vec3 fogColor;
uniform int discardClear;
out vec4 outColor;
void main() {
	outColor = passedColor * texture(image, passedUv);
	if (discardClear != 0 && outColor.a < 0.5 / 255.0) {
		discard;
	}
	outColor.rgb = mix(fogColor, outColor.rgb, seen);
}
)";

constexpr Matrix kIdentity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

struct GlTexture final : TextureData {
	explicit GlTexture(const GlDevice &made) : device(&made) {}
	GlTexture(const GlTexture &) = delete;
	GlTexture &operator=(const GlTexture &) = delete;
	~GlTexture() override {
		if (device->use()) {
			device->gl().DeleteTextures(1, &name);
		}
	}
	const GlDevice *device;
	GLuint name = 0;
};

std::unexpected<Error> failed(const std::string &what) { return std::unexpected(Error{"OpenGL: " + what}); }

// Errors stay until they are asked for, so all of them are.
std::expected<void, Error> noErrors(const GlFunctions &gl, const char *what) {
	const GLenum first = gl.GetError();
	for (GLenum next = first; next != GL_NO_ERROR;) {
		next = gl.GetError();
		if (next == GL_OUT_OF_MEMORY || next == first) {
			break;  // a lost context says so for ever
		}
	}
	return first == GL_NO_ERROR ? std::expected<void, Error>{} : failed(std::string(what) + ": error " + std::to_string(first));
}

}  // namespace

std::expected<std::unique_ptr<GlDevice>, Error> GlDevice::make(Context context) {
	std::unique_ptr<GlDevice> device(new GlDevice());
	device->context_ = std::move(context);
	if (auto done = device->use(); !done) {
		return std::unexpected(done.error());
	}
	GlFunctions &gl = device->gl_;
#define SOCOM_GL(type, name)                                                  \
	gl.name = reinterpret_cast<type>(device->context_.find("gl" #name));      \
	if (gl.name == nullptr) {                                                 \
		return failed("no gl" #name);                                         \
	}
#include "render/gl_functions.h"
#undef SOCOM_GL
	GLint major = 0, minor = 0;
	gl.GetIntegerv(GL_MAJOR_VERSION, &major);
	gl.GetIntegerv(GL_MINOR_VERSION, &minor);
	const GLubyte *name = gl.GetString(GL_RENDERER);
	if (major * 10 + minor < 33 || name == nullptr) {
		return failed("3.3 is needed, this is " + std::to_string(major) + "." + std::to_string(minor));
	}
	device->name_ = std::string("OpenGL: ") + reinterpret_cast<const char *>(name);
	device->hardware_ = std::ranges::none_of(std::array{"llvmpipe", "softpipe", "swrast", "SWR"}, [&](const char *software) { return device->name_.contains(software); });
	return device;
}

#if SOCOM_EGL
std::expected<std::unique_ptr<GlDevice>, Error> GlDevice::withoutWindow(bool software) {
	const auto getDisplay = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
	const EGLDisplay display = getDisplay != nullptr ? getDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr) : EGL_NO_DISPLAY;
	if (display == EGL_NO_DISPLAY || eglInitialize(display, nullptr, nullptr) != EGL_TRUE) {
		return failed("no display without a window");
	}
	// The display is one for the whole program, and closed with the device: there is one device without a window at a time.
	if (eglBindAPI(EGL_OPENGL_API) != EGL_TRUE) {
		eglTerminate(display);
		return failed("eglBindAPI");
	}
	const std::array<EGLint, 5> wanted{EGL_SURFACE_TYPE, 0, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_NONE};
	EGLConfig config = nullptr;
	EGLint count = 0;
	eglChooseConfig(display, wanted.data(), &config, 1, &count);
	const std::array<EGLint, 7> version{EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3, EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
	const EGLContext context = eglCreateContext(display, count > 0 ? config : EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, version.data());
	if (context == EGL_NO_CONTEXT) {
		const EGLint error = eglGetError();
		eglTerminate(display);
		return failed("no context of 3.3: EGL error " + std::to_string(error));
	}
	auto device = make({[=] {
							eglBindAPI(EGL_OPENGL_API);
							return eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context) == EGL_TRUE;
						},
						[=] {
							eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
							eglDestroyContext(display, context);
							eglTerminate(display);
							eglReleaseThread();
						},
						[](const char *name) { return reinterpret_cast<void *>(eglGetProcAddress(name)); }});
	if (device && software && (*device)->hardware()) {
		return failed("no device without a graphics card: set LIBGL_ALWAYS_SOFTWARE=1");
	}
	return device;
}
#else
std::expected<std::unique_ptr<GlDevice>, Error> GlDevice::withoutWindow(bool) { return failed("without a window it needs EGL, which this was built without"); }
#endif

GlDevice::~GlDevice() {
	if (context_.destroy) {
		context_.destroy();
	}
}

std::expected<void, Error> GlDevice::use() const { return context_.makeCurrent() ? std::expected<void, Error>{} : failed("its context cannot be used"); }

std::expected<std::unique_ptr<Backend>, Error> GlDevice::makeBackend(const Settings &settings) const { return GlRenderer::make(*this, settings); }

std::expected<std::unique_ptr<GlRenderer>, Error> GlRenderer::make(const GlDevice &device, const Settings &settings) {
	if (auto done = device.use(); !done) {
		return std::unexpected(done.error());
	}
	std::unique_ptr<GlRenderer> made(new GlRenderer(device));
	made->settings_ = settings;
	made->extent_ = extentOf(settings);
	if (auto done = made->makeImages(); !done) {
		return std::unexpected(done.error());
	}
	if (auto done = made->makeProgram(); !done) {
		return std::unexpected(done.error());
	}
	auto white = made->makeTexture({{1, 1}, {255, 255, 255, 255}}, {});
	if (!white) {
		return std::unexpected(white.error());
	}
	made->white_ = std::move(*white);
	return made;
}

std::expected<void, Error> GlRenderer::makeImages() {
	const GlFunctions &gl = device_->gl();
	GLint most = 1;
	gl.GetIntegerv(GL_MAX_SAMPLES, &most);
	for (const std::uint32_t count : {8u, 4u, 2u}) {
		if (samples_ == 1 && count <= settings_.samples && count <= static_cast<std::uint32_t>(std::max(most, 1))) {
			samples_ = count;
		}
	}
	const auto width = static_cast<GLsizei>(extent_.width), height = static_cast<GLsizei>(extent_.height);
	const auto image = [&](GLuint &name, GLenum format, std::uint32_t samples) {
		gl.GenRenderbuffers(1, &name);
		gl.BindRenderbuffer(GL_RENDERBUFFER, name);
		gl.RenderbufferStorageMultisample(GL_RENDERBUFFER, samples > 1 ? static_cast<GLsizei>(samples) : 0, format, width, height);
	};
	const auto frame = [&](GLuint &name, GLuint color, GLuint depth) {
		gl.GenFramebuffers(1, &name);
		gl.BindFramebuffer(GL_FRAMEBUFFER, name);
		gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color);
		gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
		return gl.CheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
	};
	// Plain 8 bits: the PSP blends and stores colors without gamma.
	image(color_, GL_RGBA8, samples_);
	image(depth_, settings_.fineDepth ? GL_DEPTH_COMPONENT32F : GL_DEPTH_COMPONENT16, samples_);
	bool good = frame(frame_, color_, depth_);
	if (samples_ > 1) {
		// A driver may take more samples than it is asked for.
		GLint real = 0;
		gl.BindRenderbuffer(GL_RENDERBUFFER, color_);
		gl.GetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_SAMPLES, &real);
		image(resolved_, GL_RGBA8, 1);
		good = frame(resolvedFrame_, resolved_, 0) && good && real > 1;
		samples_ = static_cast<std::uint32_t>(std::max(real, 1));
	}
	return good ? noErrors(gl, "images") : failed("images that cannot be drawn into");
}

std::expected<void, Error> GlRenderer::makeProgram() {
	const GlFunctions &gl = device_->gl();
	program_ = gl.CreateProgram();
	for (const auto &[kind, code] : {std::pair{GL_VERTEX_SHADER, kVertexCode}, std::pair{GL_FRAGMENT_SHADER, kFragmentCode}}) {
		const GLuint shader = gl.CreateShader(static_cast<GLenum>(kind));
		gl.ShaderSource(shader, 1, &code, nullptr);
		gl.CompileShader(shader);
		GLint good = GL_FALSE;
		gl.GetShaderiv(shader, GL_COMPILE_STATUS, &good);
		std::array<char, 512> log{};
		gl.GetShaderInfoLog(shader, static_cast<GLsizei>(log.size()), nullptr, log.data());
		gl.AttachShader(program_, shader);
		gl.DeleteShader(shader);  // when the program goes
		if (good != GL_TRUE) {
			return failed(std::string("shader: ") + log.data());
		}
	}
	gl.LinkProgram(program_);
	GLint linked = GL_FALSE;
	gl.GetProgramiv(program_, GL_LINK_STATUS, &linked);
	if (linked != GL_TRUE) {
		return failed("the shaders do not fit together");
	}
	transform_ = gl.GetUniformLocation(program_, "transform");
	fog_ = gl.GetUniformLocation(program_, "fog");
	uvShift_ = gl.GetUniformLocation(program_, "uvShift");
	fogColor_ = gl.GetUniformLocation(program_, "fogColor");
	discardClear_ = gl.GetUniformLocation(program_, "discardClear");

	gl.GenVertexArrays(1, &array_);
	gl.GenBuffers(1, &vertices_.name);
	gl.GenBuffers(1, &indices_.name);
	gl.BindVertexArray(array_);
	gl.BindBuffer(GL_ARRAY_BUFFER, vertices_.name);
	gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER, indices_.name);
	const auto attribute = [&](GLuint place, GLint count, GLenum type, GLboolean scaled, std::size_t offset) {
		gl.EnableVertexAttribArray(place);
		gl.VertexAttribPointer(place, count, type, scaled, sizeof(Vertex), reinterpret_cast<const void *>(offset));
	};
	attribute(0, 3, GL_FLOAT, GL_FALSE, offsetof(Vertex, position));
	attribute(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(Vertex, color));
	attribute(2, 2, GL_FLOAT, GL_FALSE, offsetof(Vertex, uv));
	return noErrors(gl, "program");
}

GlRenderer::~GlRenderer() {
	white_.reset();
	if (!device_->use()) {
		return;
	}
	// Zero is no object, and is passed over.
	const GlFunctions &gl = device_->gl();
	gl.DeleteProgram(program_);
	gl.DeleteVertexArrays(1, &array_);
	for (const GLuint buffer : {vertices_.name, indices_.name}) {
		gl.DeleteBuffers(1, &buffer);
	}
	for (const GLuint frame : {frame_, resolvedFrame_}) {
		gl.DeleteFramebuffers(1, &frame);
	}
	for (const GLuint image : {color_, depth_, resolved_}) {
		gl.DeleteRenderbuffers(1, &image);
	}
}

std::expected<std::unique_ptr<TextureData>, Error> GlRenderer::makeTexture(const Picture &picture, const Sampling &sampling) {
	if (auto done = device_->use(); !done) {
		return std::unexpected(done.error());
	}
	const GlFunctions &gl = device_->gl();
	auto made = std::make_unique<GlTexture>(*device_);
	gl.GenTextures(1, &made->name);
	gl.BindTexture(GL_TEXTURE_2D, made->name);
	const GLint filter = sampling.filter == Filter::Linear ? GL_LINEAR : GL_NEAREST;
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, sampling.clampU ? GL_CLAMP_TO_EDGE : GL_REPEAT);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, sampling.clampV ? GL_CLAMP_TO_EDGE : GL_REPEAT);
	gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(picture.extent.width), static_cast<GLsizei>(picture.extent.height), 0, GL_RGBA,
				  GL_UNSIGNED_BYTE, picture.rgba.data());
	if (auto done = noErrors(gl, "texture"); !done) {
		return std::unexpected(done.error());
	}
	return made;
}

void GlRenderer::store(Stored &buffer, GLenum target, std::span<const std::byte> bytes) {
	const GlFunctions &gl = device_->gl();
	if (buffer.bytes.size() != bytes.size()) {
		gl.BufferData(target, static_cast<GLsizeiptr>(bytes.size()), bytes.data(), GL_DYNAMIC_DRAW);
		buffer.bytes.assign(bytes.begin(), bytes.end());
		return;
	}
	// Runs of pieces that differ.
	constexpr std::size_t kPiece = 4096;
	const auto differs = [&](std::size_t at) { return std::memcmp(buffer.bytes.data() + at, bytes.data() + at, std::min(kPiece, bytes.size() - at)) != 0; };
	for (std::size_t at = 0; at < bytes.size(); at += kPiece) {
		const std::size_t first = at;
		while (at < bytes.size() && differs(at)) {
			at += kPiece;
		}
		if (at > first) {
			const std::size_t size = std::min(at, bytes.size()) - first;
			gl.BufferSubData(target, static_cast<GLintptr>(first), static_cast<GLsizeiptr>(size), bytes.data() + first);
			std::memcpy(buffer.bytes.data() + first, bytes.data() + first, size);
		}
	}
}

std::expected<void, Error> GlRenderer::draw(const Scene &scene) {
	if (auto fine = checkScene(scene); !fine) {
		return fine;
	}
	if (auto done = device_->use(); !done) {
		return done;
	}
	const GlFunctions &gl = device_->gl();
	gl.BindFramebuffer(GL_FRAMEBUFFER, frame_);
	gl.Viewport(0, 0, static_cast<GLsizei>(extent_.width), static_cast<GLsizei>(extent_.height));
	gl.Disable(GL_DITHER);
	gl.Enable(GL_DEPTH_TEST);
	gl.DepthFunc(GL_LEQUAL);
	gl.DepthMask(GL_TRUE);
	const GLfloat farthest = 1;
	gl.ClearBufferfv(GL_COLOR, 0, scene.clear.data());
	gl.ClearBufferfv(GL_DEPTH, 0, &farthest);
	if (!scene.indices.empty() && !scene.batches.empty()) {
		gl.UseProgram(program_);
		gl.BindVertexArray(array_);
		gl.BindBuffer(GL_ARRAY_BUFFER, vertices_.name);
		store(vertices_, GL_ARRAY_BUFFER, std::as_bytes(scene.vertices));
		store(indices_, GL_ELEMENT_ARRAY_BUFFER, std::as_bytes(scene.indices));
		// Seen from behind, so what is clockwise is the other way round.
		gl.FrontFace(GL_CW);
		gl.CullFace(GL_BACK);
		gl.Uniform3fv(fogColor_, 1, scene.fog.color.data());
		const float range = scene.fog.end - scene.fog.start;
		const bool foggy = range > 0;
		for (const Batch &batch : scene.batches) {
			const Material &material = batch.material;
			const TextureData &texture = material.texture != nullptr ? material.texture->data() : *white_;
			gl.BindTexture(GL_TEXTURE_2D, static_cast<const GlTexture &>(texture).name);
			const bool scaled = material.blend == Blend::Mix || material.blend == Blend::Add || material.blend == Blend::Subtract;
			(material.blend == Blend::None ? gl.Disable : gl.Enable)(GL_BLEND);
			// Blending leaves the picture's alpha alone, as the PSP does.
			gl.BlendFuncSeparate(scaled ? GL_SRC_ALPHA : GL_ONE, material.blend == Blend::Mix ? GL_ONE_MINUS_SRC_ALPHA : GL_ONE, GL_ZERO, GL_ONE);
			gl.BlendEquationSeparate(material.blend == Blend::Subtract ? GL_FUNC_REVERSE_SUBTRACT : GL_FUNC_ADD, GL_FUNC_ADD);
			(material.hideClockwise ? gl.Enable : gl.Disable)(GL_CULL_FACE);
			gl.DepthMask(material.writeDepth ? GL_TRUE : GL_FALSE);
			// Without fog all of it is seen.
			const std::array<float, 2> fog = foggy && material.fogged ? std::array{scene.fog.end / range, 1 / range} : std::array{1.0f, 0.0f};
			gl.Uniform2fv(fog_, 1, fog.data());
			gl.Uniform2fv(uvShift_, 1, material.uvShift.data());
			gl.UniformMatrix4fv(transform_, 1, GL_FALSE, (material.flat ? kIdentity : scene.transform).data());
			gl.Uniform1i(discardClear_, material.discardClear ? 1 : 0);
			gl.DrawElements(GL_TRIANGLES, static_cast<GLsizei>(batch.count), GL_UNSIGNED_INT, reinterpret_cast<const void *>(std::size_t{batch.first} * sizeof(std::uint32_t)));
		}
	}
	if (samples_ > 1) {
		gl.BindFramebuffer(GL_READ_FRAMEBUFFER, frame_);
		gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, resolvedFrame_);
		const auto width = static_cast<GLint>(extent_.width), height = static_cast<GLint>(extent_.height);
		gl.BlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
	}
	return noErrors(gl, "drawing");
}

std::expected<Picture, Error> GlRenderer::render(const Scene &scene) {
	if (auto done = draw(scene); !done) {
		return std::unexpected(done.error());
	}
	const GlFunctions &gl = device_->gl();
	Picture picture{extent_, std::vector<std::uint8_t>(std::size_t{extent_.width} * extent_.height * 4)};
	gl.BindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer());
	gl.ReadPixels(0, 0, static_cast<GLsizei>(extent_.width), static_cast<GLsizei>(extent_.height), GL_RGBA, GL_UNSIGNED_BYTE, picture.rgba.data());
	if (auto done = noErrors(gl, "reading the picture"); !done) {
		return std::unexpected(done.error());
	}
	return picture;
}

}  // namespace socom::render
