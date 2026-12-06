#include "overrides/parsed.h"

#include <algorithm>
#include <array>
#include <functional>

#include "formats/actions.h"
#include "formats/ai_grid.h"
#include "formats/animation.h"
#include "formats/animset.h"
#include "formats/characters.h"
#include "formats/effects.h"
#include "formats/hud_scene.h"
#include "formats/map_lines.h"
#include "formats/mission.h"
#include "formats/mission_list.h"
#include "formats/movie.h"
#include "formats/parts.h"
#include "formats/program.h"
#include "formats/sound_list.h"
#include "formats/texts.h"
#include "formats/universe.h"
#include "formats/weapon.h"

namespace socom::overrides {

namespace {

using Bytes = std::span<const std::byte>;
using Check = std::function<std::expected<void, std::string>(Bytes)>;

// One reader: what it says, or nothing.
template <auto Parse>
std::expected<void, std::string> by(Bytes data) {
	const auto read = Parse(data);
	if (!read) {
		return std::unexpected(read.error().message);
	}
	return {};
}

// The readers of each type, as the engine has them; a type that several read is given to all. Parts of ASST and ISLE are read
// only as far as their wrapper, as what is inside needs the rest of the level.
struct Readers {
	std::string_view type;
	std::vector<Check> checks;
};

const std::vector<Readers> &readers() {
	static const std::vector<Readers> kAll{
		{"ACTN", {by<formats::parseUsables>}},
		{"AIMi", {by<formats::parseAiGrid>}},
		{"AIMm", {by<formats::parseRegions>, by<formats::parseLineMaps>}},
		{"ANMS", {by<formats::parseAnimationSet>}},
		{"ASST", {by<formats::parseParts>}},
		{"BANK", {by<formats::parseBankNames>, by<formats::parseMusic>}},
		{"BONE", {by<formats::parseAnimations>}},
		{"CHAR", {by<formats::parseCharacters>, by<formats::parseVoices>}},
		{"FSHl", {by<formats::parseMovies>}},
		{"ISLE", {by<formats::parseParts>}},
		{"LOCZ", {by<formats::Texts::parse>}},
		{"MATL", {by<formats::parseStepSounds>}},
		{"MINl", {by<formats::parseMissionList>}},
		{"MSNd", {by<formats::parseMission>, by<formats::parseObjectiveTexts>}},
		{"MSNv", {by<formats::parseNamed>, by<formats::parseCallsigns>}},
		{"UNIV", {by<formats::parseUniverse>}},
		{"VALV", {by<formats::parseVariables>}},
		{"WEAP", {by<formats::parseWeapons>, by<formats::parseFirearms>, by<formats::parseFtb2WeaponEffects>, by<formats::parseReloadSounds>}},
		{"ZANM", {by<formats::parseProgram>}},
		{"ZSND", {by<formats::parseSoundList>}},
	};
	return kAll;
}

}  // namespace

bool parsable(std::string_view type) { return std::ranges::contains(readers(), type, &Readers::type); }

std::expected<void, std::string> parse(std::string_view type, std::span<const std::byte> data) {
	const auto found = std::ranges::find(readers(), type, &Readers::type);
	if (found == readers().end()) {
		return {};
	}
	for (const Check &check : found->checks) {
		if (auto done = check(data); !done) {
			return done;
		}
	}
	return {};
}

}  // namespace socom::overrides
