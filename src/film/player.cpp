#include "film/player.h"

#include <utility>

namespace socom::film {

std::expected<Player, Error> Player::create(std::shared_ptr<const formats::Film> film, std::unique_ptr<PictureDecoder> decoder) {
	if (!decoder) {
		auto made = PictureDecoder::create();
		if (!made) {
			return std::unexpected(made.error());
		}
		decoder = std::move(*made);
	}
	return Player(std::move(film), std::move(decoder));
}

bool Player::next(bool wanted) {
	while (true) {
		const auto got = decoder_->receive(picture_, wanted);
		if (got && *got) {
			++shown_;
			return true;
		}
		problems_ += got ? 0U : 1U;
		if (ended_) {
			return false;
		}
		if (unit_ < film_->units.size()) {
			const auto [begin, size] = film_->units[unit_++];
			problems_ += decoder_->send(std::span(film_->picture).subspan(begin, size)) ? 0U : 1U;
		} else {
			ended_ = true;
			(void)decoder_->send({});
		}
	}
}

bool Player::step(double seconds) {
	time_ += seconds;
	// How many pictures are to have come by now.
	const auto wanted = static_cast<std::uint64_t>(time_ * formats::Film::kRate / formats::Film::kRateOver) + 1;
	bool fresh = false;
	while (!over_ && shown_ < wanted) {
		if (!next(shown_ + 1 == wanted)) {
			over_ = true;
		} else {
			fresh = true;
		}
	}
	return fresh;
}

}  // namespace socom::film
