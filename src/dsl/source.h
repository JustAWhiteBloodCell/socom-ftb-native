#pragma once

#include <filesystem>

#include "dsl/names.h"

// A mission's source as read from files: what `socom_mission check` does before anything is compiled. docs/design/mission-dsl.md, section 5.
namespace socom::dsl {

struct Limits {
	std::uint64_t fileBytes = std::uint64_t{4} << 20;
	std::size_t files = 64;  // the source and what it includes
};

struct Mission {
	std::vector<std::string> files;  // as they were named, the source first; Place::file indexes them
	std::vector<std::string> texts;  // their contents
	std::vector<Form> forms;         // with what is included in the place of include
	Names names;
};

// Reads a source and what it includes, and checks its shape and names. Includes are files below the source's own directory,
// named with / and never through a link. What is wrong is in messages.
[[nodiscard]] Mission read(const std::filesystem::path &file, Messages &messages, const Limits &limits = {});

// The same of a text that names itself so, which may include nothing.
[[nodiscard]] Mission read(std::string name, std::string text, Messages &messages);

// A message as people read it: where, what, and the line with a mark under the place.
[[nodiscard]] std::string describe(const Message &message, const Mission &mission);

}  // namespace socom::dsl
