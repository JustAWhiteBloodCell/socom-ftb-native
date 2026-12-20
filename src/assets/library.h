#pragma once

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

#include "assets/game.h"
#include "cache/store.h"
#include "convert/model.h"
#include "convert/pose.h"
#include "convert/texture.h"
#include "formats/actions.h"
#include "formats/ai_grid.h"
#include "formats/animset.h"
#include "formats/characters.h"
#include "formats/collision.h"
#include "formats/effects.h"
#include "formats/map_lines.h"
#include "formats/mission.h"
#include "formats/program.h"
#include "formats/script.h"
#include "formats/sound_list.h"
#include "formats/assembly.h"
#include "formats/weapon.h"
#include "formats/zdb.h"

namespace socom::assets {

using disc::Error;
using disc::ErrorCode;

struct Texture {
	convert::Picture picture;
	std::uint8_t blend = 0;  // the game's number for the mode
	bool translucent = false;
	std::array<bool, 2> clamped{};
};

// Something that a character has on them.
struct Carried {
	std::size_t node = 0;      // of the first piece's skeleton
	convert::Matrix place{};   // relative to it
	bool held = false;         // to where the animation has the weapon, which is on that node
};

// A mesh of an asset that is not a level, for posing it again.
struct Piece {
	std::vector<std::byte> object;
	formats::Mesh mesh;
	std::optional<formats::Skeleton> skeleton;
	std::optional<Carried> carried;
	std::size_t offset = 0;  // of its mesh in its entry
};

// One ASST or ISLE entry, or a character with what they wear, ready to draw.

struct Asset {
	convert::Model model;
	std::map<std::uint32_t, Texture> textures;  // by hash, those the model uses
	std::size_t meshes = 0;
	std::string lights;          // the file whose lights were used, if any
	std::size_t placements = 0;  // of a level
	std::size_t objects = 0;     // of a level: shown scene nodes with a mesh
	std::size_t hidden = 0;      // and those that are hidden
	std::map<std::uint32_t, formats::Apart> apart;  // of a level: the nodes that were asked for
	std::size_t missingTextures = 0;
	std::optional<formats::Fog> fog;  // of a level
	std::vector<Piece> pieces;
	std::optional<formats::Universe> universe;  // that lights them
	std::uint32_t weapon = 0;  // that a character holds, by its name
	std::uint32_t kind = 0;    // of a character in the ANMS entry, by name: what it plays
	bool quiet = false;        // with a suppressor
	std::map<std::string, int> refused;  // what could not be read, and how often
};

// Whether the game draws a batch at the end of a frame, after all others and the farthest first.
[[nodiscard]] bool drawnLate(const Asset &asset, const convert::Model::Batch &batch);

// Where the pieces of an asset that are carried are in a pose of its first piece, and no change for the others.
[[nodiscard]] std::vector<convert::Matrix> carriedPlaces(const Asset &asset, const convert::LocalPose &pose);

// The model of an asset that is not a level, with the bones of each of its pieces. Those of one without bones are not used. A
// piece without bones is moved to its place, if it has one.
[[nodiscard]] convert::Model posed(const Asset &asset, std::span<const std::vector<convert::Matrix>> bones, std::span<const convert::Matrix> places = {});

// Where a character's weapons are, by their places among the items: the name of each, 0 for what is not a weapon with a model, and whether it is a
// sidearm. In the hands is the first, or the second, or the one named inHands; the first is then at the back. Sidearms not in the hands are at the side.
enum class Worn : std::uint8_t { Not, Hands, Back, Side };
[[nodiscard]] std::vector<Worn> wornWeapons(std::span<const std::uint32_t> names, std::span<const std::uint8_t> sidearms, bool second, std::uint32_t inHands);

// The vertices of an asset that is not a level, in the order of its model, to be moved by a palette.
[[nodiscard]] std::expected<std::vector<convert::Unposed>, Error> unposed(const Asset &asset);
// The palette for a pose. The same of what posed does, but for what is done on the card.
[[nodiscard]] std::vector<convert::Matrix> palette(const Asset &asset, std::span<const std::vector<convert::Matrix>> bones, std::span<const convert::Matrix> places = {});

struct EntryInfo {
	std::size_t index = 0;  // in its file
	std::string name;
	std::string type;
};

// Loads models and their textures from a disc. Textures go through the cache.
class Library {
public:
	// game: what its game's profile says of where things are and how they are read.
	[[nodiscard]] static std::expected<std::unique_ptr<Library>, Error> open(const std::string &image, cache::Store store, Game game);
	// The same for the files of a disc that is open already. Not null.
	[[nodiscard]] static std::unique_ptr<Library> over(std::unique_ptr<vfs::Tree> tree, cache::Store store, Game game);

