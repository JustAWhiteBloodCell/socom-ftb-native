#include "dsl/names.h"

#include <algorithm>

#include "formats/names.h"

namespace socom::dsl {

namespace {

// The language's own words.
constexpr std::string_view kKeywords[]{
	"_", "action", "active", "after", "again", "align", "along", "ambient", "and", "animate", "animation", "anyhow", "area", "areas", "around", "as",
	"ask", "at", "base", "begin", "bits", "blur", "bonus", "bottom", "box", "break", "by", "bytes", "call", "called", "capture", "card", "carries",
	"cells", "chance", "character", "civilian", "collect", "color", "colors", "comment", "concealment", "copy", "demolish", "destroy", "doable",
	"earns", "effect", "eliminate", "else", "elseif", "end", "event", "every", "facing", "fade", "false", "far", "fire", "first", "flags", "fog", "follow",
	"follows", "for", "forever", "form", "from", "game", "gear", "go", "ground", "group", "groups", "has", "head", "height", "hide", "hold", "if", "in",
	"in_region", "include", "items", "kill", "kind", "level", "light", "like", "lineup", "list", "loop", "main", "map", "mark", "marker", "message",
	"mission", "mode", "model", "mounts", "move", "name", "names", "near", "needs", "nobody", "node", "not", "note", "object", "objective",
	"objectives", "of", "on", "one", "op", "or", "out", "own", "param", "particles", "photograph", "pick", "pin", "place", "player", "plus", "points",
	"primary", "put", "rank", "raw", "reach", "record", "region", "regions", "relative", "release", "rest", "restrain", "room", "rotate", "say",
	"script", "secondary", "section", "sees", "self", "sequence", "set", "settings", "short", "show", "size", "sizes", "socom", "sound", "speed",
	"stance", "start", "starts", "state", "stop", "strings", "symbols", "tag", "tail", "task", "tasks", "team", "teammate", "text", "textures", "then", "this",
	"timer", "times", "title", "to", "top", "toward", "tracks", "tree", "turn", "type", "until", "unusual", "up", "value", "variable", "wait", "way",
	"wears", "while", "with", "words", "worth", "x", "zeros",
};

// Forms whose words say where a source comes from, and are no names.
constexpr std::string_view kAboutTheBase[]{"base", "game", "pin", "socom"};

// Words after which the next word is a name being declared, and of what.
constexpr std::string_view kDeclaring[]{"area", "group", "kind", "lineup", "object", "objective", "region", "script", "task", "text", "variable"};

// Words that are no name: what a true name may not be, as the game has them for nothing.
constexpr std::string_view kForNothing[]{"", "test"};

class Checker {
public:
	explicit Checker(Messages &messages) : messages_(messages) {}

	Names run(const std::vector<Form> &forms) {
		declare(forms, 0);
		use(forms);
		return std::move(names_);
	}

private:
	void add(Name name) {
		if (keyword(name.text)) {
			messages_.error(name.place, "'" + name.text + "' is a word of the language, and no name");
			return;
		}
		if (!name.label && std::ranges::contains(kForNothing, name.text)) {
			messages_.error(name.place, "'" + name.text + "' stands for nothing in the game: pick another name");
			return;
		}
		if (const auto found = names_.byText.find(name.text); found != names_.byText.end()) {
			// The names block says which hash a name has; a declaration says what it is.
			if (found->second.declared == "names" && name.declared != "names") {
				found->second.declared = name.declared;
				return;
			}
			messages_.error(name.place, "'" + name.text + "' is named twice; first at line " + std::to_string(found->second.place.line));
			return;
		}
		for (const auto &[text, other] : names_.byText) {
			if (other.hash == name.hash) {
				if (!name.label && !other.label) {
					messages_.error(name.place, "'" + name.text + "' has the same hash as '" + text + "' (line " + std::to_string(other.place.line) + "): pick another name");
				} else if (name.label != other.label) {
					messages_.error(name.place, "'" + name.text + "' is a label for the hash of the true name '" + (name.label ? text : name.text) + "': use that name");
				} else {
					messages_.error(name.place, "two labels for one hash: '" + name.text + "' and '" + text + "'");
				}
				return;
			}
		}
		names_.byText.emplace(name.text, std::move(name));
	}

	// names { a, b, c = #7A3F1C22 }
	void namesBlock(const Item &block) {
		for (const Form &form : block.forms) {
			const auto &items = form.items;
			for (std::size_t i = 0; i < items.size(); ++i) {
				const Item &word = items[i];
				if (word.kind != Item::Kind::Word) {
					messages_.error(word.place, "a name, or a label = #hash, separated by commas");
					break;
				}
				Name name{word.text, formats::nameHash(word.text), false, "names", word.place};
				if (i + 2 < items.size() && items[i + 1].is("=")) {
					if (items[i + 2].kind != Item::Kind::Hash) {
						messages_.error(items[i + 2].place, "after = a label has its hash, as #7A3F1C22");
						break;
					}
					name.hash = static_cast<std::uint32_t>(items[i + 2].number);
					name.label = true;
					i += 2;
				} else if (i + 1 < items.size() && items[i + 1].is("=")) {
					messages_.error(items[i + 1].place, "after = a label has its hash, as #7A3F1C22");
					break;
				}
				add(std::move(name));
				if (i + 1 < items.size()) {
					if (!items[i + 1].is(",")) {
						messages_.error(items[i + 1].place, "names are separated by commas");
						break;
					}
					++i;
				}
			}
		}
	}

