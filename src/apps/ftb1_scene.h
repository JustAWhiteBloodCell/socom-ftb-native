#pragma once

#include <cstdint>
#include <map>
#include <utility>
#include <span>

#include "formats/level.h"
#include "formats/program.h"
#include "script/runner.h"

// What Fireteam Bravo 1's front end runs: the scripts of a scene of menus, which show and hide its objects (docs/re/ftb1.md, the front end).
namespace socom::apps {

class Ftb1Scene {
public:
	// objects: the scene's nodes that its scripts name, as the library found them, with whether each is shown at first. variables: what they
	// start with, by their names' hashes. The program must outlive it.
	Ftb1Scene(const formats::Program &program, std::map<std::uint32_t, formats::Apart> objects, std::span<const std::pair<std::uint32_t, std::uint32_t>> variables = {});

	// Opens a dialog: starts the scripts that it names, as formats::dialogScripts gives them. False if one is not in the program.
	bool open(std::span<const std::uint32_t> scripts);
	// A step of 1/60 s of its scripts.
	void step();
	// Whether a node is drawn: it and those of the objects above it are shown. 0, below none of them, is.
	[[nodiscard]] bool shown(std::uint32_t object) const;

	// What its scripts asked for that is not done here yet: commands by their shared number, and of 44 the hash of the request,
	// with how often each was asked.
	struct Asked {
		std::map<std::uint16_t, std::uint32_t> commands;
		std::map<std::uint32_t, std::uint32_t> requests;
		std::uint32_t objects = 0;  // shown or hidden that are not in the scene
	};
	[[nodiscard]] const Asked &asked() const { return asked_; }
	[[nodiscard]] const script::State &scripts() const { return state_; }

private:
	class Machine;
	const formats::Program &program_;
	std::map<std::uint32_t, formats::Apart> objects_;
	script::State state_;
	Asked asked_;
};

}  // namespace socom::apps
