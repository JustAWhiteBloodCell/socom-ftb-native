#pragma once

#include <array>
#include <optional>

#include "assets/interface.h"
#include "audio/output.h"
#include "formats/zar.h"

namespace socom::apps {

// What is heard of a disc: sounds of banks, and streams, by their names. Without a device, or what is needed, it goes on quietly and tells so.
class Sounds {
public:
	// The tree may not go before it.
	Sounds(vfs::Tree &tree, bool wanted, std::initializer_list<const char *> banks);
	Sounds(const Sounds &) = delete;
	Sounds &operator=(const Sounds &) = delete;

	// From 0 to 1, as options have them.
	struct Volumes {
		float effects = 1, music = 1, speech = 1;
	};
	void setVolumes(const Volumes &volumes);
	void play(std::uint32_t name);
	// Streams get quiet within a second.
	void fade();
	void stop();
	// Quiet for a while, as during a mission: streams go on later where they are.
	void leave();
	// To be called for every picture.
	void step();
	// Tells what was not heard.
	void tell() const;

private:
	struct Archive {
		std::unique_ptr<formats::FileSource> source;
		std::map<std::uint32_t, formats::ZarEntry> files;  // by the hashes of their names
	};
	void play(std::uint32_t name, int depth);
	std::expected<void, formats::Error> playStream(const formats::ListedSound &sound);

	std::vector<Archive> archives_;
	formats::SoundList list_;
	audio::Player player_;
	audio::Streams streams_;
	std::optional<audio::Output> output_;
	float effects_ = 1;
	std::uint32_t random_ = 1;
	std::map<std::string, std::uint32_t> missed_;
};

}  // namespace socom::apps
