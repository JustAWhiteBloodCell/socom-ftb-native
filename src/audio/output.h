#pragma once

#include <expected>
#include <memory>
#include <string>

#include "audio/player.h"

struct SDL_AudioStream;

namespace socom::audio {

// The system's sound device, through SDL. What it plays is queued a little ahead from the loop that calls fill, so no other thread touches the player.
class Output {
public:
	[[nodiscard]] static std::expected<Output, std::string> create();

	// To be called often: queues as much of the player as keeps the device busy.
	void fill(Player &player);
	// Forgets what is queued and not heard yet.
	void drop();

private:
	struct Close {
		void operator()(SDL_AudioStream *stream) const;
	};
	std::unique_ptr<SDL_AudioStream, Close> stream_;
};

}  // namespace socom::audio
