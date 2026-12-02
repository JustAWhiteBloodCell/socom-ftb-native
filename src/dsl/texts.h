#pragma once

#include <cstdint>
#include <map>
#include <string>

#include "dsl/source.h"

// Texts that a source says: `text KEY "..."`, put by the CRC-32 of the key into the table of texts (LOCZ) through the overrides.
// docs/design/mission-dsl.md, sections 2 and 3.
namespace socom::dsl {

// By the key's hash. Errors go to messages.
[[nodiscard]] std::map<std::uint32_t, std::string> textsOf(const Mission &mission, Messages &messages);

// Whether a source says anything but where it comes from, its names and texts: then it is of an entry, and has a pin.
[[nodiscard]] bool ofAnEntry(const Mission &mission);

}  // namespace socom::dsl
