#pragma once

#include <memory>

#include "formats/characters.h"
#include "formats/level.h"
#include "formats/mesh.h"
#include "formats/mission_reader.h"
#include "formats/program.h"
#include "formats/sound_list.h"
#include "formats/weapon_reader.h"

// The readers of one game's formats, which its profile hands over (docs/design/games.md). A format that is the
// same on every disc known is a plain function and has no reader here.
namespace socom::formats {

struct Readers {
	std::shared_ptr<const MeshReader> mesh;       // not null
	std::shared_ptr<const LevelReader> level;     // not null
	std::shared_ptr<const CommandWords> commands;  // of its scripts; not null
	std::shared_ptr<const MissionReader> mission;  // what is to be done in a mission; not null
	std::shared_ptr<const CharactersReader> characters;  // not null
	std::shared_ptr<const NamedReader> named;            // of named people; not null
	std::shared_ptr<const WeaponsReader> weapons;        // of its WEAP entry; not null
	std::shared_ptr<const SoundListReader> sounds;       // its list of sounds, ZSND; not null
};

}  // namespace socom::formats
