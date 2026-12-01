#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "launcher/settings.h"

namespace socom::launcher {

// What an image was found to be.
struct Disc {
	std::string id, problem;
	bool playable() const { return problem.empty() && !id.empty(); }
};

// Opens the image and looks whether it is of a game that can be played.
[[nodiscard]] Disc inspect(const std::string &image);

enum class Item { Browse, Image, Look, Graphics, Window, Controls, Keys, MenuKeys, Start, Campaign, Play, Quit };
inline constexpr std::array<Item, 12> kItems{Item::Browse, Item::Image, Item::Look, Item::Graphics, Item::Window, Item::Controls, Item::Keys, Item::MenuKeys, Item::Start, Item::Campaign, Item::Play, Item::Quit};
enum class Asked { Nothing, Browse, Keys, MenuKeys, Play, Quit };

struct Color {
	std::uint8_t r, g, b;
	bool operator==(const Color &) const = default;
};
struct Box {
	float x, y, width, height;
	bool holds(float px, float py) const { return px >= x && py >= y && px < x + width && py < y + height; }
};
// A filled box, or a text whose letters are 8 by 8, as many times as large as it says.
struct Shape {
	Box box;
	Color color;
	std::string text{};
	float size = 1;
};

// The choices on the screen, without a window: what is drawn, and what keys and pointers do.
class Form {
public:
	static constexpr float kWidth = 480, kHeight = 340;

	explicit Form(Settings settings);

	const Settings &settings() const { return settings_; }
	const Disc &disc() const { return disc_; }
	bool newCampaign() const { return newCampaign_; }
	Item focus() const { return focus_; }

	// Chooses an image.
	void use(const std::string &image);
	// The campaign of the settings is begun once, not each time.
	void played() { newCampaign_ = false; }
	// Told to the player until something else is.
	void say(std::string message) { message_ = std::move(message); }

	void move(int by);              // up is -1
	void change(int by);            // what has the focus
	[[nodiscard]] Asked choose();   // the same, as by Enter
	void point(float x, float y);
	[[nodiscard]] Asked click(float x, float y);
	[[nodiscard]] std::vector<Shape> draw() const;

private:
	static Box boxOf(Item item);
	std::string valueOf(Item item) const;
	std::optional<Item> at(float x, float y) const;

	Settings settings_;
	Disc disc_;
	Item focus_ = Item::Browse;
	bool newCampaign_ = false;
	std::string message_;
};

// A page in place of the form: a list with a focus, and lines below it.
struct Page {
	static constexpr std::size_t kRows = 21;
	std::string title, message;
	std::vector<std::string> rows;  // at most so many
	std::size_t at = 0;
	std::vector<std::string> below;
};
[[nodiscard]] std::vector<Shape> draw(const Page &page);
// The row at a place of the page.
[[nodiscard]] std::optional<std::size_t> rowAt(float x, float y);

}  // namespace socom::launcher
