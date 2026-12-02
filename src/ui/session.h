#pragma once

#include <string>
#include <vector>

#include "ui/player.h"

namespace socom::ui {

// What is outside of the movies: variables of mission scripts and profiles, sounds, scripts, memory card and so on.
class Outside {
public:
	Outside() = default;
	Outside(const Outside &) = delete;
	Outside &operator=(const Outside &) = delete;
	virtual ~Outside() = default;

	// As Host has them, for names that a session does not answer itself.
	virtual std::optional<Value> get(std::string_view name) const = 0;
	virtual bool set(std::string_view name, const Value &value) = 0;
	// What a movie asks for that a session does not do itself.
	virtual void call(std::string_view command, std::string_view argument) = 0;
};

// A movie that is open.
struct OpenMovie {
	std::uint32_t hash = 0;
	PlayerState state;
	bool paused = false;  // drawn as it is, not played
	bool hidden = false;  // played, not drawn
	bool popup = false;   // takes all the buttons
	bool closing = false; // gone in the next frame
	std::optional<Player::Window> window{};  // a text of it that is scrolled
	bool operator==(const OpenMovie &) const = default;
};

// Everything that the movies on the screen depend on, besides what is outside. Plain data.
struct SessionState {
	std::vector<OpenMovie> open;  // from the lowest
	std::map<std::string, Value, std::less<>> popup;  // variables of the popup that asks something
	bool operator==(const SessionState &) const = default;
};

// Movies that open and close each other, as the calls system_ and popup_ ask, docs/re/ui-menus.md.
// Neither library nor texts may go before it.
class Session {
public:
	Session(const formats::MovieLibrary &library, const formats::Texts *texts) : library_(library), texts_(texts) {}

	// False if the library has no such movie.
	bool open(SessionState &state, std::string_view name) const;
	bool open(SessionState &state, std::uint32_t hash) const;
	// Gone from the next frame on.
	void close(SessionState &state, std::uint32_t hash) const;
	// What the program asks itself, as movies ask with system_PopupInit: Yes or No over all, with No chosen first. False if the library has no popup.
	bool askYesNo(SessionState &state, std::uint32_t text) const;
	// Once it is answered: whether it was yes, and none while it is still asked, or nothing was.
	[[nodiscard]] static std::optional<bool> answered(const SessionState &state);
	// One frame of all movies, and what is seen of it. Each is drawn before its own code runs and after that of those below it, as in the game.
	[[nodiscard]] std::expected<std::vector<Draw>, Error> step(SessionState &state, std::uint32_t pressed, Outside &outside) const;
	[[nodiscard]] std::vector<std::byte> save(const SessionState &state) const;
	[[nodiscard]] std::expected<SessionState, std::string> load(std::span<const std::byte> bytes) const;

private:
	[[nodiscard]] const formats::Movie *find(std::uint32_t hash) const;
	friend class SessionHost;

	const formats::MovieLibrary &library_;
	const formats::Texts *texts_;
};

// The hash of a movie: of its name with .swf, which the name may have already.
[[nodiscard]] std::uint32_t movieHash(std::string_view name);

}  // namespace socom::ui
