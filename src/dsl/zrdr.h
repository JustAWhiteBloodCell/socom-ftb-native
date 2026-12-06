#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "dsl/scripts.h"
#include "formats/zrdr.h"

// A ZRDR entry (settings and definitions as a tree) as parts that can be written anew, and as source. The layout is
// docs/re/gameplay-zrdr.md; the order the writer keeps is what tools/re/check_dsl_zrdr.py finds on the disc.
namespace socom::dsl {

// The tree is read in formats; the language writes it anew and as source.
using formats::readZrdr;
using formats::Zrdr;
using formats::ZrdrNode;

[[nodiscard]] std::vector<std::byte> writeZrdr(const Zrdr &zrdr);

// The tree as source: a line for each node, a text in quotes, a whole number, a number with a point, or { } for a list; strings
// that no node names are `comment "..."` where they come in the order of the strings, which is that of their first use.
[[nodiscard]] std::string decompileZrdr(const Zrdr &zrdr, const std::string &game, const std::string &base, const Pin &pin);
[[nodiscard]] std::optional<Zrdr> compileZrdr(const Mission &mission, Messages &messages);

}  // namespace socom::dsl
