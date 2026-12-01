#include "audio/output.h"

#include <SDL3/SDL.h>

#include <array>

namespace socom::audio {

namespace {

// Enough for a late frame, and little to be late by.
constexpr int kQueuedFrames = kRate / 15;
constexpr std::size_t kPieceFrames = 256;
// SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, whose cast older compilers take for one of ours.
constexpr SDL_AudioDeviceID kDefaultDevice = 0xFFFFFFFF;
constexpr int kFrameBytes = 2 * static_cast<int>(sizeof(float));

}  // namespace

void Output::Close::operator()(SDL_AudioStream *stream) const {
	SDL_DestroyAudioStream(stream);
	SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

std::expected<Output, std::string> Output::create() {
	if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
		return std::unexpected(SDL_GetError());
	}
	const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, static_cast<int>(kRate)};
	SDL_AudioStream *stream = SDL_OpenAudioDeviceStream(kDefaultDevice, &spec, nullptr, nullptr);
	if (stream == nullptr) {
		std::string why = SDL_GetError();
		SDL_QuitSubSystem(SDL_INIT_AUDIO);
		return std::unexpected(std::move(why));
	}
	Output out;
	out.stream_.reset(stream);
	if (!SDL_ResumeAudioStreamDevice(stream)) {
		return std::unexpected(SDL_GetError());
	}
	return out;
}

void Output::fill(Player &player, Streams &streams) {
	std::array<float, 2 * kPieceFrames> piece;
	for (int queued = SDL_GetAudioStreamQueued(stream_.get()); queued >= 0 && queued < kQueuedFrames * kFrameBytes;) {
		player.mix(piece);
		streams.mix(piece);
		if (!SDL_PutAudioStreamData(stream_.get(), piece.data(), static_cast<int>(sizeof(piece)))) {
			return;
		}
		queued += static_cast<int>(sizeof(piece));
	}
}

void Output::drop() { SDL_ClearAudioStream(stream_.get()); }

}  // namespace socom::audio
