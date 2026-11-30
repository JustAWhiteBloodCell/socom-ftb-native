// What of the menus stays.
#include <cstdio>
#include <fstream>
#include <limits>
#include <random>

#include "../src/apps/campaign.h"

using namespace socom;
using apps::Campaign;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

const std::string kDisc = "TEST-00001";

Campaign some() { return {{{1, 2}, {5, 1}}, {{7, 0xFFFFFF}}, {{"a", 85}, {"b", -0.5}}}; }

void testBytes() {
	const auto bytes = apps::saveCampaign(some(), kDisc);
	const auto again = apps::loadCampaign(bytes, kDisc);
	check(again && *again == some(), "comes back" + (again ? "" : ": " + again.error()));
	check(apps::loadCampaign(apps::saveCampaign({}, kDisc), kDisc) == Campaign{}, "an empty one");
	const auto other = apps::loadCampaign(bytes, "TEST-00002");
	check(!other && other.error().contains(kDisc), "of another disc");
	int cut = 0;
	for (std::size_t n = 0; n < bytes.size(); ++n) {
		cut += apps::loadCampaign(std::span(bytes).first(n), kDisc) ? 1 : 0;
		auto changed = bytes;
		changed[n] ^= std::byte{0x10};
		cut += apps::loadCampaign(changed, kDisc) ? 1 : 0;
	}
	check(cut == 0, "cut or changed");
	auto version = bytes;
	version[4] = std::byte{9};
	check(apps::loadCampaign(version, kDisc).error().contains("version"), "another version");
	auto longer = bytes;
	longer.push_back(std::byte{0});
	check(!apps::loadCampaign(longer, kDisc), "longer");
	Campaign bad = some();
	bad.options["a"] = std::numeric_limits<double>::infinity();
	check(!apps::loadCampaign(apps::saveCampaign(bad, kDisc), kDisc), "no number");
	bad = some();
	bad.options[std::string(65, 'x')] = 1;
	check(!apps::loadCampaign(apps::saveCampaign(bad, kDisc), kDisc), "a long name");
	bad = some();
	for (std::uint32_t i = 0; i < 5000; ++i) {
		bad.regions[i] = 1;
	}
	check(!apps::loadCampaign(apps::saveCampaign(bad, kDisc), kDisc), "too many");
	std::mt19937 random(3);
	for (int i = 0; i < 20'000; ++i) {
		std::vector<std::byte> wild(random() % 80);
		for (std::byte &b : wild) {
			b = static_cast<std::byte>(random());
		}
		(void)apps::loadCampaign(wild, kDisc);
	}
}

void testFile() {
	const auto directory = std::filesystem::temp_directory_path() / ("socom-campaign-" + std::to_string(std::random_device{}()));
	std::filesystem::create_directory(directory);
	const auto file = directory / "campaign.save";
	const auto none = apps::readCampaign(file, kDisc);
	check(none && !*none, "no file");
	check(apps::writeCampaign(file, {}, kDisc).has_value() && apps::writeCampaign(file, some(), kDisc).has_value(), "written, and again");
	const auto read = apps::readCampaign(file, kDisc);
	check(read && *read && **read == some(), "read");
	check(std::distance(std::filesystem::directory_iterator(directory), {}) == 1, "nothing is left beside it");
	std::ofstream(file, std::ios::binary) << "else";
	check(!apps::readCampaign(file, kDisc), "another file");
	check(!apps::readCampaign(file, directory / "none", kDisc), "nor an older one, where it is refused");
	const auto below = directory / "new" / "campaign.save";
	check(apps::writeCampaign(directory / "older", some(), kDisc).has_value(), "an older one");
	const auto older = apps::readCampaign(below, directory / "older", kDisc);
	check(older && *older && **older == some(), "is taken where there is no new one");
	check(apps::writeCampaign(below, {}, kDisc).has_value(), "a new one");
	const auto newer = apps::readCampaign(below, directory / "older", kDisc);
	check(newer && *newer && **newer == Campaign{} && std::filesystem::exists(directory / "older"), "and not again");
	check(!apps::writeCampaign(file / "campaign.save", some(), kDisc), "nowhere to write");
	std::filesystem::remove_all(directory);
}

}  // namespace

int main() {
	testBytes();
	testFile();
	return failures == 0 ? 0 : 1;
}
