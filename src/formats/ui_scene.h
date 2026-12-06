#pragma once

#include <cstdint>
#include <expected>
#include <span>
#include <string_view>
#include <vector>

#include "disc/disc.h"

// The UI__ entry of one of Fireteam Bravo 1's scenes of menus (docs/re/ftb1.md, the front end).
namespace socom::formats {

// The scripts that opening a dialog runs, by their names' hashes, in order: the slots of the dialog's own list, which is named by
// the dialog's name (dlgMenu.rdr). A dialog that is not there, or a list that does not fit, is an error.
[[nodiscard]] std::expected<std::vector<std::uint32_t>, disc::Error> dialogScripts(std::span<const std::byte> entry, std::string_view dialog);

}  // namespace socom::formats
