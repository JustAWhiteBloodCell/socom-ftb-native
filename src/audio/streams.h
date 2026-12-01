#pragma once

#include <array>

#include "audio/stream_decoder.h"

namespace socom::audio {

// Plays streams over each other, read and decoded as they are heard. Not for several threads at once.
class Streams {
public:
	static constexpr std::size_t kGroups = 4;

	// How loud streams of a group are, those that play as well.
	void setVolume(std::size_t group, float volume) { volumes_[group % kGroups] = volume; }
	// Plays a stream, again from where it loops if it does. One that plays already goes on as it is. Its source may not go before it ends or is stopped. What decodes it is made here unless it is given.
	[[nodiscard]] std::expected<void, formats::Error> play(formats::Source &source, const formats::SoundStream &stream, std::size_t group, std::unique_ptr<StreamDecoder> decoder = nullptr, std::uint32_t tag = 0, float part = 1);
	// All of them get quieter for some samples, and then are gone.
	void fade(std::size_t samples);
	// Only those with a tag.
	void fade(std::size_t samples, std::uint32_t tag);
	void stop() { playing_.clear(); }
	// Only those with a tag, at once.
	void stop(std::uint32_t tag) { std::erase_if(playing_, [&](const Playing &one) { return one.tag == tag; }); }
	// Adds to frames of two samples, left and right.
	void mix(std::span<float> out);

	[[nodiscard]] std::size_t playing() const { return playing_.size(); }
	[[nodiscard]] bool playing(std::uint32_t tag) const;
	// Frames that could not be read or decoded, which were silent.
	[[nodiscard]] std::uint32_t problems() const { return problems_; }

private:
	struct Playing {
		formats::Source *source = nullptr;
		formats::SoundStream stream;
		std::unique_ptr<StreamDecoder> decoder;
		std::size_t group = 0;
		std::uint32_t tag = 0;
		float part = 1;                // of its volume
		std::uint64_t next = 0;        // frame
		std::uint32_t skip = 0;        // samples that are not heard
		std::vector<float> decoded;    // pairs
		std::size_t at = 0;            // pairs of them that were heard
		std::size_t fade = 0, left = 0;  // samples of a fade, and what is left of it
		bool over = false;
	};

	void decode(Playing &playing);

	std::array<float, kGroups> volumes_{1, 1, 1, 1};
	std::vector<Playing> playing_;
	std::vector<std::byte> frame_;
	std::uint32_t problems_ = 0;
};

}  // namespace socom::audio
