extern "C" {
#include <libavcodec/avcodec.h>
}

#include <algorithm>
#include <array>

#include "film/picture_decoder.h"

namespace socom::film {

namespace {

constexpr int kMostSide = 1024;

Error failure(const std::string &what) { return {formats::ErrorCode::Unsupported, "libavcodec: " + what}; }

struct Free {
	void operator()(AVCodecContext *context) const { avcodec_free_context(&context); }
	void operator()(AVPacket *packet) const { av_packet_free(&packet); }
	void operator()(AVFrame *frame) const { av_frame_free(&frame); }
};

// BT.601, of which 16 to 235 is all there is of brightness.
std::array<std::uint8_t, 3> color(int y, int u, int v) {
	const int c = 298 * (y - 16), d = u - 128, e = v - 128;
	const auto byte = [](int value) { return static_cast<std::uint8_t>(std::clamp((value + 128) / 256, 0, 255)); };
	return {byte(c + 409 * e), byte(c - 100 * d - 208 * e), byte(c + 516 * d)};
}

class LibavDecoder final : public PictureDecoder {
public:
	std::expected<void, Error> open() {
		const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_H264);
		if (codec == nullptr) {
			return std::unexpected(failure("it was built without H.264"));
		}
		context_.reset(avcodec_alloc_context3(codec));
		packet_.reset(av_packet_alloc());
		frame_.reset(av_frame_alloc());
		if (!context_ || !packet_ || !frame_) {
			return std::unexpected(failure("no memory"));
		}
		// It comes out as it goes in, and no thread of another's runs.
		context_->thread_count = 1;
		context_->max_pixels = std::int64_t{kMostSide} * kMostSide;
		if (avcodec_open2(context_.get(), codec, nullptr) < 0) {
			return std::unexpected(failure("it cannot be opened"));
		}
		return {};
	}

	std::expected<void, Error> send(std::span<const std::byte> unit) override {
		if (unit.empty()) {
			return avcodec_send_packet(context_.get(), nullptr) < 0 ? std::unexpected(failure("the end")) : std::expected<void, Error>{};
		}
		constexpr std::size_t kMostBytes = 1U << 22U;
		if (unit.size() > kMostBytes || av_new_packet(packet_.get(), static_cast<int>(unit.size())) < 0) {
			return std::unexpected(failure("a picture is too large"));
		}
		std::ranges::transform(unit, packet_->data, [](std::byte b) { return std::to_integer<std::uint8_t>(b); });
		const int sent = avcodec_send_packet(context_.get(), packet_.get());
		av_packet_unref(packet_.get());
		return sent < 0 ? std::unexpected(failure("a picture cannot be decoded")) : std::expected<void, Error>{};
	}

	std::expected<bool, Error> receive(Picture &out, bool wanted) override {
		const int got = avcodec_receive_frame(context_.get(), frame_.get());
		if (got == AVERROR(EAGAIN) || got == AVERROR_EOF) {
			return false;
		}
		if (got < 0) {
			return std::unexpected(failure("a picture cannot be decoded"));
		}
		const bool known = (frame_->format == AV_PIX_FMT_YUV420P || frame_->format == AV_PIX_FMT_YUVJ420P) && frame_->width > 0 && frame_->height > 0 &&
						   frame_->width <= kMostSide && frame_->height <= kMostSide && std::ranges::all_of(std::span(frame_->linesize).first(3), [](int size) { return size > 0; });
		if (known && wanted) {
			convert(out);
		}
		av_frame_unref(frame_.get());
		return known ? std::expected<bool, Error>(true) : std::unexpected(failure("pictures of another form"));
	}

private:
	void convert(Picture &out) const {
		const auto width = static_cast<std::size_t>(frame_->width), height = static_cast<std::size_t>(frame_->height);
		out.width = static_cast<std::uint32_t>(width);
		out.height = static_cast<std::uint32_t>(height);
		out.rgba.resize(4 * width * height);
		// The sizes are above zero, and the lines of a plane are as long as they say.
		const auto line = [&](std::size_t plane, std::size_t row) {
			const auto stride = static_cast<std::size_t>(frame_->linesize[plane]);
			const std::size_t used = plane == 0 ? width : (width + 1) / 2;
			return std::span<const std::uint8_t>(frame_->data[plane] + row * stride, std::min(used, stride));
		};
		for (std::size_t y = 0; y < height; ++y) {
			const auto bright = line(0, y), blue = line(1, y / 2), red = line(2, y / 2);
			for (std::size_t x = 0; x < std::min(bright.size(), 2 * std::min(blue.size(), red.size())); ++x) {
				const auto rgb = color(bright[x], blue[x / 2], red[x / 2]);
				const std::size_t at = 4 * (y * width + x);
				std::ranges::copy(rgb, out.rgba.begin() + static_cast<std::ptrdiff_t>(at));
				out.rgba[at + 3] = 255;
			}
		}
	}

	std::unique_ptr<AVCodecContext, Free> context_;
	std::unique_ptr<AVPacket, Free> packet_;
	std::unique_ptr<AVFrame, Free> frame_;
};

}  // namespace

std::expected<std::unique_ptr<PictureDecoder>, Error> PictureDecoder::create() {
	av_log_set_level(AV_LOG_QUIET);
	auto out = std::make_unique<LibavDecoder>();
	if (auto done = out->open(); !done) {
		return std::unexpected(done.error());
	}
	return out;
}

}  // namespace socom::film
