#include "dsl/lexer.h"

#include <algorithm>
#include <array>

namespace socom::dsl {

void Messages::error(Place place, std::string text) {
	if (++errors_ <= kMostErrors) {
		all_.push_back({Message::Kind::Error, place, std::move(text)});
	}
}

void Messages::warning(Place place, std::string text) { all_.push_back({Message::Kind::Warning, place, std::move(text)}); }

void Messages::note(Place place, std::string text) { all_.push_back({Message::Kind::Note, place, std::move(text)}); }

namespace {

bool letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool digit(char c) { return c >= '0' && c <= '9'; }
int hex(char c) { return digit(c) ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

class Lexer {
public:
	Lexer(std::string_view source, std::uint32_t file, Messages &messages) : source_(source), file_(file), messages_(messages) {}

	std::vector<Token> run() {
		std::vector<Token> out;
		while (true) {
			skip(out);
			Token token;
			token.place = here();
			if (at_ >= source_.size()) {
				if (!out.empty() && out.back().kind != Token::Kind::Line) {
					out.push_back({Token::Kind::Line, {}, 0, here()});
				}
				out.push_back(token);
				return out;
			}
			const char c = source_[at_];
			if (letter(c)) {
				token.kind = Token::Kind::Word;
				// A dot inside a word belongs to it, as in the names of files: SP.ZDB
				token.text = take([](char x) { return letter(x) || digit(x); });
				while (at_ + 1 < source_.size() && source_[at_] == '.' && (letter(source_[at_ + 1]) || digit(source_[at_ + 1]))) {
					++at_;
					++column_;
					token.text += '.' + take([](char x) { return letter(x) || digit(x); });
				}
			} else if (digit(c) || (c == '-' && at_ + 1 < source_.size() && digit(source_[at_ + 1]) && numberMayFollow(out) && !joined(out))) {
				token.kind = Token::Kind::Number;
				token.text = std::string(1, c);
				++at_;
				++column_;
				token.text += take([](char x) { return letter(x) || digit(x) || x == '.'; });
				// 2s..5s: a range is two numbers.
				if (const auto dots = token.text.find(".."); dots != std::string::npos) {
					at_ -= token.text.size() - dots;
					column_ -= static_cast<std::uint32_t>(token.text.size() - dots);
					token.text.resize(dots);
				}
			} else if (c == '#') {
				hash(token);
			} else if (c == '@') {
				++at_;
				++column_;
				token.kind = Token::Kind::Record;
				const std::string number = take(digit);
				if (number.empty() || number.size() > 9) {
					messages_.error(token.place, "@ is followed by the number of a record of the base");
				}
				for (const char d : number.substr(0, 9)) {
					token.number = token.number * 10 + static_cast<std::uint64_t>(d - '0');
				}
				token.text = "@" + number;
			} else if (c == '"') {
				text(token);
			} else {
				symbol(token);
			}
			out.push_back(std::move(token));
		}
	}

private:
	// A minus against the word before it, with no space, is no sign: it joins them, as the disc's name UCUS-98645 is written.
	bool joined(const std::vector<Token> &before) const {
		return !before.empty() && before.back().kind == Token::Kind::Word && at_ > 0 && source_[at_ - 1] != ' ' && source_[at_ - 1] != '\t';
	}

	// A minus is a sign where a value is expected: after a word or a symbol other than a closing one, and not after a number. The language
	// has no minus between values (value -1).
	static bool numberMayFollow(const std::vector<Token> &before) {
		if (before.empty()) {
			return true;
		}
		const Token &last = before.back();
		return last.kind == Token::Kind::Line || last.kind == Token::Kind::Word || (last.kind == Token::Kind::Symbol && last.text != ")" && last.text != "]");
	}

	Place here() const { return {file_, line_, column_}; }

	template <typename Wanted>
	std::string take(Wanted wanted) {
		const std::size_t from = at_;
		while (at_ < source_.size() && wanted(source_[at_])) {
			++at_;
			++column_;
		}
		return std::string(source_.substr(from, at_ - from));
	}

	// Spaces and comments; a line end once after anything else.
	void skip(std::vector<Token> &out) {
		while (at_ < source_.size()) {
			const char c = source_[at_];
			if (c == '\n') {
				if (!out.empty() && out.back().kind != Token::Kind::Line) {
					out.push_back({Token::Kind::Line, {}, 0, here()});
				}
				++line_;
				column_ = 1;
				++at_;
			} else if (c == ' ' || c == '\t' || c == '\r') {
				++at_;
				++column_;
			} else if (c == '#' && (at_ + 1 == source_.size() || source_[at_ + 1] == ' ' || source_[at_ + 1] == '\t' || source_[at_ + 1] == '\n' || source_[at_ + 1] == '\r')) {
				while (at_ < source_.size() && source_[at_] != '\n') {
					++at_;
				}
			} else {
				return;
			}
		}
	}

	void hash(Token &token) {
		++at_;
		++column_;
		token.kind = Token::Kind::Hash;
		const std::string digits = take([](char x) { return letter(x) || digit(x); });
		token.text = "#" + digits;
		if (digits.size() != 8 || std::ranges::any_of(digits, [](char x) { return hex(x) < 0; })) {
			messages_.error(token.place, "# is a hash of eight hexadecimal digits, or a comment when a space follows it");
			return;
		}
		for (const char d : digits) {
			token.number = token.number * 16 + static_cast<std::uint64_t>(hex(d));
		}
	}

	void text(Token &token) {
		token.kind = Token::Kind::Text;
		++at_;
		++column_;
		while (true) {
			if (at_ >= source_.size() || source_[at_] == '\n') {
				messages_.error(token.place, "a text that does not end on its line");
				return;
			}
			const char c = source_[at_++];
			++column_;
			if (c == '"') {
				return;
			}
			if (c == '\\') {
				const char next = at_ < source_.size() ? source_[at_] : '\0';
				if (next != '"' && next != '\\' && next != 'n') {
					messages_.error(here(), "in a text, \\ is followed by \", \\ or n");
					continue;
				}
				++at_;
				++column_;
				token.text += next == 'n' ? '\n' : next;
				continue;
			}
			if (static_cast<unsigned char>(c) < 0x20) {
				messages_.error(here(), "a control character in a text");
				continue;
			}
			token.text += c;
		}
	}

	void symbol(Token &token) {
		static constexpr std::array<std::string_view, 10> kTwo{"+=", "-=", "<=", ">=", "==", "!=", "..", "*=", "/=", "|="};
		static constexpr std::string_view kOne = "{}[](),:=<>-+*/";
		token.kind = Token::Kind::Symbol;
		const std::string_view rest = source_.substr(at_);
		for (const std::string_view two : kTwo) {
			if (rest.starts_with(two)) {
				token.text = std::string(two);
				at_ += 2;
				column_ += 2;
				return;
			}
		}
		if (kOne.contains(rest.front())) {
			token.text = std::string(1, rest.front());
		} else {
			messages_.error(token.place, "a character that the language does not have");
			token.text = "?";
		}
		++at_;
		++column_;
	}

	std::string_view source_;
	std::uint32_t file_;
	Messages &messages_;
	std::size_t at_ = 0;
	std::uint32_t line_ = 1, column_ = 1;
};

}  // namespace

std::vector<Token> lex(std::string_view source, std::uint32_t file, Messages &messages) { return Lexer(source, file, messages).run(); }

}  // namespace socom::dsl
