// Reads every sound bank of a disc and plays each of their sounds for a while, without a device. Or listens to one stream as
// the engine plays it, with the player's overrides: what a set does to the sounds is heard so.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "assets/interface.h"
#include "audio/player.h"
#include "audio/stream_decoder.h"
#include "cache/sha256.h"
#include "formats/names.h"
#include "formats/zar.h"
#include "game/profile.h"
#include "overrides/open.h"
#include "sounds.h"

using namespace socom;

namespace {

constexpr std::size_t kSeconds = 4;

// How the disc's game reads its list of sounds.
std::expected<std::shared_ptr<const formats::SoundListReader>, formats::Error> listReader(vfs::Tree &tree) {
	const auto id = vfs::discId(tree);
	const auto profile = id ? game::profileFor(*id) : std::unexpected(id.error());
	if (!profile) {
		return std::unexpected(profile.error());
	}
	return (*profile)->assets().readers.sounds;
}

// The loudest sample of a sound.
float loudest(audio::Player &player, std::vector<float> &buffer) {
	player.mix(buffer);
	float out = 0;
	for (const float value : buffer) {
		out = std::max(out, std::isfinite(value) ? std::abs(value) : 1000.0F);
	}
	return out;
}

// Reads the headers of all streams, and decodes the first frames of each if that is built in.
std::uint32_t streams(vfs::Tree &tree) {
	constexpr std::uint64_t kFrames = 12;
	std::uint32_t files = 0, refused = 0, loops = 0, frames = 0, undecoded = 0, silent = 0, bad = 0;
	const auto reader = listReader(tree);
	const auto list = reader ? apps::listOfSounds(tree, **reader) : std::unexpected(reader.error());
	if (!list) {
		std::printf("no list of sounds: %s\n", list.error().message.c_str());
	}
	std::size_t listed = 0;
	for (const char *path : {"PSP_GAME/USRDIR/RUN/SOUNDS/VAGSTORE.ZAR", "PSP_GAME/USRDIR/RUN/SOUNDS/VAGS_ENG.ZAR"}) {
		const vfs::Entry *file = tree.find(path);
		if (file == nullptr) {
			continue;
		}
		formats::FileSource source(tree, *file);
		const auto zar = formats::Zar::open(source);
		if (!zar) {
			std::printf("%s: %s\n", path, zar.error().message.c_str());
			++refused;
			continue;
		}
		for (const formats::ZarEntry &entry : zar->entries()) {
			if (entry.name == "padding") {
				continue;
			}
			++files;
			const auto stream = formats::parseSoundStream(source, entry.offset, entry.size);
			if (!stream) {
				std::printf("%s: %s\n", entry.name.c_str(), stream.error().message.c_str());
				++refused;
				continue;
			}
			loops += stream->loop ? 1U : 0U;
			const auto decoder = audio::StreamDecoder::create(*stream);
			if (!decoder) {
				continue;
			}
			std::vector<std::byte> frame(stream->frameSize);
			std::vector<float> out;
			std::uint32_t lost = 0;
			for (std::uint64_t i = 0; i < std::min(stream->frames, kFrames); ++i) {
				++frames;
				lost += !source.read(stream->dataAt + i * stream->frameSize, frame) || !(*decoder)->decode(frame, out) ? 1U : 0U;
			}
			if (lost > 0) {
				std::printf("%s: %u of its first frames are not decoded\n", entry.name.c_str(), lost);
			}
			undecoded += lost;
			float loud = 0;
			for (const float value : out) {
				bad += std::isfinite(value) ? 0U : 1U;
				loud = std::max(loud, std::abs(value));
			}
			silent += loud < 0.0001F ? 1U : 0U;
		}
	}
	for (const auto &[name, sound] : list.value_or(formats::SoundList{})) {
		listed += sound.kind == formats::ListedSound::Kind::Stream ? 1U : 0U;
	}
	std::printf("%u streams, %u refused, %u loop, %zu in the list; %u frames, %u not decoded; %u streams silent, %u samples not finite\n", files, refused, loops, listed, frames, undecoded,
				silent, bad);
	// Three files are damaged on the disc itself, docs/re/sound-list.md.
	const bool many = refused > files / 100 || undecoded > frames / 100;
	return bad + (many ? 1U : 0U) + (list ? 0U : 1U);
}

// Plays the sound of the list whose stream has that file name, as the engine does, and tells what is heard of it: how many
// frames are not silent, the loudest, and a digest of the samples, so that two can be compared.
int listen(const std::string &image, const std::string &name, const overrides::Choice &choice) {
	constexpr std::size_t kPiece = 2048;
	auto opened = overrides::open(image, choice);
	if (!opened) {
		std::fprintf(stderr, "%s\n", opened.error().message.c_str());
		return 1;
	}
	for (const std::string &line : overrides::describe(*opened)) {
		std::fprintf(stderr, "%s\n", line.c_str());
	}
	vfs::Tree &tree = *opened->tree;
	const auto reader = listReader(tree);
	const auto list = reader ? apps::listOfSounds(tree, **reader) : std::unexpected(reader.error());
	if (!list) {
		std::fprintf(stderr, "%s\n", list.error().message.c_str());
		return 1;
	}
	const std::uint32_t file = formats::nameHash(name);
	const auto listed = std::ranges::find_if(*list, [&](const auto &one) { return one.second.kind == formats::ListedSound::Kind::Stream && one.second.file == file; });
	if (listed == list->end()) {
		std::printf("%s: no sound of the list is that stream\n", name.c_str());
		return 1;
	}
	apps::Sounds sounds(tree, **reader, apps::Sounds::Captured{}, {});
	sounds.play(listed->first);
	std::vector<float> piece(2 * kPiece);
	std::vector<std::int16_t> samples;
	std::size_t loud = 0;
	float loudest = 0;
	for (std::size_t frames = 0; frames < audio::kRate * kSeconds; frames += kPiece) {
		std::ranges::fill(piece, 0.0F);
		sounds.hear(piece);
		for (const float value : piece) {
			loudest = std::max(loudest, std::isfinite(value) ? std::abs(value) : 1000.0F);
			samples.push_back(static_cast<std::int16_t>(std::lround(std::clamp(value, -1.0F, 1.0F) * 32767)));
			loud += samples.back() != 0 ? 1U : 0U;
		}
	}
	const auto digest = cache::sha256(std::as_bytes(std::span(samples)));
	std::printf("%s: sound %08X, %zu of %zu samples heard in %zu s, loudest %.3f, samples %s\n", name.c_str(), listed->first, loud, samples.size(), kSeconds,
				static_cast<double>(loudest), cache::toHex(digest).substr(0, 16).c_str());
	sounds.tell();
	return loud > 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char **argv) {
	if (argc >= 4 && std::strcmp(argv[2], "--stream") == 0) {
		overrides::Choice choice;
		for (int i = 4; i < argc; ++i) {
			if (!overrides::take(choice, argc, argv, i)) {
				std::fprintf(stderr, "unknown option %s\n", argv[i]);
				return 2;
			}
		}
		return listen(argv[1], argv[3], choice);
	}
	if (argc != 2 && argc != 3) {
		std::fprintf(stderr, "usage: disc_sounds IMAGE [BANK]\n       disc_sounds IMAGE --stream NAME %s\n  With BANK, as UI, its sounds are told one by one. With --stream, the sound "
					 "of the list that is that file of VAGSTORE.ZAR or VAGS_ENG.ZAR, as 645_001.AT3, is played as the engine plays it, with the player's overrides, and "
					 "what is heard of it is told.\n", overrides::kOptions);
		return 2;
	}
	auto image = disc::openDisc(argv[1]);
	auto tree = image ? vfs::IsoTree::open(std::move(*image)) : std::unexpected(image.error());
	if (!tree) {
		std::fprintf(stderr, "%s\n", tree.error().message.c_str());
		return 1;
	}
	std::vector<float> buffer(2 * audio::kRate * kSeconds);
	int banks = 0, refused = 0, sounds = 0, heard = 0, bad = 0;
	std::map<std::string, std::uint32_t> undone;
	const auto echo = assets::loadSoundBank(*tree, "ECHO");
	for (const auto &[key, file] : tree->entries()) {
		const std::size_t slash = file.path.find_last_of('/');
		const std::string name = file.path.substr(slash == std::string::npos ? 0 : slash + 1);
		if (name.size() < 4 || !(name.ends_with(".BNK") || name.ends_with(".bnk"))) {
			continue;
		}
		const std::string plain = name.substr(0, name.size() - 4);
		if (argc == 3 && plain != argv[2]) {
			continue;
		}
		auto parsed = assets::loadSoundBank(*tree, plain);
		++banks;
		if (!parsed) {
			++refused;
			std::printf("%s: %s\n", name.c_str(), parsed.error().message.c_str());
			continue;
		}
		const auto bank = std::make_shared<const formats::SoundBank>(std::move(*parsed));
		for (const formats::BankSound &sound : bank->sounds) {
			++sounds;
			audio::Player player;
			player.add(bank);
			if (echo) {
				player.add(std::make_shared<const formats::SoundBank>(*echo));
			}
			if (sound.name.empty() || !player.play(sound.name)) {
				continue;
			}
			const float loud = loudest(player, buffer);
			heard += loud > 0 ? 1 : 0;
			bad += loud > 1 ? 1 : 0;
			for (const auto &[what, times] : player.undone()) {
				undone[what] += times;
			}
			if (argc == 3) {
				std::printf("  %-16s volume %3u group %2u, %2zu grains, loudest %.3f%s\n", sound.name.c_str(), sound.volume, sound.group, sound.grains.size(),
							static_cast<double>(loud), player.sounds() > 0 ? ", goes on" : "");
			}
		}
	}
	std::printf("%d banks, %d refused; %d sounds, %d heard in %zu s, %d not finite\n", banks, refused, sounds, heard, kSeconds, bad);
	for (const auto &[what, times] : undone) {
		std::printf("  not done: %s (%u)\n", what.c_str(), times);
	}
	const std::uint32_t wrong = argc == 2 ? streams(*tree) : 0;
	return wrong > 0 || banks == 0 || refused > 0 || bad > 0 ? 1 : 0;
}
