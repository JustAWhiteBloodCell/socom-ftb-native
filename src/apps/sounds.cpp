#include "sounds.h"

#include <algorithm>
#include <cstdio>

#include "formats/names.h"

namespace socom::apps {

namespace {

constexpr std::array<const char *, 2> kArchives{"PSP_GAME/USRDIR/RUN/SOUNDS/VAGSTORE.ZAR", "PSP_GAME/USRDIR/RUN/SOUNDS/VAGS_ENG.ZAR"};
constexpr int kDeepest = 4;  // of choices of choices
constexpr std::size_t kMostMissed = 64;

// How loud an option is: as volumes of banks, docs/re/sound-banks.md.
float loudness(float option) {
	const float part = std::clamp(option, 0.0F, 1.0F);
	return part * part;
}

}  // namespace

Sounds::Sounds(vfs::Tree &tree, bool wanted, std::initializer_list<const char *> banks) {
	if (!wanted) {
		return;
	}
	auto output = audio::Output::create();
	if (!output) {
		std::fprintf(stderr, "no sound: %s\n", output.error().c_str());
		return;
	}
	output_.emplace(std::move(*output));
	for (const char *name : banks) {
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
	streams_.setVolume(static_cast<std::size_t>(formats::ListedSound::Part::Music), loudness(volumes.music));
	streams_.setVolume(static_cast<std::size_t>(formats::ListedSound::Part::Speech), loudness(volumes.speech));
}

void Sounds::play(std::uint32_t name) { play(name, 0); }

void Sounds::play(std::uint32_t name, int depth) {
	if (!output_ || depth > kDeepest) {
		return;
	}
	const auto found = list_.find(name);
	std::string why;
	if (found == list_.end() || found->second.kind == formats::ListedSound::Kind::Bank) {
		player_.play(name, effects_);
	} else if (found->second.kind == formats::ListedSound::Kind::Stream) {
		if (const auto done = playStream(found->second); !done) {
			why = done.error().message;
		}
	} else if (found->second.kind == formats::ListedSound::Kind::Choice && !found->second.choices.empty()) {
		random_ = random_ * 1'664'525 + 1'013'904'223;
		play(found->second.choices[(random_ >> 16) % found->second.choices.size()], depth + 1);
	} else {
		why = "a sound of a kind that is not done";
	}
	if (!why.empty() && (missed_.size() < kMostMissed || missed_.contains(why))) {
		++missed_[why];
	}
}

std::expected<void, formats::Error> Sounds::playStream(const formats::ListedSound &sound) {
	for (Archive &archive : archives_) {
		if (const auto file = archive.files.find(sound.file); file != archive.files.end()) {
			const auto stream = formats::parseSoundStream(*archive.source, file->second.offset, file->second.size);
			return stream ? streams_.play(*archive.source, *stream, static_cast<std::size_t>(sound.part)) : std::unexpected(stream.error());
		}
	}
	return std::unexpected(formats::Error{formats::ErrorCode::OutOfRange, "a stream whose file is in no archive"});
}

void Sounds::fade() { streams_.fade(audio::kRate); }

void Sounds::stop() {
	streams_.stop();
	leave();
}

void Sounds::leave() {
	player_.stop();
	if (output_) {
		output_->drop();
	}
}

void Sounds::step() {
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
