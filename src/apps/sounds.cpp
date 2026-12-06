#include "sounds.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <sstream>

#include "formats/names.h"
#include "formats/zdb.h"

namespace socom::apps {

namespace {

constexpr std::array<const char *, 2> kArchives{"PSP_GAME/USRDIR/RUN/SOUNDS/VAGSTORE.ZAR", "PSP_GAME/USRDIR/RUN/SOUNDS/VAGS_ENG.ZAR"};
constexpr int kDeepest = 4;  // of choices of choices
constexpr std::size_t kMostMissed = 64, kMostPlaced = 64;
constexpr std::uint32_t kFilm = 0xFFFFFFFF;  // what its stream is called
constexpr std::uint32_t kMusicTag = 0xFFFFFFFE;

// How loud an option is: as volumes of banks, docs/re/sound-banks.md.
float loudness(float option) {
	const float part = std::clamp(option, 0.0F, 1.0F);
	return part * part;
}

// The bank of characters is of one of three files; it was the last in the first three missions.
std::string fileOf(const vfs::Tree &tree, const std::string &bank) {
	constexpr std::string_view kPeople = "_CHAR";
	const auto there = [&](const std::string &name) { return tree.find("PSP_GAME/USRDIR/RUN/SOUNDS/" + name + ".BNK") != nullptr; };
	const std::string other = bank.ends_with(kPeople) ? bank.substr(0, bank.size() - kPeople.size()) + "_W" : bank;
	return !there(bank) && there(other) ? other : bank;
}

// The list of sounds, the ZSND entry of GLOBAL.ZDB.
std::expected<std::vector<std::byte>, formats::Error> listEntry(vfs::Tree &tree) {
	constexpr const char *kFile = "PSP_GAME/USRDIR/RUN/GLOBAL.ZDB";
	const vfs::Entry *file = tree.find(kFile);
	if (file == nullptr) {
		return std::unexpected(formats::Error{formats::ErrorCode::OutOfRange, std::string("no file ") + kFile});
	}
	formats::FileSource source(tree, *file);
	const auto zdb = formats::Zdb::open(source);
	if (!zdb) {
		return std::unexpected(zdb.error());
	}
	const auto entry = std::ranges::find(zdb->entries(), "ZSND", &formats::ZdbEntry::typeName);
	if (entry == zdb->entries().end()) {
		return std::unexpected(formats::Error{formats::ErrorCode::OutOfRange, std::string(kFile) + ": no list of sounds"});
	}
	return zdb->load(*entry);
}

// Frames of a film's sound, in memory.
class FilmSource final : public formats::Source {
public:
	explicit FilmSource(std::shared_ptr<const formats::Film> film) : film_(std::move(film)) {}
	std::uint64_t size() const override { return film_->sound.size(); }
	std::expected<void, formats::Error> read(std::uint64_t offset, std::span<std::byte> out) override {
		if (offset > size() || out.size() > size() - offset) {
			return std::unexpected(formats::Error{formats::ErrorCode::OutOfRange, "the sound of a film"});
		}
		std::ranges::copy(std::span(film_->sound).subspan(static_cast<std::size_t>(offset), out.size()), out.begin());
		return {};
	}

private:
	std::shared_ptr<const formats::Film> film_;
};

}  // namespace

std::expected<formats::SoundList, formats::Error> listOfSounds(vfs::Tree &tree, const formats::SoundListReader &reader) {
	const auto entry = listEntry(tree);
	return entry ? reader.list(*entry) : std::unexpected(entry.error());
}

Sounds::Sounds(vfs::Tree &tree, const formats::SoundListReader &list, bool wanted, const std::vector<std::string> &banks) {
	if (!wanted) {
		return;
	}
	auto output = audio::Output::create();
	if (!output) {
		std::fprintf(stderr, "no sound: %s\n", output.error().c_str());
		return;
	}
	output_.emplace(std::move(*output));
	load(tree, list, banks);
}

Sounds::Sounds(vfs::Tree &tree, const formats::SoundListReader &list, Captured, const std::vector<std::string> &banks) : captured_(true) { load(tree, list, banks); }

void Sounds::load(vfs::Tree &tree, const formats::SoundListReader &reader, const std::vector<std::string> &banks) {
	const auto listed = listEntry(tree);
	if (auto list = listed ? reader.list(*listed) : std::unexpected(listed.error())) {
		list_ = std::move(*list);
	} else {
		std::fprintf(stderr, "%s: %s\n", std::string(reader.layout()).c_str(), list.error().message.c_str());
	}
	// Which sound is where in banks that do not say it.
	if (auto sounds = listed ? formats::parseBankSounds(*listed) : std::unexpected(listed.error())) {
		bankSounds_ = std::move(*sounds);
	} else {
		std::fprintf(stderr, "%s\n", sounds.error().message.c_str());
	}
	for (const std::string &name : banks) {
		if (auto bank = assets::loadSoundBank(tree, fileOf(tree, name))) {
			// Those without names of their own.
			if (const auto found = bankSounds_.find(formats::nameHash(name)); found != bankSounds_.end()) {
				for (const auto &[place, sound] : found->second) {
					if (place < bank->sounds.size() && bank->sounds[place].hash == 0) {
						bank->sounds[place].hash = sound;
					}
				}
			}
			player_.add(std::make_shared<const formats::SoundBank>(std::move(*bank)));
		} else {
			std::fprintf(stderr, "%s\n", bank.error().message.c_str());
		}
	}
	for (const char *path : kArchives) {
		const vfs::Entry *file = tree.find(path);
		if (file == nullptr) {
			std::fprintf(stderr, "no file %s\n", path);
			continue;
		}
		Archive archive{std::make_unique<formats::FileSource>(tree, *file), {}};
		const auto zar = formats::Zar::open(*archive.source);
		if (!zar) {
			std::fprintf(stderr, "%s: %s\n", path, zar.error().message.c_str());
			continue;
		}
		for (const formats::ZarEntry &entry : zar->entries()) {
			archive.files.try_emplace(formats::nameHash(entry.name), entry);
		}
		archives_.push_back(std::move(archive));
	}
}

void Sounds::setVolumes(const Volumes &volumes) {
	effects_ = loudness(volumes.effects);
	streams_.setVolume(static_cast<std::size_t>(formats::ListedSound::Part::Effects), effects_);
	streams_.setVolume(static_cast<std::size_t>(formats::ListedSound::Part::Music), loudness(volumes.music));
	streams_.setVolume(static_cast<std::size_t>(formats::ListedSound::Part::Speech), loudness(volumes.speech));
}

void Sounds::listen(const Point &ear, float yaw) {
	ear_ = ear;
	yaw_ = yaw;
}

// Quieter in a straight line from the near distance to the far one, and that squared, as volumes of banks are. docs/re/sound-list.md
Sounds::Heard Sounds::heard(const Placed &placed) const {
	const float x = placed.at[0] - ear_[0], y = placed.at[1] - ear_[1], z = placed.at[2] - ear_[2];
	const float away = std::hypot(x, y, z), room = std::max(placed.far - placed.near, 1.0F);
	const float left = std::clamp(1 - (away - placed.near) / room, 0.0F, 1.0F);
	const float s = std::sin(yaw_), c = std::cos(yaw_);
	const float turned = std::atan2(z * s - x * c, x * s + z * c) * 180 / std::numbers::pi_v<float>;
	return {placed.part * left * left, std::isfinite(turned) ? static_cast<int>(turned) : 0};
}

void Sounds::play(std::uint32_t name, const std::optional<Point> &at, float part) { play(name, at, part, 0); }

void Sounds::say(std::uint32_t name, const std::optional<Point> &at) { play(name, at, 1, 0, true); }

void Sounds::play(std::uint32_t name, const std::optional<Point> &at, float part, int depth, bool said, std::uint32_t tag) {
	if (!audible() || depth > kDeepest || name == 0) {
		return;
	}
	const auto found = list_.find(name);
	std::string why;
	if (found == list_.end() || found->second.kind == formats::ListedSound::Kind::Bank) {
		// Its tag is for what goes on, and for who ends it.
		tags_ = tags_ == 0xFFFFFFFF ? 1 : tags_ + 1;
		Placed placed{tags_, name, at.value_or(Point{}), 0, 0, part};
		Heard how{part, 0};
		if (at && found != list_.end()) {
			placed.near = found->second.near;
			placed.far = found->second.far;
			how = heard(placed);
		}
		if (player_.play(name, effects_ * how.volume, how.pan, tags_) && placed_.size() < kMostPlaced) {
			placed_.push_back(placed);
		}
	} else if (found->second.kind == formats::ListedSound::Kind::Stream) {
		const float loud = at && said ? heard({0, name, *at, found->second.near, found->second.far, part}).volume : part;
		if (const auto done = loud > 0 ? playStream(name, found->second, loud, tag) : std::expected<void, formats::Error>{}; !done) {
			why = done.error().message;
		}
	} else if (found->second.kind == formats::ListedSound::Kind::Choice && !found->second.choices.empty()) {
		random_ = random_ * 1'664'525 + 1'013'904'223;
		play(found->second.choices[(random_ >> 16) % found->second.choices.size()], at, part, depth + 1, said, tag);
	} else {
		why = "a sound of a kind that is not done";
	}
	if (!why.empty() && (missed_.size() < kMostMissed || missed_.contains(why))) {
		++missed_[why];
	}
}

std::expected<void, formats::Error> Sounds::playStream(std::uint32_t name, const formats::ListedSound &sound, float part, std::uint32_t tag) {
	for (Archive &archive : archives_) {
		if (const auto file = archive.files.find(sound.file); file != archive.files.end()) {
			const auto stream = formats::parseSoundStream(*archive.source, file->second.offset, file->second.size);
			return stream ? streams_.play(*archive.source, *stream, static_cast<std::size_t>(sound.part), nullptr, tag != 0 ? tag : name, part) : std::unexpected(stream.error());
		}
	}
	return std::unexpected(formats::Error{formats::ErrorCode::OutOfRange, "a stream whose file is in no archive"});
}

void Sounds::keep(std::uint32_t name, const std::optional<Point> &at) {
	const std::uint32_t before = tags_;
	play(name, at);
	constexpr std::size_t kMostKept = 64;
	std::erase_if(kept_, [&](const Kept &one) { return one.tag != 0 ? !player_.playing(one.tag) : !streams_.playing(one.name); });
	const bool stream = streams_.playing(name);
	if (kept_.size() < kMostKept && (stream || tags_ != before) && !(stream && std::ranges::contains(kept_, name, &Kept::name))) {
		kept_.push_back({name, at, stream ? 0 : tags_});
	}
}

std::string Sounds::going() const {
	std::ostringstream out;
	for (const Kept &one : kept_) {
		if (one.tag != 0 ? player_.playing(one.tag) : streams_.playing(one.name)) {
			out << one.name;
			for (std::size_t i = 0; one.at && i < 3; ++i) {
				out << ' ' << (*one.at)[i];
			}
			out << '\n';
		}
	}
	return out.str();
}

void Sounds::resume(std::string_view going) {
	std::istringstream lines{std::string(going)};
	constexpr int kMostLines = 64;
	std::string text;
	for (int i = 0; i < kMostLines && std::getline(lines, text); ++i) {
		std::istringstream line(text);
		std::uint32_t name = 0;
		Point at{};
		if (!(line >> name)) {
			return;
		}
		const bool placed = static_cast<bool>(line >> at[0] >> at[1] >> at[2]);
		if (placed && !std::ranges::all_of(at, [](float value) { return std::isfinite(value); })) {
			return;
		}
		keep(name, placed ? std::optional(at) : std::nullopt);
	}
}

void Sounds::end(std::uint32_t name) {
	std::erase_if(kept_, [&](const Kept &one) { return one.name == name; });
	streams_.fade(audio::kRate, name);
	for (const Placed &placed : placed_) {
		if (placed.name == name) {
			player_.stop(placed.tag);
		}
	}
}

std::vector<formats::ListedSound::Step> Sounds::sequence(std::uint32_t name) const {
	const auto found = list_.find(name);
	return found == list_.end() ? std::vector<formats::ListedSound::Step>{} : found->second.steps;
}

void Sounds::music(std::uint32_t name) { play(name, {}, 1, 0, false, kMusicTag); }

bool Sounds::musicPlaying() const { return streams_.playing(kMusicTag); }

void Sounds::fadeMusic() { streams_.fade(audio::kRate, kMusicTag); }

void Sounds::film(std::shared_ptr<const formats::Film> film) {
	endFilm();
	if (!audible() || film->stream.frames == 0) {
		return;
	}
	const formats::SoundStream stream = film->stream;
	film_ = std::make_unique<FilmSource>(std::move(film));
	if (const auto done = streams_.play(*film_, stream, static_cast<std::size_t>(formats::ListedSound::Part::Effects), nullptr, kFilm); !done) {
		++missed_[done.error().message];
	}
}

void Sounds::endFilm() {
	streams_.stop(kFilm);
	film_.reset();
}

void Sounds::fade() {
	std::erase_if(kept_, [](const Kept &one) { return one.tag == 0; });
	streams_.fade(audio::kRate);
}

void Sounds::stop() {
	kept_.clear();
	streams_.stop();
	film_.reset();
	leave();
}

void Sounds::leave() {
	player_.stop();
	placed_.clear();
	if (output_) {
		output_->drop();
	}
}

void Sounds::step() {
	std::erase_if(placed_, [&](const Placed &placed) { return !player_.playing(placed.tag); });
	for (const Placed &placed : placed_) {
		if (placed.far > 0) {
			const Heard how = heard(placed);
			player_.place(placed.tag, effects_ * how.volume, how.pan);
		}
	}
	if (output_) {
		output_->fill(player_, streams_);
	}
}

void Sounds::hear(std::span<float> out) {
	if (captured_) {
		player_.mix(out);
		streams_.mix(out);
	}
}

void Sounds::tell() const {
	for (const auto &[what, times] : player_.undone()) {
		std::printf("not heard: %s (%u)\n", what.c_str(), times);
	}
	for (const auto &[what, times] : missed_) {
		std::printf("not heard: %s (%u)\n", what.c_str(), times);
	}
	if (streams_.problems() > 0) {
		std::printf("not heard: %u frames of streams\n", streams_.problems());
	}
}

}  // namespace socom::apps
