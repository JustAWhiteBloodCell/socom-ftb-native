#include "formats/soft_keyboard.h"

#include <string_view>

namespace socom::formats {

namespace {

disc::Error corrupt(const std::string &what) { return {disc::ErrorCode::Corrupt, "UIParams.rdr: " + what}; }

const std::string *textOf(const Zrdr &tree, const ZrdrNode &node) {
	return node.kind() == ZrdrNode::Kind::String && node.string < tree.strings.size() ? &tree.strings[node.string] : nullptr;
}

// The value after a key in a list of keys and their values, or none.
const ZrdrNode *valueOf(const Zrdr &tree, const ZrdrNode &list, std::string_view key) {
	for (std::size_t i = 0; i + 1 < list.children.size(); i += 2) {
		const std::string *name = textOf(tree, list.children[i]);
		if (name != nullptr && *name == key && list.children[i + 1].kind() == ZrdrNode::Kind::List) {
			return &list.children[i + 1];
		}
	}
	return nullptr;
}

// A value of one text.
const std::string *oneText(const Zrdr &tree, const ZrdrNode *value) {
	return value != nullptr && value->children.size() == 1 ? textOf(tree, value->children.front()) : nullptr;
}

std::expected<SoftKeyboard, disc::Error> keyboardOf(const Zrdr &tree, const ZrdrNode &list) {
	SoftKeyboard out;
	const std::string *name = oneText(tree, valueOf(tree, list, "Name"));
	if (name == nullptr || name->empty()) {
		return std::unexpected(corrupt("a keyboard without a name"));
	}
	out.name = *name;
	const ZrdrNode *grid = valueOf(tree, list, "Grid");
	if (grid == nullptr || grid->children.empty()) {
		return std::unexpected(corrupt(out.name + ": no grid"));
	}
	for (const ZrdrNode &row : grid->children) {
		if (row.kind() != ZrdrNode::Kind::List || row.children.empty() || row.children.size() != grid->children.front().children.size()) {
			return std::unexpected(corrupt(out.name + ": rows of its grid that are not all as long"));
		}
		std::vector<std::string> cells;
		for (const ZrdrNode &cell : row.children) {
			if (const std::string *key = textOf(tree, cell); key != nullptr && !key->empty()) {
				cells.push_back(*key);
			} else if (cell.kind() == ZrdrNode::Kind::Integer) {
				cells.push_back(std::to_string(cell.value));
			} else {
				return std::unexpected(corrupt(out.name + ": a cell that names no key"));
			}
		}
		out.grid.push_back(std::move(cells));
	}
	if (const ZrdrNode *targets = valueOf(tree, list, "SwitchTargets")) {
		const std::string *target = oneText(tree, targets);
		if (target == nullptr) {
			return std::unexpected(corrupt(out.name + ": SwitchTargets that is not one name"));
		}
		out.switchTo = *target;
	}
	return out;
}

}  // namespace

std::expected<std::vector<SoftKeyboard>, disc::Error> softKeyboards(const Zrdr &params) {
	// The keys are in the top list, or in its one list, as UIParams.rdr has them.
	const ZrdrNode &keys = params.top.children.size() == 1 && params.top.children.front().kind() == ZrdrNode::Kind::List ? params.top.children.front() : params.top;
	const ZrdrNode *all = valueOf(params, keys, "SoftKeyboards");
	if (all == nullptr) {
		return std::unexpected(corrupt("no SoftKeyboards"));
	}
	std::vector<SoftKeyboard> out;
	for (const ZrdrNode &list : all->children) {
		if (list.kind() != ZrdrNode::Kind::List) {
			return std::unexpected(corrupt("a keyboard that is not a list"));
		}
		auto keyboard = keyboardOf(params, list);
		if (!keyboard) {
			return std::unexpected(keyboard.error());
		}
		out.push_back(std::move(*keyboard));
	}
	return out;
}

}  // namespace socom::formats
