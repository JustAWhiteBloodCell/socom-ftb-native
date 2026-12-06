#pragma once

#include <array>
#include <map>
#include <optional>
#include <set>
#include <string_view>

#include "formats/parts.h"

namespace socom::formats {

// docs/re/levels.md
struct Placement {
	std::array<float, 16> matrix{};  // rows of four; the last row is the position
	std::size_t mesh = 0;            // offset in the entry, one of the part's
	std::array<std::uint8_t, 4> color{};  // RGBA; multiplies the vertex colors
	std::uint32_t below = 0;              // which of the nodes that were asked for it is, or is below, by its hash; 0 is none
	bool cut = false;                     // of its pixels those with an alpha of 196 and less are not drawn; else those with 0
};

struct Step {
	bool placed = false;    // of placements, else of meshes
	std::size_t index = 0;
	bool operator==(const Step &) const = default;
};

// Where something is, and its axes.
struct Frame {
	std::array<float, 3> at{}, x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1};
	bool operator==(const Frame &) const = default;
};

// A node that is shown, hidden or moved by itself.
struct Apart {
	std::uint32_t above = 0;  // the nearest of them that it is below, by its hash; 0 is none
	bool shown = false;       // at first
	Frame frame{}, parent{};      // and that of what is right above it
	bool alone = true;        // of its name
	bool operator==(const Apart &) const = default;
};

// What a level draws. A game whose levels have no regions (Fireteam Bravo 1, docs/re/levels.md) leaves regions, meshes,
// placements and order empty and far 0: it draws its early objects and objects, which are its nodes' meshes.
struct Level {
	std::size_t part = 0;             // index of the part that has the world
	std::size_t regions = 0;
	std::vector<std::size_t> meshes;  // offsets of those drawn where they are
	std::vector<Placement> placements;
	// The two, as the game draws them: regions in order, and in each the tree of its cells. Meshes come where a cell is
	// entered, placements where it is left. The first region is the sky.
	std::vector<Step> order;
	std::size_t far = 0;                // so many steps are of regions drawn before all others, and before early objects
	std::vector<Placement> earlyObjects;  // of nodes that the world lists for it, and what is below them
	std::vector<Placement> objects;       // the other meshes of scene nodes that are shown, with their parents' matrices
	std::map<std::uint32_t, std::array<float, 3>> places;  // of nodes by their hash, shown or not; of several the first
	std::map<std::uint32_t, Apart> apart;  // those that were asked for and are there; of several of a name the first
	std::size_t hidden = 0;          // nodes with a mesh that are not. The game shows and hides nodes as it runs.
};

// Finds the world in an entry and reads what it draws. Nothing if no part has one, as in every ASST entry.
// parts must be the result of parsing entry. Nodes with one of the hashes in hide are hidden, like those that the
// file hides. Objects tell which of the nodes in apart they belong to; those are there though they are hidden, if nothing else above them is.
[[nodiscard]] std::expected<std::optional<Level>, Error> parseLevel(std::span<const std::byte> entry, const std::vector<Part> &parts,
																	 const std::set<std::uint32_t> &hide = {}, const std::set<std::uint32_t> &apart = {});

// What every layout of levels gives; a game's profile picks the layout (docs/design/games.md). Keeps nothing.
class LevelReader {
public:
	virtual ~LevelReader() = default;
	// As parseLevel says. Bytes that are not of this layout are an error that names it.
	[[nodiscard]] virtual std::expected<std::optional<Level>, Error> read(std::span<const std::byte> entry, const std::vector<Part> &parts,
																		  const std::set<std::uint32_t> &hide, const std::set<std::uint32_t> &apart) const = 0;
	// Such as "level-regions", for messages and cache keys.
	[[nodiscard]] virtual std::string_view layout() const = 0;
};

// The same for a world of nodes alone, with no regions, as Fireteam Bravo 1's levels are (docs/re/levels.md): its regions,
// meshes, placements and order are empty, and what it draws is its nodes' meshes. Its nodes have no color: objects are white.
[[nodiscard]] std::expected<std::optional<Level>, Error> parseLevelNodes(std::span<const std::byte> entry, const std::vector<Part> &parts,
																		  const std::set<std::uint32_t> &hide = {}, const std::set<std::uint32_t> &apart = {});

// Where a part's world is: the only child of its last second-table object, if it has the part's hash.
[[nodiscard]] std::optional<std::size_t> findWorld(std::span<const std::byte> entry, const Part &part);

}  // namespace socom::formats