	// What it reads.
	[[nodiscard]] vfs::Tree &tree() { return *tree_; }

	// What the player takes into missions from now on, by names, in place of what those give them. None: what they give.
	void setItems(std::vector<std::uint32_t> items) { items_ = std::move(items); }

	// The disc's ZDB files.
	[[nodiscard]] std::vector<std::string> files() const;
	// The ASST and ISLE entries of one.
	[[nodiscard]] std::expected<std::vector<EntryInfo>, Error> entries(const std::string &file);
	// A level as its file lays it out, all meshes of any other entry, or only one mesh, where it is. A texture is looked for in the entry, then in its file, then
	// on the whole disc: the same hash can name different images in different files.
	// atStart: hide what a mission there starts without, as far as its files tell. apart: nodes of a level by their hashes, whose batches are to tell that they are theirs; they are there though they are hidden.
	[[nodiscard]] std::expected<Asset, Error> load(const std::string &file, std::size_t index,
												   std::optional<std::size_t> mesh = std::nullopt, bool atStart = true, const std::set<std::uint32_t> &apart = {});

	// The player of a mission, dressed and armed as they are when it starts. level: the file with its level.
	// second: with the second weapon in the hands.
	// inHands: another of their items that is in the hands, by its name, as a launcher; the first weapon is then at the back.
	[[nodiscard]] std::expected<Asset, Error> player(const std::string &level, bool second = false, std::uint32_t inHands = 0);
	// A weapon or grenade alone, by its name.
	[[nodiscard]] std::expected<Asset, Error> item(const std::string &level, std::uint32_t name);
	// What a weapon fires, by the weapon's name, where it is drawn: of a launcher.
	[[nodiscard]] std::expected<Asset, Error> round(const std::string &level, std::uint32_t weapon);
	// Something that the player of a mission carries, by the text that it is called by, with what they have on it, as pictures of it show it: each alone and where it is.
	struct Pictured {
		Asset asset;
		formats::node::Matrix place{};
	};
	[[nodiscard]] std::expected<std::vector<Pictured>, Error> pictured(const std::string &level, std::uint32_t text);
	// The same with other attachments on a weapon, by their names; or an attachment alone, by its text.
	[[nodiscard]] std::expected<std::vector<Pictured>, Error> pictured(const std::string &level, std::uint32_t text, std::span<const std::uint32_t> on);
	// The same for one of its other characters, by the name of their type.
	[[nodiscard]] std::expected<Asset, Error> person(const std::string &level, std::uint32_t type);
	// One of its characters by their place in its CHAR entry, the player first, with these weapons and attachments in place of theirs (as a loadout has them).
	[[nodiscard]] std::expected<Asset, Error> dressed(const std::string &level, std::size_t place, std::span<const std::uint32_t> items);
	// What gv_Sidekick starts with, in GLOBAL.ZDB's VALV entry: the third character. docs/re/ui-missions.md
	static constexpr std::uint32_t kSidekick = 1;
	// The type of the player's teammate: the one the team screen chose by gv_Sidekick (in FTB2 0 to 2, the second to the
	// fourth character), or the game's mate where its team offers no choice.
	[[nodiscard]] std::expected<std::uint32_t, Error> teammate(const std::string &level, std::uint32_t sidekick = kSidekick);
	// Which of so many characters the teammate is, by gv_Sidekick among `choices` (the team's), or the second without a
	// choice; none if there is no such one.
	[[nodiscard]] static std::optional<std::size_t> mate(std::uint32_t sidekick, std::size_t characters, std::size_t choices = formats::Mission::kChoices);
	// Who is in a mission and what they can take, and what weapons do.
	struct Arms {
		formats::Characters characters;
		formats::Firearms firearms;
	};
	[[nodiscard]] std::expected<Arms, Error> arms(const std::string &level);
	// What of a mission's level can be used.
	[[nodiscard]] std::expected<std::vector<formats::Usable>, Error> usables(const std::string &level);
	// What weapons show when they are used, and what is struck by its number.
	struct Effects {
		formats::WeaponEffects weapons;
		std::vector<std::uint32_t> materials;
	};
	[[nodiscard]] std::expected<Effects, Error> effects(const std::string &level);
	// What a mission sounds like: its banks, and what weapons and floors have.
	struct Sounds {
		std::vector<std::string> banks;
		std::vector<formats::StepSounds> steps;  // by the numbers of materials
		std::map<std::uint32_t, std::uint32_t> reloads;
		std::map<std::uint32_t, formats::Voice> voices;  // by types of character
		std::uint32_t player = 0;                        // theirs
		formats::Music music;
		std::vector<std::uint32_t> ambience;  // loops by the numbers of the polygons they play over
		std::vector<std::string> missing;     // what is not heard, as the game's layout of it is not known
	};
	[[nodiscard]] std::expected<Sounds, Error> sounds(const std::string &level);
	// Only textures. Those that could not be read are counted.
	[[nodiscard]] Asset pictures(std::span<const std::uint32_t> hashes);
	// From now on missions are the dynamic ones, where there are such.
	void setDynamic(bool on) { dynamic_ = on; }
	[[nodiscard]] bool dynamic() const { return dynamic_; }
	// Where the mission's scripts put someone first, if they say. The name is a hash.
	[[nodiscard]] std::expected<std::optional<formats::Placing>, Error> start(const std::string &level, std::uint32_t name = kPlayerName);
	static constexpr std::uint32_t kPlayerName = 0x98197A65;  // of "player"
	// Who can be in a mission, and where.
	struct Population {
		formats::Mission people;
		formats::Regions regions;
	};
	[[nodiscard]] std::expected<Population, Error> mission(const std::string &level);
	// The lines of the tactical map of the mission's level, each map of it as its game lays them out.
	[[nodiscard]] std::expected<std::vector<formats::LineMap>, Error> lineMaps(const std::string &level);
	// What the map page lists of the mission's objectives, where they are in objective_list.rdr (FTB1's, missions-ftb1.md).
	[[nodiscard]] std::expected<std::vector<formats::ObjectiveName>, Error> objectiveNames(const std::string &level);
	// Where in a level people can go.
	[[nodiscard]] std::expected<formats::AiGrid, Error> ways(const std::string &level);
	// What a mission's characters and its level give to how well they are hidden: the level's part, and each character's by its name, the player's first.
	struct Concealment {
		float level = 0;
		std::vector<std::pair<std::uint32_t, float>> characters;
	};
	[[nodiscard]] std::expected<Concealment, Error> concealment(const std::string &level);
	// What runs in a mission: the scripts of its files, and variables with the values they start with.
	struct Scripts {
		formats::Program program;
		std::vector<std::pair<std::uint32_t, std::uint32_t>> variables;
	};
	[[nodiscard]] std::expected<Scripts, Error> scripts(const std::string &level);

