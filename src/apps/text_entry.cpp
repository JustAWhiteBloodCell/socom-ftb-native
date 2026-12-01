#include "text_entry.h"

#include <algorithm>
#include <array>
#include <charconv>

namespace socom::apps {

namespace {

// What is on a key: as it is, with shift, and the same of the other alphabet.
struct Key {
	std::string_view name, plain, shifted, other, otherShifted;
};
constexpr std::array<Key, 48> kKeys{{
	{"Accent", "`", "~", "`", "~"},		 {"1", "1", "!", "1", "1"},				{"2", "2", "@", "2", "2"},			 {"3", "3", "#", "3", "3"},
	{"4", "4", "°", "4", "4"},			 {"5", "5", "%", "5", "5"},				{"6", "6", "^", "6", "6"},			 {"7", "7", "&", "7", "7"},
	{"8", "8", "*", "8", "8"},			 {"9", "9", "(", "9", "9"},				{"0", "0", ")", "0", "0"},			 {"Minus", "-", "_", "€", "€"},
	{"Q", "q", "Q", "ä", "Ä"},			 {"W", "w", "W", "à", "À"},				{"E", "e", "E", "á", "Á"},			 {"R", "r", "R", "â", "Â"},
	{"T", "t", "T", "ã", "Ã"},			 {"Y", "y", "Y", "å", "Å"},				{"U", "u", "U", "æ", "Æ"},			 {"I", "i", "I", "ë", "Ë"},
	{"O", "o", "O", "è", "È"},			 {"P", "p", "P", "é", "É"},				{"Equals", "=", "+", "¡", "¡"},		 {"OpenSqrBracket", "[", "[", "[", "["},
	{"CloseSqrBracket", "]", "]", "]", "]"}, {"A", "a", "A", "ï", "Ï"},			{"S", "s", "S", "ì", "Ì"},			 {"D", "d", "D", "í", "Í"},
	{"F", "f", "F", "î", "Î"},			 {"G", "g", "G", "ñ", "Ñ"},				{"H", "h", "H", "ö", "Ö"},			 {"J", "j", "J", "ò", "Ò"},
	{"K", "k", "K", "ó", "Ó"},			 {"L", "l", "L", "ô", "Ô"},				{"Semicolon", ";", ";", "õ", "Õ"},	 {"Apostrophe", "'", "'", "ø", "Ø"},
	{"Z", "z", "Z", "š", "Š"},			 {"X", "x", "X", "ü", "Ü"},				{"C", "c", "C", "ù", "Ù"},			 {"V", "v", "V", "ú", "Ú"},
	{"B", "b", "B", "û", "Û"},			 {"N", "n", "N", "ÿ", "Ÿ"},				{"M", "m", "M", "ç", "Ç"},			 {"Comma", ",", "<", "ß", "ß"},
	{"Period", ".", ">", "¿", "¿"},		 {"ForwardSlash", "/", "?", "«", "«"},	{"BackSlash", "\\", "|", "ê", "Ê"}, {"Space", " ", " ", " ", " "},
}};
// Those that do something, and the hashes of what is on them.
constexpr std::uint32_t kEurope = 0x0BFB82C2, kBack = 0x2CECEE18;  // of the key that goes to the other alphabet, and back
constexpr std::array<std::pair<std::string_view, std::uint32_t>, 9> kOthers{{{"BackSpace", 0x3AC5D241}, {"Team", 0x11397B9D}, {"CapsLock", 0x157FBC74}, {"Enter", 0xF760A310}, {"LShift", 0x4C4DFF23}, {"RShift", 0x4C4DFF23}, {"Space", 0x6D1F9F8B}, {"Exit", 0xB5DC58FD}, {"Switch", kEurope}}};

bool begins(char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; }

std::optional<std::string_view> part(std::string_view asked, std::string_view name) {
	const std::size_t at = asked.find(std::string(name) + "(");
	if (at == std::string_view::npos || (at > 0 && asked[at - 1] != ' ')) {
		return std::nullopt;
	}
	const std::string_view rest = asked.substr(at + name.size() + 1);
	const std::size_t end = rest.find(')');
	return end == std::string_view::npos ? std::nullopt : std::optional(rest.substr(0, end));
}

std::optional<std::size_t> number(std::optional<std::string_view> text) {
	constexpr std::size_t kMost = 255;
	std::size_t out = 0;
	if (!text || std::from_chars(text->data(), text->data() + text->size(), out).ec != std::errc{} || out == 0 || out > kMost) {
		return std::nullopt;
	}
	return out;
}

}  // namespace

std::optional<TextEntry> TextEntry::parse(std::string_view asked) {
	const auto variable = part(asked, "UIVAR");
	if (!variable || variable->empty()) {
		return std::nullopt;
	}
	TextEntry out;
	out.variable_ = *variable;
	out.title_ = part(asked, "TITLE").value_or("");
	out.mostLetters_ = number(part(asked, "MAXCHAR")).value_or(out.mostLetters_);
	out.mostBytes_ = number(part(asked, "MAXBYTES")).value_or(out.mostBytes_);
	out.forced_ = asked.contains("FORCETEXT");
	return out;
}

void TextEntry::set(std::string_view text) {
	std::size_t letters = 0, end = 0;
	for (std::size_t i = 0; i < text.size();) {
		std::size_t next = i + 1;
		while (next < text.size() && !begins(text[next])) {
			++next;
		}
		if (++letters > mostLetters_ || next > mostBytes_) {
			break;
		}
		end = i = next;
	}
	text_ = text.substr(0, end);
}

void TextEntry::press(std::string_view key) {
	if (key == "LShift" || key == "RShift") {
		shift_ = !shift_;
	} else if (key == "CapsLock") {
		caps_ = !caps_;
	} else if (key == "Switch") {
		europe_ = !europe_;
	} else if (key == "BackSpace") {
		back();
	} else if (const auto found = std::ranges::find(kKeys, key, &Key::name); found != kKeys.end()) {
		const bool up = shift_ != caps_;
		set(text_ + std::string(europe_ ? up ? found->otherShifted : found->other : up ? found->shifted : found->plain));
		shift_ = false;
	}
}

void TextEntry::back() {
	while (!text_.empty() && !begins(text_.back())) {
		text_.pop_back();
	}
	if (!text_.empty()) {
		text_.pop_back();
	}
}

std::optional<TextEntry::Label> TextEntry::label(std::string_view key) const {
	if (key == "Switch" && europe_) {
		return Label{{}, kBack};
	}
	if (const auto other = std::ranges::find(kOthers, key, &std::pair<std::string_view, std::uint32_t>::first); other != kOthers.end()) {
		return Label{{}, other->second};
	}
	const auto found = std::ranges::find(kKeys, key, &Key::name);
	if (found == kKeys.end()) {
		return std::nullopt;
	}
	const bool up = shift_ != caps_;
	return Label{std::string(europe_ ? up ? found->otherShifted : found->other : up ? found->shifted : found->plain), 0};
}

}  // namespace socom::apps
