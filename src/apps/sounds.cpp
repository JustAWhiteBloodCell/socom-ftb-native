#include "sounds.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>

#include "formats/names.h"

namespace socom::apps {

namespace {

constexpr std::array<const char *, 2> kArchives{"PSP_GAME/USRDIR/RUN/SOUNDS/VAGSTORE.ZAR", "PSP_GAME/USRDIR/RUN/SOUNDS/VAGS_ENG.ZAR"};
constexpr int kDeepest = 4;  // of choices of choices
constexpr std::size_t kMostMissed = 64, kMostPlaced = 64;

// How loud an option is: as volumes of banks, docs/re/sound-banks.md.
float loudness(float option) {
	const float part = std::clamp(option, 0.0F, 1.0F);
	return part * part;
}

}  // namespace

Sounds::Sounds(vfs::Tree &tree, bool wanted, const std::vector<std::string> &banks) {
	if (!wanted) {
		return;
	}
	auto output = audio::Output::create();
	if (!output) {
		std::fprintf(stderr, "no sound: %s\n", output.error().c_str());
		return;
	}
	output_.emplace(std::move(*output));
	for (const std::string &name : banks) {
		if (auto bank = assets::loadSoundBank(tree, name)) {
			player_.add(std::make_shared<const formats::SoundBank>(std::move(*bank)));
		} else {
			std::fprintf(stderr, "%s\n", bank.error().message.c_str());
		}
	}
	if (auto list = assets::loadSoundList(tree)) {
		list_ = std::move(*list);
	} else {
		std::fprintf(stderr, "%s\n", list.error().message.c_str());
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

void Sounds::play(std::uint32_t name, const std::optional<Point> &at, float part, int depth) {
	if (!output_ || depth > kDeepest || name == 0) {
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
		if (const auto done = playStream(name, found->second); !done) {
			why = done.error().message;
		}
	} else if (found->second.kind == formats::ListedSound::Kind::Choice && !found->second.choices.empty()) {
		random_ = random_ * 1'664'525 + 1'013'904'223;
		play(found->second.choices[(random_ >> 16) % found->second.choices.size()], at, part, depth + 1);
	} else {
		why = "a sound of a kind that is not done";
	}
	if (!why.empty() && (missed_.size() < kMostMissed || missed_.contains(why))) {
		++missed_[why];
	}
}

std::expected<void, formats::Error> Sounds::playStream(std::uint32_t name, const formats::ListedSound &sound) {
	for (Archive &archive : archives_) {
		if (const auto file = archive.files.find(sound.file); file != archive.files.end()) {
			const auto stream = formats::parseSoundStream(*archive.source, file->second.offset, file->second.size);
			return stream ? streams_.play(*archive.source, *stream, static_cast<std::size_t>(sound.part), nullptr, name) : std::unexpected(stream.error());
		}
	}
	return std::unexpected(formats::Error{formats::ErrorCode::OutOfRange, "a stream whose file is in no archive"});
}

void Sounds::end(std::uint32_t name) {
	streams_.fade(audio::kRate, name);
	for (const Placed &placed : placed_) {
		if (placed.name == name) {
			player_.stop(placed.tag);
		}
	}
}

void Sounds::fade() { streams_.fade(audio::kRate); }

void Sounds::stop() {
	streams_.stop();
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
