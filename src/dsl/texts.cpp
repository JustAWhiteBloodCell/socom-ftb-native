#include "dsl/texts.h"

namespace socom::dsl {

std::map<std::uint32_t, std::string> textsOf(const Mission &mission, Messages &messages) {
	std::map<std::uint32_t, std::string> out;
	for (const Form &form : mission.forms) {
		const auto &items = form.items;
		if (items.empty() || !items[0].is("text")) {
			continue;
		}
		if (items.size() != 3 || items[2].kind != Item::Kind::Text || (items[1].kind != Item::Kind::Word && items[1].kind != Item::Kind::Hash)) {
			messages.error(form.place, "text KEY \"...\": a key, by its name or its hash, and the text in quotes");
			continue;
		}
		if (items[2].text.contains('\0')) {
			messages.error(items[2].place, "a text without a zero byte");
			continue;
		}
		std::uint32_t hash = static_cast<std::uint32_t>(items[1].number);
		if (items[1].kind == Item::Kind::Word) {
			const auto found = mission.names.byText.find(items[1].text);
			if (found == mission.names.byText.end()) {
				continue;  // told by the check of names
			}
			hash = found->second.hash;
		}
		if (!out.emplace(hash, items[2].text).second) {
			messages.error(items[1].place, "a text of this key came before");
		}
	}
	return out;
}

bool ofAnEntry(const Mission &mission) {
	for (const Form &form : mission.forms) {
		const auto &items = form.items;
		if (!items.empty() && !items[0].is("socom") && !items[0].is("game") && !items[0].is("base") && !items[0].is("pin") && !items[0].is("names") && !items[0].is("text")) {
			return true;
		}
	}
	return false;
}

}  // namespace socom::dsl
