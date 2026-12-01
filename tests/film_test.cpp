// Films that are made here.
#include <algorithm>
#include <cstdio>
#include <optional>
#include <random>
#include <string>

#include "film/player.h"

using namespace socom;
using Bytes = std::vector<std::byte>;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

void put(Bytes &out, std::uint32_t value, unsigned size) {
	for (unsigned i = size; i > 0; --i) {
		out.push_back(static_cast<std::byte>(value >> (8 * (i - 1))));
	}
}

void packet(Bytes &out, std::uint32_t code, const Bytes &body) {
	put(out, code, 4);
	put(out, static_cast<std::uint32_t>(body.size() + 5), 2);
	put(out, 0x8080, 2);
	put(out, 2, 1);  // of stuffing
	put(out, 0xFFFF, 2);
	out.insert(out.end(), body.begin(), body.end());
}

Bytes unit(std::uint8_t number) {
	Bytes out;
	put(out, 1, 4);
	put(out, 9, 1);
	put(out, number, 1);
	return out;
}

// Two units, the second over two packets, and two frames of sound of 16 bytes over two.
Bytes filmOf(std::uint32_t code = 0x2801, std::uint32_t second = 0x2801) {
	Bytes out;
	for (const char c : {'P', 'S', 'M', 'F', '0', '0', '1', '2'}) {
		out.push_back(static_cast<std::byte>(c));
	}
	put(out, 0x20, 4);
	out.resize(0x20);
	put(out, 0x1BA, 4);
	out.resize(out.size() + 9);
	put(out, 2, 1);  // of stuffing
	put(out, 0, 2);
	put(out, 0x1BB, 4);
	put(out, 3, 2);
	put(out, 0, 3);
	Bytes first = unit(1), last = unit(2), sound;
	first.insert(first.end(), last.begin(), last.begin() + 3);
	packet(out, 0x1E0, first);
	for (const std::uint32_t one : {code, second}) {
		put(sound, 0x0FD0, 2);
		put(sound, one, 2);
		put(sound, 0, 4);
		for (int i = 0; i < 16; ++i) {
			put(sound, one & 0xFF, 1);
		}
	}
	Bytes half(4), rest(4), other(4, std::byte{1});
	half.insert(half.end(), sound.begin(), sound.begin() + 20);
	rest.insert(rest.end(), sound.begin() + 20, sound.end());
	other.resize(20);
	packet(out, 0x1BD, half);
	packet(out, 0x1BD, other);  // another stream
	put(out, 0x1BE, 4);
	put(out, 1, 2);
	put(out, 0xFF, 1);
	packet(out, 0x1E0, Bytes(last.begin() + 3, last.end()));
	packet(out, 0x1BD, rest);
	const auto size = static_cast<std::uint32_t>(out.size() - 0x20);
	for (unsigned i = 0; i < 4; ++i) {
		out[12 + i] = static_cast<std::byte>(size >> (8 * (3 - i)));
	}
	return out;
}

void testParse() {
	const Bytes good = filmOf();
	const auto film = formats::parseFilm(good);
	check(film && film->units == std::vector<std::pair<std::size_t, std::size_t>>{{0, 6}, {6, 6}} && film->sound.size() == 32 && film->stream.frames == 2 && film->stream.frameSize == 16 && film->stream.channels == 2,
		  "a film" + (film ? std::string() : ": " + film.error().message));
	for (std::size_t size = 0; size < good.size(); ++size) {
		check(!formats::parseFilm(std::span(good).first(size)), "cut off at " + std::to_string(size));
	}
	check(!formats::parseFilm(filmOf(0x2401, 0x2401)), "another number of channels");
	check(!formats::parseFilm(filmOf(0x2801, 0x2802)), "frames that differ");
	std::mt19937 random(11);
	for (int i = 0; i < 20'000; ++i) {
		Bytes changed = good;
		for (int k = 0; k < 2; ++k) {
			changed[random() % changed.size()] = static_cast<std::byte>(random());
		}
		if (const auto odd = formats::parseFilm(changed)) {
			check(std::ranges::all_of(odd->units, [&](const auto &one) { return one.first + one.second <= odd->picture.size(); }) && odd->sound.size() == odd->stream.frames * odd->stream.frameSize, "inside");
		}
	}
}

// Makes a picture of one pixel of each unit, one unit late.
class Late final : public film::PictureDecoder {
public:
	std::expected<void, film::Error> send(std::span<const std::byte> one) override {
		if (one.empty()) {
			ready = waiting;
			waiting.reset();
			return {};
		}
		const int number = std::to_integer<int>(one[5]);
		if (number == 99) {
			return std::unexpected(film::Error{formats::ErrorCode::Corrupt, "99"});
		}
		ready = waiting;
		waiting = number;
		return {};
	}
	std::expected<bool, film::Error> receive(film::Picture &out, bool wanted) override {
		if (!ready) {
			return false;
		}
		converted += wanted ? 1 : 0;
		if (wanted) {
			out = {1, 1, {static_cast<std::uint8_t>(*ready), 0, 0, 255}};
		}
		ready.reset();
		return true;
	}
	int converted = 0;

private:
	std::optional<int> waiting, ready;
};

void testPlayer() {
	const auto filmWith = [](const std::vector<std::uint8_t> &numbers) {
		auto out = std::make_shared<formats::Film>();
		for (const std::uint8_t number : numbers) {
			const Bytes one = unit(number);
			out->units.emplace_back(out->picture.size(), one.size());
			out->picture.insert(out->picture.end(), one.begin(), one.end());
		}
		return out;
	};
	constexpr double kPicture = 1001.0 / 30'000;
	auto player = film::Player::create(filmWith({1, 2, 3, 4}), std::make_unique<Late>());
	check(player && player->step(0) && player->picture().rgba[0] == 1, "the first at once");
	check(!player->step(kPicture / 2) && player->step(kPicture * 0.6) && player->picture().rgba[0] == 2, "the next in its time");
	check(player->step(kPicture * 2) && player->picture().rgba[0] == 4 && !player->done(), "one that is late is passed by");
	check(!player->step(kPicture) && player->done() && !player->step(1) && player->picture().rgba[0] == 4, "the end");
	auto broken = film::Player::create(filmWith({1, 99, 2}), std::make_unique<Late>());
	check(broken->step(0) && broken->step(kPicture) && broken->picture().rgba[0] == 2 && broken->problems() == 1, "one that is broken is left out");
	auto none = film::Player::create(filmWith({}), std::make_unique<Late>());
	check(!none->step(0) && none->done(), "none at all");
}

// Whatever the bytes are, the decoder that is built in is an error or makes pictures.
void testDecoder() {
	auto decoder = film::PictureDecoder::create();
	check(decoder.has_value() == (SOCOM_LIBAVCODEC != 0), "there is one if it is built in");
	if (!decoder) {
		return;
	}
	std::mt19937 random(2);
	film::Picture out;
	for (int i = 0; i < 300; ++i) {
		Bytes wild = unit(0x10);
		for (int k = 0; k < 200; ++k) {
			wild.push_back(static_cast<std::byte>(random()));
		}
		(void)(*decoder)->send(wild);
		if (const auto got = (*decoder)->receive(out, true); got && *got) {
			check(out.rgba.size() == 4ULL * out.width * out.height, "a whole picture");
		}
	}
	(void)(*decoder)->send({});
	(void)(*decoder)->receive(out, true);
}

}  // namespace

int main() {
	testParse();
	testPlayer();
	testDecoder();
	if (failures == 0) {
		std::puts("film: ok");
	}
	return failures == 0 ? 0 : 1;
}
