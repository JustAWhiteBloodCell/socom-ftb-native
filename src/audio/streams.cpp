#include "audio/streams.h"

#include <algorithm>
#include <utility>

namespace socom::audio {

namespace {

// As the game has two, and some more for those that fade.
constexpr std::size_t kMost = 8;

}  // namespace

std::expected<void, formats::Error> Streams::play(formats::Source &source, const formats::SoundStream &stream, std::size_t group, std::unique_ptr<StreamDecoder> decoder, std::uint32_t tag, float part) {
	if (std::ranges::any_of(playing_, [&](const Playing &one) { return one.fade == 0 && one.source == &source && one.stream.dataAt == stream.dataAt; })) {
		return {};
	}
	if (playing_.size() >= kMost) {
		return std::unexpected(formats::Error{formats::ErrorCode::Unsupported, "too many streams at once"});
	}
	if (!decoder) {
		auto made = StreamDecoder::create(stream);
		if (!made) {
			return std::unexpected(made.error());
		}
		decoder = std::move(*made);
	}
	Playing playing;
	playing.source = &source;
	playing.stream = stream;
	playing.decoder = std::move(decoder);
	playing.group = group % kGroups;
	playing.tag = tag;
	playing.part = part;
	playing.skip = stream.skipped;
	playing_.push_back(std::move(playing));
	return {};
}

void Streams::fade(std::size_t samples) {
	for (Playing &playing : playing_) {
		if (playing.fade == 0 || playing.left > samples) {
			playing.fade = playing.left = std::max<std::size_t>(samples, 1);
		}
	}
}

void Streams::fade(std::size_t samples, std::uint32_t tag) {
	for (Playing &playing : playing_) {
		if (playing.tag == tag && playing.fade == 0) {
			playing.fade = playing.left = std::max<std::size_t>(samples, 1);
		}
	}
}

bool Streams::playing(std::uint32_t tag) const {
	return std::ranges::any_of(playing_, [&](const Playing &one) { return one.tag == tag && one.fade == 0; });
}

void Streams::decode(Playing &playing) {
	playing.decoded.clear();
	playing.at = 0;
	const formats::SoundStream &stream = playing.stream;
	if (stream.loop && playing.next >= stream.loop->end) {
		playing.next = stream.loop->begin;
	}
	if (playing.next >= stream.frames) {
		playing.over = true;
		return;
	}
	frame_.resize(stream.frameSize);
	const auto read = playing.source->read(stream.dataAt + playing.next++ * stream.frameSize, frame_);
	const auto done = read ? playing.decoder->decode(frame_, playing.decoded) : std::unexpected(read.error());
	constexpr std::size_t kPairs = formats::SoundStream::kFrameSamples;
	if (!done || playing.decoded.size() != 2 * kPairs) {
		problems_ += done ? 0U : 1U;
		playing.decoded.resize(2 * kPairs, 0.0F);
	}
	const std::size_t skipped = std::min<std::size_t>(playing.skip, kPairs);
	playing.at = skipped;
	playing.skip -= static_cast<std::uint32_t>(skipped);
}

void Streams::mix(std::span<float> out) {
	for (Playing &playing : playing_) {
		for (std::size_t i = 0; i + 1 < out.size() && !playing.over; i += 2) {
			while (!playing.over && 2 * playing.at >= playing.decoded.size()) {
				decode(playing);
			}
			if (playing.over) {
				break;
			}
			float volume = volumes_[playing.group] * playing.part;
			if (playing.fade > 0) {
				volume *= static_cast<float>(playing.left) / static_cast<float>(playing.fade);
				playing.over = --playing.left == 0;
			}
			out[i] = std::clamp(out[i] + volume * playing.decoded[2 * playing.at], -1.0F, 1.0F);
			out[i + 1] = std::clamp(out[i + 1] + volume * playing.decoded[2 * playing.at + 1], -1.0F, 1.0F);
			++playing.at;
		}
	}
	std::erase_if(playing_, [](const Playing &playing) { return playing.over; });
}

}  // namespace socom::audio
