#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace socom::launcher {

enum class Look { Enhanced, Accurate };
enum class Graphics { Automatic, Vulkan, OpenGl };
enum class Controls { Modern, Legacy };
enum class Start { MainMenu, Boot };

// What the player chose. Paths are UTF-8.
struct Settings {
	std::vector<std::string> images;  // the one to play first, then the ones before
	Look look = Look::Enhanced;
	Graphics graphics = Graphics::Automatic;
	Controls controls = Controls::Modern;
	bool fullscreen = false;
	Start start = Start::MainMenu;

	static constexpr std::size_t kMostImages = 8;

	// Puts an image first.
	void use(std::string image);
	bool operator==(const Settings &) const = default;
};

// An image's path as the system has it. None if it is not UTF-8 and the system cannot have such a name.
[[nodiscard]] std::optional<std::filesystem::path> pathOf(const std::string &image);

// As the file has them. What cannot be read is left as it is in new settings, so that an old or damaged file does no harm.
[[nodiscard]] std::string write(const Settings &settings);
[[nodiscard]] Settings read(std::string_view text);

// The settings of a file, or new ones if it cannot be read.
[[nodiscard]] Settings readFile(const std::filesystem::path &file);
// Replaces the file at once, and makes its directory. Says why not, or nothing.
[[nodiscard]] std::string writeFile(const std::filesystem::path &file, const Settings &settings);

// What socom_menu is run with, after its name.
[[nodiscard]] std::vector<std::string> arguments(const Settings &settings, bool newCampaign);
// The value of SOCOM_RENDERER.
[[nodiscard]] const char *renderer(Graphics graphics);

}  // namespace socom::launcher
