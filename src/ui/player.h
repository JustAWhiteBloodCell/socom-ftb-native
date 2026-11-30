#pragma once

#include <map>
#include <span>
#include <variant>

#include "formats/texts.h"
#include "ui/still.h"

namespace socom::ui {

using Value = std::variant<double, std::string>;

// What the program gives to movies, by name. It belongs to the simulation, so answers must not depend on anything outside its state.
class Host {
public:
	Host() = default;
	Host(const Host &) = delete;
	Host &operator=(const Host &) = delete;
	virtual ~Host() = default;

	// A variable, if it is the program's and not the movie's own.
	virtual std::optional<Value> get(std::string_view name) const = 0;
	// False if the variable is the movie's own.
	virtual bool set(std::string_view name, const Value &value) = 0;
	// What a movie asks for, as "system_Play" and its argument.
	virtual void call(std::string_view command, std::string_view argument) = 0;
};

// The conditions of handlers, docs/re/ui-menus.md.
enum Pressed : std::uint32_t {
	kLeftShoulder = 0x1, kRightShoulder = 0x2, kTriangle = 0x4, kCircle = 0x8, kCross = 0x10, kSquare = 0x20, kSelect = 0x40, kStart = 0x80,
	kUp = 0x100, kRight = 0x200, kDown = 0x400, kLeft = 0x800, kEvent = 0x1000,
};

// A clip, a button or the movie itself, as it is now. Plain data.
struct Instance {
	std::uint16_t layer = 0;  // of its parent's timeline
	std::uint16_t thing = 0;  // of the dictionary
	std::uint16_t frame = 0;
	std::uint16_t next = 0;   // where it goes, if it plays or was sent there
	bool playing = true;
	bool sent = false;
	bool entered = true;      // its frame is new: the code of it is yet to be run
	// What code has set. Places are in pixels.
	std::optional<double> x, y, scaleX, scaleY, alpha;
	bool visible = true;
	std::vector<Instance> children;  // by layer

	bool operator==(const Instance &) const = default;
};

// Everything that playing a movie depends on, besides the movie and the host.
struct PlayerState {
	Instance root;
	std::map<std::string, Value, std::less<>> variables;
	bool started = false;
	std::uint32_t problems = 0;  // what its code did that cannot be done, as running for ever

	bool operator==(const PlayerState &) const = default;
};

// Plays one movie. Neither library, movie nor texts may go before it.
class Player {
public:
	Player(const formats::MovieLibrary &library, const formats::Movie &movie, const formats::Texts *texts)
		: library_(library), movie_(movie), texts_(texts) {}

	// A frame of the game is these three in this order, so what handlers and code do is seen in the next one.
	// All timelines go on, by what the last frame's code sent and stopped.
	void advance(PlayerState &state) const;
	[[nodiscard]] std::expected<std::vector<Draw>, Error> draw(const PlayerState &state, const Host &host) const { return draw(state, host, nullptr); }
	// The same, with only some lines of the texts of a variable.
	struct Window {
		std::string variable;
		Lines lines;
		bool fresh = true;  // has not been scrolled since it was started
		bool operator==(const Window &) const = default;
	};
	[[nodiscard]] std::expected<std::vector<Draw>, Error> draw(const PlayerState &state, const Host &host, const Window *window) const;
	// How many lines a text of a variable has, in the first field of the movie for it. None if it has none.
	[[nodiscard]] std::optional<std::size_t> linesOf(std::string_view variable, std::string_view text) const;
	// The handlers of what was pressed, and then the code of the frames that timelines came to.
	void act(PlayerState &state, std::uint32_t pressed, Host &host) const;

	// Bytes that hold the state, for part of a saved state of the simulation.
	[[nodiscard]] std::vector<std::byte> save(const PlayerState &state) const;
	// The state, if the bytes are of this movie, whole, and fit it. Otherwise why not.
	[[nodiscard]] std::expected<PlayerState, std::string> load(std::span<const std::byte> bytes) const;

private:
	const formats::MovieLibrary &library_;
	const formats::Movie &movie_;
	const formats::Texts *texts_;
};

// Values as code sees them. Text that is no number is 0.
[[nodiscard]] double toNumber(const Value &value);
[[nodiscard]] std::string toText(const Value &value);

}  // namespace socom::ui
