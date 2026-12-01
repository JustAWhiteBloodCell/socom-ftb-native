extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
}

#include <algorithm>

#include "audio/stream_decoder.h"

namespace socom::audio {

namespace {

formats::Error failure(const std::string &what) { return {formats::ErrorCode::Unsupported, "libavcodec: " + what}; }

struct Free {
	void operator()(AVCodecContext *context) const { avcodec_free_context(&context); }
	void operator()(AVPacket *packet) const { av_packet_free(&packet); }
	void operator()(AVFrame *frame) const { av_frame_free(&frame); }
};

class LibavDecoder final : public StreamDecoder {
public:
	std::expected<void, formats::Error> open(const formats::SoundStream &stream) {
		const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_ATRAC3P);
		if (codec == nullptr) {
			return std::unexpected(failure("it was built without ATRAC3plus"));
		}
		context_.reset(avcodec_alloc_context3(codec));
		packet_.reset(av_packet_alloc());
		frame_.reset(av_frame_alloc());
		if (!context_ || !packet_ || !frame_) {
			return std::unexpected(failure("no memory"));
		}
		av_channel_layout_default(&context_->ch_layout, static_cast<int>(stream.channels));
		context_->sample_rate = static_cast<int>(stream.rate);
		context_->block_align = static_cast<int>(stream.frameSize);
		if (avcodec_open2(context_.get(), codec, nullptr) < 0) {
			return std::unexpected(failure("it cannot be opened"));
		}
		channels_ = stream.channels;
		size_ = stream.frameSize;
		return {};
	}

	std::expected<void, formats::Error> decode(std::span<const std::byte> frame, std::vector<float> &out) override {
		if (frame.size() != size_ || av_new_packet(packet_.get(), static_cast<int>(size_)) < 0) {
			return std::unexpected(failure("a frame's size"));
		}
		std::ranges::transform(frame, packet_->data, [](std::byte b) { return std::to_integer<std::uint8_t>(b); });
		const int sent = avcodec_send_packet(context_.get(), packet_.get());
		av_packet_unref(packet_.get());
		if (sent < 0 || avcodec_receive_frame(context_.get(), frame_.get()) < 0) {
			return std::unexpected(failure("a frame cannot be decoded"));
		}
		const bool known = frame_->format == AV_SAMPLE_FMT_FLTP && frame_->ch_layout.nb_channels == static_cast<int>(channels_) && frame_->nb_samples >= 0 &&
						   frame_->nb_samples <= static_cast<int>(formats::SoundStream::kFrameSamples);
		if (known) {
			const auto side = [&](unsigned index) {
				const uint8_t *data = frame_->extended_data[index];
				return std::span(reinterpret_cast<const float *>(data), static_cast<std::size_t>(frame_->nb_samples));
			};
			const auto left = side(0), right = side(channels_ - 1);
			for (std::size_t i = 0; i < left.size(); ++i) {
				out.push_back(left[i]);
				out.push_back(right[i]);
			}
		}
		av_frame_unref(frame_.get());
		return known ? std::expected<void, formats::Error>{} : std::unexpected(failure("samples in another form"));
	}

private:
	std::unique_ptr<AVCodecContext, Free> context_;
	std::unique_ptr<AVPacket, Free> packet_;
	std::unique_ptr<AVFrame, Free> frame_;
	std::uint32_t channels_ = 0;
	std::size_t size_ = 0;
};

}  // namespace

std::expected<std::unique_ptr<StreamDecoder>, formats::Error> StreamDecoder::create(const formats::SoundStream &stream) {
	// What a disc's file does is an error that is returned, so it is not told on the side too.
	av_log_set_level(AV_LOG_QUIET);
	auto out = std::make_unique<LibavDecoder>();
	if (auto done = out->open(stream); !done) {
		return std::unexpected(done.error());
	}
	return out;
}

}  // namespace socom::audio
