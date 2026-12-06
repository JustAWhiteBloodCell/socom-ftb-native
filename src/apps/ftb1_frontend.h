#pragma once

#include "frontend.h"

namespace socom::apps {

// Fireteam Bravo 1's: scenes of meshes whose scripts show and hide their objects (docs/re/ftb1.md, the front end).
// So far it draws the title of the single player scene, as a picture.
class Ftb1Frontend final : public Frontend {
public:
	[[nodiscard]] int run(const MenuOptions &options, overrides::Opened opened) const override;
};

// The camera of the scenes of menus, measured in the game: 21 units back from the scene's origin, looking down its -z.
[[nodiscard]] render::Matrix ftb1MenuCamera();

}  // namespace socom::apps
