#include "dsl/syntax.h"

#include <optional>

namespace socom::dsl {

namespace {

class Parser {
public:
	Parser(const std::vector<Token> &tokens, Messages &messages) : tokens_(tokens), messages_(messages) {}

	std::vector<Form> run() {
		auto out = forms(false);
		while (peek().kind != Token::Kind::End) {
			messages_.error(peek().place, "a } that closes nothing");
			++at_;
			auto more = forms(false);
			out.insert(out.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
		}
		return out;
	}

private:
	const Token &peek() const { return tokens_[at_]; }
	bool symbol(std::string_view text) const { return peek().kind == Token::Kind::Symbol && peek().text == text; }

	// Forms up to the end, or up to a } in a block, which is not taken.
	std::vector<Form> forms(bool inBlock) {
		std::vector<Form> out;
		while (true) {
			while (peek().kind == Token::Kind::Line) {
				++at_;
			}
			if (peek().kind == Token::Kind::End || (symbol("}") && (inBlock || depth_ == 0))) {
				return out;
			}
			Form form{{}, peek().place};
			while (peek().kind != Token::Kind::Line && peek().kind != Token::Kind::End && !symbol("}")) {
				if (auto one = item()) {
					const bool block = one->kind == Item::Kind::Block;
					form.items.push_back(std::move(*one));
					// After a block only what follows on its line belongs to the form.
					if (block && peek().kind == Token::Kind::Line) {
						break;
					}
				} else {
					skipLine();
					break;
				}
			}
			if (!form.items.empty()) {
				out.push_back(std::move(form));
			}
		}
	}

	void skipLine() {
		while (peek().kind != Token::Kind::Line && peek().kind != Token::Kind::End) {
			++at_;
		}
	}

	std::optional<Item> item() {
		const Token &token = peek();
		Item out;
		out.place = token.place;
		out.text = token.text;
		out.number = token.number;
		switch (token.kind) {
		case Token::Kind::Word: out.kind = Item::Kind::Word; break;
		case Token::Kind::Number: out.kind = Item::Kind::Number; break;
		case Token::Kind::Hash: out.kind = Item::Kind::Hash; break;
		case Token::Kind::Record: out.kind = Item::Kind::Record; break;
		case Token::Kind::Text: out.kind = Item::Kind::Text; break;
		case Token::Kind::Symbol:
			if (token.text == "[" || token.text == "(" || token.text == "{") {
				return nested();
			}
			if (token.text == "]" || token.text == ")") {
				messages_.error(token.place, "a " + token.text + " that closes nothing");
				++at_;
				return std::nullopt;
			}
			out.kind = Item::Kind::Symbol;
			break;
		case Token::Kind::Line:
		case Token::Kind::End: return std::nullopt;
		}
		++at_;
		return out;
	}

	std::optional<Item> nested() {
		const Token &open = peek();
		Item out;
		out.place = open.place;
		out.text = open.text;
		if (++depth_ > kMostNesting) {
			messages_.error(open.place, "nested more than " + std::to_string(kMostNesting) + " deep");
			--depth_;
			return std::nullopt;
		}
		++at_;
		if (open.text == "{") {
			out.kind = Item::Kind::Block;
			out.forms = forms(true);
			if (!symbol("}")) {
				messages_.error(open.place, "a { that is not closed");
				--depth_;
				return std::nullopt;
			}
			++at_;
			--depth_;
			return out;
		}
		out.kind = open.text == "[" ? Item::Kind::List : Item::Kind::Tuple;
		const std::string close = open.text == "[" ? "]" : ")";
		std::vector<Item> element;
		while (true) {
			// Inside brackets lines do not end anything.
			while (peek().kind == Token::Kind::Line) {
				++at_;
			}
			if (symbol(close) || symbol(",")) {
				const bool done = symbol(close);
				if (!element.empty() || !done || !out.elements.empty()) {
					if (element.empty()) {
						messages_.error(peek().place, "nothing between commas");
					}
					out.elements.push_back(std::move(element));
					element.clear();
				}
				++at_;
				if (done) {
					--depth_;
					return out;
				}
				continue;
			}
			if (peek().kind == Token::Kind::End || symbol("}")) {
				messages_.error(open.place, "a " + open.text + " that is not closed");
				--depth_;
				return std::nullopt;
			}
			if (auto one = item()) {
				element.push_back(std::move(*one));
			} else {
				--depth_;
				return std::nullopt;
			}
		}
	}

	const std::vector<Token> &tokens_;
	Messages &messages_;
	std::size_t at_ = 0, depth_ = 0;
};

}  // namespace

std::vector<Form> parse(const std::vector<Token> &tokens, Messages &messages) {
	if (tokens.empty() || tokens.back().kind != Token::Kind::End) {
		messages.error({}, "tokens that do not end");
		return {};
	}
	return Parser(tokens, messages).run();
}

}  // namespace socom::dsl
