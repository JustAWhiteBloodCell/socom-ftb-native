// Reads every sound bank of a disc and plays each of their sounds for a while, without a device.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "assets/interface.h"
#include "audio/player.h"

using namespace socom;

namespace {

constexpr std::size_t kSeconds = 4;

// The loudest sample of a sound.
float loudest(audio::Player &player, std::vector<float> &buffer) {
	player.mix(buffer);
	float out = 0;
	for (const float value : buffer) {
		out = std::max(out, std::isfinite(value) ? std::abs(value) : 1000.0F);
	}
	return out;
}

}  // namespace

int main(int argc, char **argv) {
	if (argc != 2 && argc != 3) {
		std::fprintf(stderr, "usage: disc_sounds IMAGE [BANK]\n  With BANK, as UI, its sounds are told one by one.\n");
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
	return banks == 0 || refused > 0 || bad > 0 ? 1 : 0;
}
