#include "cache/cache_key.h"

namespace socom::cache {

namespace {

void appendField(std::string &out, std::string_view field) {
	out += std::to_string(field.size());
	out += ':';
	out += field;
}

}  // namespace

std::string CacheKey::canonical() const {
	std::string out;
	appendField(out, sourceHash);
	appendField(out, converter.name);
	appendField(out, std::to_string(converter.version));
	appendField(out, options);
	return out;
}

}  // namespace socom::cache
