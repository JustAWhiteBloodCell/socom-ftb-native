#include "launcher/settings.h"

#include <algorithm>
#include <fstream>
#include <system_error>
#include <utility>

namespace socom::launcher {

namespace {

// Longer than any path that systems take.
constexpr std::size_t kLongestLine = 4096;
constexpr std::size_t kLargestFile = 64 * 1024;

}  // namespace

void Settings::use(std::string image) {
	std::erase(images, image);
	images.insert(images.begin(), std::move(image));
	if (images.size() > kMostImages) {
		images.resize(kMostImages);
	}
}

const char *renderer(Graphics graphics) {
	return graphics == Graphics::Vulkan ? "vulkan" : graphics == Graphics::OpenGl ? "opengl" : "auto";
}

std::string write(const Settings &settings) {
	std::string out;
	for (const std::string &image : settings.images) {
		// A path may have a line's end in it, which would be read as something else.
		if (image.find_first_of("\r\n") == std::string::npos) {
			out += "image=" + image + "\n";
		}
	}
	out += std::string("look=") + (settings.look == Look::Accurate ? "accurate" : "enhanced") + "\n";
	out += std::string("graphics=") + renderer(settings.graphics) + "\n";
	out += std::string("controls=") + (settings.controls == Controls::Legacy ? "legacy" : "modern") + "\n";
	out += std::string("window=") + (settings.fullscreen ? "fullscreen" : "window") + "\n";
	out += std::string("start=") + (settings.start == Start::Boot ? "boot" : "menu") + "\n";
	return out;
}

Settings read(std::string_view text) {
	Settings out;
	while (!text.empty()) {
		const std::size_t end = std::min(text.find('\n'), text.size());
		std::string_view line = text.substr(0, end);
		text.remove_prefix(std::min(end + 1, text.size()));
		if (line.ends_with('\r')) {
			line.remove_suffix(1);
		}
		const std::size_t equals = line.find('=');
		if (equals == std::string_view::npos || line.size() > kLongestLine || line.find('\0') != std::string_view::npos) {
			continue;
		}
		const std::string_view name = line.substr(0, equals), value = line.substr(equals + 1);
		if (name == "image" && !value.empty() && out.images.size() < Settings::kMostImages) {
			if (std::ranges::find(out.images, value) == out.images.end()) {
				out.images.emplace_back(value);
			}
		} else if (name == "look" && value == "accurate") {
			out.look = Look::Accurate;
		} else if (name == "graphics" && (value == "vulkan" || value == "opengl")) {
			out.graphics = value == "vulkan" ? Graphics::Vulkan : Graphics::OpenGl;
		} else if (name == "controls" && value == "legacy") {
			out.controls = Controls::Legacy;
		} else if (name == "window" && value == "fullscreen") {
			out.fullscreen = true;
		} else if (name == "start" && value == "boot") {
			out.start = Start::Boot;
		}
	}
	return out;
}

std::optional<std::filesystem::path> pathOf(const std::string &image) {
	// Windows turns names into UTF-16, and the library has no other way to say that it cannot.
	try {
		return std::filesystem::path(image);
	} catch (const std::system_error &) {
		return std::nullopt;
	}
}

Settings readFile(const std::filesystem::path &file) {
	std::ifstream in(file, std::ios::binary);
	std::string text(kLargestFile, '\0');
	in.read(text.data(), static_cast<std::streamsize>(text.size()));
	text.resize(static_cast<std::size_t>(in.gcount()));
	return read(text);
}

std::string writeFile(const std::filesystem::path &file, const Settings &settings) {
	std::error_code error;
	std::filesystem::create_directories(file.parent_path(), error);
	if (error) {
		return file.parent_path().string() + ": " + error.message();
	}
	auto temporary = file;
	temporary += ".new";
	{
		std::ofstream out(temporary, std::ios::binary);
		out << write(settings);
		if (!out.flush()) {
			return "cannot write " + temporary.string();
		}
	}
	std::filesystem::rename(temporary, file, error);
	return error ? error.message() : std::string();
}

std::vector<std::string> arguments(const Settings &settings, bool newCampaign) {
	std::vector<std::string> out;
	if (!settings.images.empty()) {
		out.push_back(settings.images.front());
	}
	out.insert(out.end(), {"--mode", settings.look == Look::Accurate ? "accurate" : "enhanced"});
	if (settings.controls == Controls::Legacy) {
		out.insert(out.end(), {"--controls", "legacy"});
	}
	if (settings.fullscreen) {
		out.emplace_back("--fullscreen");
	}
	if (settings.start == Start::Boot) {
		out.emplace_back("--boot");
	}
	if (newCampaign) {
		out.emplace_back("--new");
	}
	return out;
}

}  // namespace socom::launcher
