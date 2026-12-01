#pragma once

#include <memory>

#include "film/picture_decoder.h"

namespace socom::film {

// Plays the picture of a film by time. Its sound is the film's own, for who plays streams.
class Player {
public:
	// What decodes it is made here unless it is given.
	[[nodiscard]] static std::expected<Player, Error> create(std::shared_ptr<const formats::Film> film, std::unique_ptr<PictureDecoder> decoder = nullptr);

	// Goes on by some time. True if there is another picture than before.
	bool step(double seconds);
	[[nodiscard]] const Picture &picture() const { return picture_; }
	// All pictures were there for their time.
	[[nodiscard]] bool done() const { return over_; }
	// Units that could not be decoded.
	[[nodiscard]] std::uint32_t problems() const { return problems_; }
	[[nodiscard]] const formats::Film &film() const { return *film_; }
	[[nodiscard]] const std::shared_ptr<const formats::Film> &shared() const { return film_; }

private:
	Player(std::shared_ptr<const formats::Film> film, std::unique_ptr<PictureDecoder> decoder) : film_(std::move(film)), decoder_(std::move(decoder)) {}
	// The next picture, if there is one at all.
	bool next(bool wanted);

	std::shared_ptr<const formats::Film> film_;
	std::unique_ptr<PictureDecoder> decoder_;
	Picture picture_;
	double time_ = 0;
	std::size_t unit_ = 0;       // that is sent next
	std::uint64_t shown_ = 0;    // pictures that came out
	bool ended_ = false, over_ = false;
	std::uint32_t problems_ = 0;
};

}  // namespace socom::film
