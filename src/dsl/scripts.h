#pragma once

#include "dsl/source.h"
#include "dsl/zanm.h"

// Scripts of a ZANM entry as source, and back. Commands without a spec are written as op lines, IF and WHILE as blocks, and every
// word that the writer works out is left out. docs/design/mission-dsl.md, sections 2 and 3.
namespace socom::dsl {

// Where an entry is: its file below the base, its name and type, and the SHA-256 of its bytes, in hexadecimal.
struct Pin {
	std::string file, entry, type, hash;
};

// The source of an entry's scripts, naming symbols by the names that are known for their hashes, else by the hash.
[[nodiscard]] std::string decompile(const Zanm &zanm, const std::string &game, const std::string &base, const Pin &pin, const std::map<std::uint32_t, std::string> &known = {});

// The entry that a source says, from its base: what the source does not say is the base's. Errors go to messages, and then
// nothing is returned.
[[nodiscard]] std::optional<Zanm> compile(const Mission &mission, const Zanm &base, Messages &messages);

}  // namespace socom::dsl