	// Where the named nodes of a level are.
	[[nodiscard]] std::expected<std::map<std::uint32_t, std::array<float, 3>>, Error> places(const std::string &file, std::size_t index);

	// The nodes of a level of these that are there.
	// What the files of scenes beside a level bring along, each with how its parts hang together, and of which part each of its pieces is.
	struct Prop {
		Asset asset;
		formats::Assembly thing;
		std::vector<std::size_t> nodes;  // of the thing, for each piece
	};
	[[nodiscard]] std::vector<Prop> props(const std::string &level);
	[[nodiscard]] std::expected<std::map<std::uint32_t, formats::Apart>, Error> apart(const std::string &file, std::size_t index, const std::set<std::uint32_t> &nodes);
	// What is collided with in a level, without what a mission there starts without.
	[[nodiscard]] std::expected<std::vector<formats::CollisionPolygon>, Error> collision(const std::string &file, std::size_t index, const std::set<std::uint32_t> &apart = {});
	// The materials of the disc's MATL entry that whoever moves walks through.
	[[nodiscard]] std::expected<std::set<std::uint32_t>, Error> walkedThrough();

	// The disc's ID, such as UCUS-00000.
	[[nodiscard]] std::expected<std::string, Error> discId();

	// What the BONE entries of the files a mission binds have (formats::boundClipFiles). Entries that cannot be read are left out.
	[[nodiscard]] const formats::Animations &animations();
	// The place of the clip (formats::clipOf), or of the first blend, with a number.
	[[nodiscard]] std::optional<std::size_t> clipOf(std::uint32_t number);
	[[nodiscard]] std::optional<std::size_t> blendOf(std::uint32_t number);
	// What actions play, from the disc's first ANMS entry.
	[[nodiscard]] const std::expected<formats::AnimationSet, Error> &animationSet();

