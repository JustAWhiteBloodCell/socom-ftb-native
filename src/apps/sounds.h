#pragma once

#include <array>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "assets/interface.h"
#include "audio/output.h"
#include "formats/film.h"
#include "formats/zar.h"

namespace socom::apps {

// The file of a bank a mission names. Its people's bank, P1A_CHAR, has no file: it is the chosen teammate's, P1A_L, _W or
// _B for gv_Sidekick 0, 1 and 2 (docs/re/sound-list.md). Other banks are their own file.
[[nodiscard]] std::string bankFile(const std::string &bank, std::uint32_t sidekick);

// The disc's list of sounds, read as its game's reader reads it.
[[nodiscard]] std::expected<formats::SoundList, formats::Error> listOfSounds(vfs::Tree &tree, const formats::SoundListReader &reader);

// What is heard of a disc: sounds of banks, and streams, by their names. Without a device, or what is needed, it goes on quietly and tells so.
class Sounds {
public:
	// The tree may not go before it. The list of sounds is read by the game's reader.
	Sounds(vfs::Tree &tree, const formats::SoundListReader &list, bool wanted, const std::vector<std::string> &banks);
	// Of Fireteam Bravo 2, for its menus.
	Sounds(vfs::Tree &tree, bool wanted, const std::vector<std::string> &banks) : Sounds(tree, formats::SoundListTable{}, wanted, banks) {}
	// Without a device: what would be heard is mixed by hear, so that a check can listen.
	struct Captured {};
	Sounds(vfs::Tree &tree, const formats::SoundListReader &list, Captured, const std::vector<std::string> &banks);
	Sounds(const Sounds &) = delete;
	Sounds &operator=(const Sounds &) = delete;

	// From 0 to 1, as options have them.
	struct Volumes {
		float effects = 1, music = 1, speech = 1;
	};
	// As a new profile has them.
	static constexpr Volumes kUsual{1, 0.85F, 1};
	void setVolumes(const Volumes &volumes);
	using Point = std::array<float, 3>;
	// at: where it comes from, if from somewhere. part: of its volume.
	void play(std::uint32_t name, const std::optional<Point> &at = {}, float part = 1);
	// What someone says there: a stream too is as loud as it is from there, where it begins.
	void say(std::uint32_t name, const std::optional<Point> &at);
	// One that goes on, so that it is begun again after loading.
	void keep(std::uint32_t name, const std::optional<Point> &at);
	// What was begun with keep and plays still, and all of that again.
	[[nodiscard]] std::string going() const;
	void resume(std::string_view going);
	// One sound, whatever of it plays.
	void end(std::uint32_t name);
	// Who hears, and what they look at, as a player's yaw.
	void listen(const Point &ear, float yaw);
	// The steps of a sequence of the list, or none.
	[[nodiscard]] std::vector<formats::ListedSound::Step> sequence(std::uint32_t name) const;
	// Music, of which there is one at a time.
	void music(std::uint32_t name);
	[[nodiscard]] bool musicPlaying() const;
	void fadeMusic();
	// The sound of a film, until it is ended or another begins.
	void film(std::shared_ptr<const formats::Film> film);
	void endFilm();
	// Streams get quiet within a second.
	void fade();
	void stop();
	// Quiet for a while, as during a mission: streams go on later where they are.
	void leave();
	// To be called for every picture.
	void step();
	// Tells what was not heard.
	void tell() const;
	// Of one that is captured: adds what it hears next to frames of two samples, left and right. Nothing for one with a device.
	void hear(std::span<float> out);

private:
	struct Archive {
		std::unique_ptr<formats::FileSource> source;
		std::map<std::uint32_t, formats::ZarEntry> files;  // by the hashes of their names
	};
	// What comes from somewhere and goes on.
	struct Placed {
		std::uint32_t tag = 0, name = 0;
		Point at{};
		float near = 0, far = 0, part = 1;
	};
	struct Heard {
		float volume = 1;
		int pan = 0;
	};
	void load(vfs::Tree &tree, const formats::SoundListReader &reader, const std::vector<std::string> &banks);
	[[nodiscard]] bool audible() const { return output_.has_value() || captured_; }
	void play(std::uint32_t name, const std::optional<Point> &at, float part, int depth, bool said = false, std::uint32_t tag = 0);
	std::expected<void, formats::Error> playStream(std::uint32_t name, const formats::ListedSound &sound, float part, std::uint32_t tag);
	[[nodiscard]] Heard heard(const Placed &placed) const;

	std::vector<Archive> archives_;
	std::unique_ptr<formats::Source> film_;
	formats::SoundList list_;
	formats::BankSounds bankSounds_;
	audio::Player player_;
	audio::Streams streams_;
	std::optional<audio::Output> output_;
	bool captured_ = false;
	struct Kept {
		std::uint32_t name = 0;
		std::optional<Point> at;
		std::uint32_t tag = 0;  // or 0, of a stream
	};
	std::vector<Kept> kept_;
	std::vector<Placed> placed_;
	std::uint32_t tags_ = 0;
	Point ear_{};
	float yaw_ = 0;
	float effects_ = 1;
	std::uint32_t random_ = 1;
	std::map<std::string, std::uint32_t> missed_;
};

}  // namespace socom::apps