	void declare(const std::vector<Form> &forms, std::size_t depth) {
		for (const Form &form : forms) {
			const auto &items = form.items;
			if (depth == 0 && items.size() == 2 && items[0].is("names") && items[1].kind == Item::Kind::Block) {
				namesBlock(items[1]);
				continue;
			}
			if (items.size() >= 2 && items[0].kind == Item::Kind::Word && std::ranges::contains(kDeclaring, items[0].text)) {
				// script @3, a record of the base; variable #7A3F1C22, a hash without a name; variable x again, one that came
				// before; objective { ... } or objective like @2 { ... }, a record of a mission without a name: none of them declares a name.
				if ((items[0].is("script") && items[1].kind == Item::Kind::Record) || items[1].kind == Item::Kind::Hash || (items.size() > 2 && items[2].is("again")) ||
					(items.size() == 2 && items[1].kind == Item::Kind::Block) || items[1].is("like")) {
				} else if (items[1].kind != Item::Kind::Word) {
					messages_.error(items[1].place, "'" + items[0].text + "' is followed by the name that it declares");
				} else {
					add({items[1].text, formats::nameHash(items[1].text), false, items[0].text, items[1].place});
				}
			} else if (depth > 0 && items.size() >= 2 && items[0].kind == Item::Kind::Word && !keyword(items[0].text) && items.back().kind == Item::Kind::Block) {
				// A sequence of a script: its name, then what starts it, then its block.
				add({items[0].text, formats::nameHash(items[0].text), false, "sequence", items[0].place});
			}
			for (const Item &item : items) {
				if (item.kind == Item::Kind::Block) {
					declare(item.forms, depth + 1);
				}
			}
		}
	}

	void use(const std::vector<Form> &forms) {
		for (const Form &form : forms) {
			if ((form.items.size() == 2 && form.items[0].is("names")) || (!form.items.empty() && form.items[0].kind == Item::Kind::Word && std::ranges::contains(kAboutTheBase, form.items[0].text))) {
				continue;
			}
			for (const Item &item : form.items) {
				use(item);
			}
		}
	}

	void use(const Item &item) {
		switch (item.kind) {
		case Item::Kind::Word:
			if (!keyword(item.text) && !names_.byText.contains(item.text)) {
				unknown(item);
			}
			break;
		case Item::Kind::List:
		case Item::Kind::Tuple:
			for (const auto &element : item.elements) {
				for (const Item &one : element) {
					use(one);
				}
			}
			break;
		case Item::Kind::Block: use(item.forms); break;
		default: break;
		}
	}

	void unknown(const Item &item) {
		std::string text = "unknown name '" + item.text + "'";
		const Name *best = nullptr;
		std::size_t closest = 3;
		for (const auto &[name, one] : names_.byText) {
			if (const std::size_t d = distance(name, item.text, 2); d < closest) {
				closest = d;
				best = &one;
			}
		}
		if (best != nullptr) {
			text += ": did you mean '" + best->text + "' (line " + std::to_string(best->place.line) + ")?";
		}
		messages_.error(item.place, text);
	}

	Messages &messages_;
	Names names_;
};

}  // namespace

bool keyword(std::string_view word) { return std::ranges::contains(kKeywords, word); }

std::size_t distance(std::string_view a, std::string_view b, std::size_t limit) {
	if ((a.size() > b.size() ? a.size() - b.size() : b.size() - a.size()) > limit) {
		return limit + 1;
	}
	std::vector<std::size_t> row(b.size() + 1);
	for (std::size_t j = 0; j <= b.size(); ++j) {
		row[j] = j;
	}
	for (std::size_t i = 1; i <= a.size(); ++i) {
		std::size_t diagonal = row[0], least = ++row[0];
		for (std::size_t j = 1; j <= b.size(); ++j) {
			const std::size_t above = row[j];
			row[j] = std::min({row[j] + 1, row[j - 1] + 1, diagonal + (a[i - 1] == b[j - 1] ? 0 : 1)});
			diagonal = above;
			least = std::min(least, row[j]);
		}
		if (least > limit) {
			return limit + 1;
		}
	}
	return std::min(row[b.size()], limit + 1);
}

Names checkNames(const std::vector<Form> &forms, Messages &messages) { return Checker(messages).run(forms); }

}  // namespace socom::dsl