	[[nodiscard]] const cache::Store &store() const { return store_; }

private:
	using Records = std::map<std::uint32_t, std::vector<std::byte>>;  // texture records by hash
	struct Place {
		std::string file;
		std::size_t index = 0;
	};

	Game game_;
	bool dynamic_ = false;
	std::vector<std::uint32_t> items_;

	// What scripts have people say. Without the sounds of the disc there is nothing.
	std::map<std::uint32_t, formats::Line> lines(const formats::Program &program, const std::string &global);
	Library(std::unique_ptr<vfs::Tree> tree, cache::Store store, Game game) : game_(std::move(game)), tree_(std::move(tree)), store_(std::move(store)) {}
	// What the ACTN entries of the same directory hide. One that cannot be read is left out and counted in refused.
	[[nodiscard]] std::set<std::uint32_t> hiddenAtStart(const std::string &file, std::map<std::string, int> &refused);
	// The universe of the same directory, which a level's models are lit by. If it has none, the first on the disc.
	[[nodiscard]] const std::pair<std::string, formats::Universe> *universeFor(const std::string &file);
	[[nodiscard]] std::expected<std::vector<std::byte>, Error> read(const std::string &file, std::size_t index);
	// The entries of a type in a file; with a name, only those of that name.
	[[nodiscard]] std::expected<std::vector<std::vector<std::byte>>, Error> ofType(const std::string &file, std::string_view type, std::string_view name = {});
	// The file of a mission for one player, and those its models are in.
	struct MissionFiles {
		std::string mission, common, global;
	};
	[[nodiscard]] std::expected<MissionFiles, Error> missionFiles(const std::string &level) const;
	[[nodiscard]] std::expected<formats::Characters, Error> characters(const MissionFiles &from);
	[[nodiscard]] std::expected<Asset, Error> dress(const std::string &level, const MissionFiles &files, const formats::Characters &characters, const formats::Characters::Type &type, bool second = false, std::uint32_t inHands = 0);
	// Adds the meshes of a model that one of the files has. Adds nothing if none has it, and says so in refused.
	void addModel(Asset &asset, std::uint32_t hash, std::span<const std::string> from, const std::optional<Carried> &carried);
	void addTextures(Asset &asset, const Records &here, const std::string &file);
	[[nodiscard]] static Records recordsOf(std::span<const std::byte> entry);
	[[nodiscard]] const std::map<std::uint32_t, Place> &discIndex();
	[[nodiscard]] std::optional<std::vector<std::byte>> find(std::uint32_t hash, const Records &here, const std::string &file);

	std::unique_ptr<vfs::Tree> tree_;
	cache::Store store_;
	std::map<std::string, Records> fileRecords_;
	std::optional<std::map<std::uint32_t, Place>> discIndex_;
	std::optional<formats::Animations> animations_;
	std::optional<std::expected<formats::AnimationSet, Error>> animationSet_;
	std::optional<std::vector<std::pair<std::string, formats::Universe>>> universes_;  // with the file of each
};

}  // namespace socom::assets
