#include "ui/code.h"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>

#include "formats/bytes.h"

namespace socom::ui {

namespace {

using formats::Movie;
using formats::ThingKind;

// The public opcodes of SWF 4. Those from 80 on have the operands that docs/re/ui-movies.md gives.
enum Opcode : std::uint8_t {
	kEnd = 0x00, kNextFrame = 0x04, kPreviousFrame = 0x05, kPlay = 0x06, kStop = 0x07, kAdd = 0x0A, kSubtract = 0x0B, kMultiply = 0x0C,
	kDivide = 0x0D, kEquals = 0x0E, kLess = 0x0F, kAnd = 0x10, kOr = 0x11, kNot = 0x12, kSameText = 0x13, kLength = 0x14, kPart = 0x15,
	kPop = 0x17, kWhole = 0x18, kGetVariable = 0x1C, kSetVariable = 0x1D, kSetTarget2 = 0x20, kJoin = 0x21, kGetProperty = 0x22,
	kSetProperty = 0x23, kTrace = 0x26, kCharToAscii = 0x32, kGotoFrame = 0x81, kGetUrl = 0x83, kSetTarget = 0x8B, kGotoLabel = 0x8C,
	kPush = 0x96, kJump = 0x99, kGetUrl2 = 0x9A, kIf = 0x9D, kGotoExpression = 0x9F,
};
enum Property { kX = 0, kY = 1, kScaleX = 2, kScaleY = 3, kCurrentFrame = 4, kTotalFrames = 5, kAlpha = 6, kVisible = 7 };

constexpr std::size_t kMostSteps = 20'000;  // of one code. The disc's are far below
constexpr std::size_t kMostStack = 256;
constexpr std::size_t kLongestText = 8192;
constexpr std::size_t kMostVariables = 4096;
constexpr std::string_view kCommand = "FSCommand:";

std::int16_t s16(std::span<const std::byte> code, std::size_t at) {
	return static_cast<std::int16_t>(std::to_integer<unsigned>(code[at]) | std::to_integer<unsigned>(code[at + 1]) << 8);
}

int propertyNumber(const Value &value) { return static_cast<int>(std::clamp(toNumber(value), -1.0, 100.0)); }

Value truth(bool value) { return value ? 1.0 : 0.0; }

class Machine {
public:
	Machine(CodeContext &context, std::span<const std::byte> code) : c_(context), code_(code), target_(context.path.back()) {}

	void run() {
		for (std::size_t steps = 0; at_ < code_.size(); ++steps) {
			if (steps >= kMostSteps || !step()) {
				if (!ended_) {
					++c_.state.problems;
				}
				return;
			}
		}
	}

private:
	// False at the end, or if it cannot go on.
	bool step() {
		const auto op = std::to_integer<std::uint8_t>(code_[at_++]);
		switch (op) {
		case kEnd: ended_ = true; return false;
		case kPlay:
			if (target_ != nullptr) {
				target_->playing = true;
			}
			return true;
		case kStop:
			if (target_ != nullptr) {
				target_->playing = false;
			}
			return true;
		case kNextFrame: return go(target_ == nullptr ? 0 : target_->frame + 1L);
		case kPreviousFrame: return go(target_ == nullptr ? 0 : target_->frame - 1L);
		case kAdd:
		case kSubtract:
		case kMultiply:
		case kDivide:
		case kEquals:
		case kLess:
		case kAnd:
		case kOr: return binary(op);
		case kNot: return push(truth(!holds(pop())));
		case kSameText: {
			const std::string b = toText(pop()), a = toText(pop());
			return push(truth(a == b));
		}
		case kLength: return push(static_cast<double>(toText(pop()).size()));
		case kPart: {
			const double count = toNumber(pop()), first = toNumber(pop());
			const std::string text = toText(pop());
			// Counts from 1.
			const auto from = static_cast<std::size_t>(std::clamp(first - 1, 0.0, static_cast<double>(text.size())));
			const auto size = static_cast<std::size_t>(std::clamp(count, 0.0, static_cast<double>(text.size())));
			return push(text.substr(from, size));
		}
		case kPop: pop(); return true;
		case kWhole: return push(std::trunc(toNumber(pop())));
		case kGetVariable: return push(get(toText(pop())));
		case kSetVariable: {
			const Value value = pop();
			return set(toText(pop()), value);
		}
		case kSetTarget2: target_ = find(toText(pop())); return true;
		case kJoin: {
			const std::string b = toText(pop());
			return push(toText(pop()) + b);
		}
		case kGetProperty: {
			const int property = propertyNumber(pop());
			return push(propertyOf(find(toText(pop())), property));
		}
		case kSetProperty: {
			const double value = toNumber(pop());
			const int property = propertyNumber(pop());
			setProperty(find(toText(pop())), property, value);
			return true;
		}
		case kTrace: pop(); return true;
		case kCharToAscii: {
			const std::string text = toText(pop());
			return push(text.empty() ? 0.0 : static_cast<double>(static_cast<unsigned char>(text[0])));
		}
		default: return withOperands(op);
		}
	}

	bool withOperands(std::uint8_t op) {
		const std::size_t size = op == kGetUrl						   ? 8
								 : op == kSetTarget || op == kGotoLabel ? 4
								 : op == kPush						   ? 5
								 : op == kGotoFrame || op == kJump || op == kIf ? 2
								 : op == kGetUrl2 || op == kGotoExpression	   ? 1
																			   : 0;
		// An opcode that is not known.
		if (size == 0 || size > code_.size() - at_) {
			return false;
		}
		const std::size_t at = at_;
		at_ += size;
		switch (op) {
		case kGotoFrame: return go(static_cast<std::uint16_t>(s16(code_, at)));
		case kGetUrl: {
			const auto what = string(formats::le32(code_, at)), argument = string(formats::le32(code_, at + 4));
			return what && argument && call(*what, *argument);
		}
		case kSetTarget: {
			const auto name = string(formats::le32(code_, at));
			if (!name) {
				return false;
			}
			target_ = find(*name);
			return true;
		}
		case kGotoLabel: {
			const auto name = string(formats::le32(code_, at));
			return name && goLabel(*name);
		}
		case kPush: {
			const std::uint32_t value = formats::le32(code_, at + 1);
			if (code_[at] == std::byte{1}) {
				const double number = static_cast<double>(std::bit_cast<float>(value));
				return std::isfinite(number) && push(number);
			}
			if (code_[at] != std::byte{0}) {
				return false;
			}
			if (value >> 16 != 0) {
				return pushText(value >> 16);
			}
			const auto text = string(value);
			return text && push(std::string(*text));
		}
		case kJump: return jump(s16(code_, at));
		case kIf: return !holds(pop()) || jump(s16(code_, at));
		case kGetUrl2: {
			const std::string argument = toText(pop()), what = toText(pop());
			return call(what, argument);
		}
		default: {  // kGotoExpression
			const Value where = pop();
			const bool play = (code_[at] & std::byte{1}) != std::byte{0};
			if (const auto *text = std::get_if<std::string>(&where); text != nullptr && !isNumber(*text)) {
				goLabel(*text);
			} else {
				// Counts from 1.
				go(static_cast<long>(std::clamp(toNumber(where) - 1, -1.0, 65536.0)));
			}
			if (target_ != nullptr) {
				target_->playing = play;
			}
			return true;
		}
		}
	}

	bool binary(std::uint8_t op) {
		const Value second = pop(), first = pop();
		// A word is no number, but nothing is 0.
		const auto letters = [](const Value &value) { return isWord(value) && !std::get<std::string>(value).empty(); };
		if (op == kEquals && (letters(first) || letters(second))) {
			return push(truth(toText(first) == toText(second)));
		}
		const double b = toNumber(second), a = toNumber(first);
		double out = 0;
		switch (op) {
		case kAdd: out = a + b; break;
		case kSubtract: out = a - b; break;
		case kMultiply: out = a * b; break;
		case kDivide: out = b == 0 ? 0 : a / b; break;
		case kEquals: out = a == b ? 1 : 0; break;
		case kLess: out = a < b ? 1 : 0; break;
		case kAnd: out = holds(first) && holds(second) ? 1 : 0; break;
		default: out = holds(first) || holds(second) ? 1 : 0; break;
		}
		return push(std::isfinite(out) ? out : 0.0);
	}

	// A text that is no number, also one without letters.
	static bool isWord(const Value &value) {
		const auto *text = std::get_if<std::string>(&value);
		return text != nullptr && !isNumber(*text);
	}

	// A word holds if there is one. docs/re/ui-movies.md
	static bool holds(const Value &value) {
		return isWord(value) ? !std::get<std::string>(value).empty() : toNumber(value) != 0;
	}

	static bool isNumber(std::string_view text) {
		double value = 0;
		const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
		return error == std::errc{} && end == text.data() + text.size();
	}

	bool push(Value value) {
		const auto *text = std::get_if<std::string>(&value);
		if (stack_.size() >= kMostStack || (text != nullptr && text->size() > kLongestText)) {
			return false;
		}
		stack_.push_back(std::move(value));
		return true;
	}

	// Nothing, if there is nothing.
	Value pop() {
		if (stack_.empty()) {
			return std::string{};
		}
		Value value = std::move(stack_.back());
		stack_.pop_back();
		return value;
	}

	bool pushText(std::uint32_t number) {
		if (number > c_.movie.hashes.size()) {
			return false;
		}
		const auto found = c_.texts == nullptr ? std::nullopt : c_.texts->find(c_.movie.hashes[number - 1]);
		return push(std::string(found.value_or(std::string_view{})));
	}

	std::optional<std::string_view> string(std::uint32_t offset) const {
		if (offset >= c_.movie.strings.size()) {
			return std::nullopt;
		}
		return c_.movie.string(static_cast<std::uint16_t>(offset));
	}

	bool jump(std::int16_t distance) {
		const auto to = static_cast<std::ptrdiff_t>(at_) + distance;
		if (to < 0 || to > static_cast<std::ptrdiff_t>(code_.size())) {
			return false;
		}
		at_ = static_cast<std::size_t>(to);
		return true;
	}

	bool call(std::string_view what, std::string_view argument) {
		if (what.starts_with(kCommand)) {
			what.remove_prefix(kCommand.size());
		}
		c_.host.call(what, argument);
		return true;
	}

	Value get(const std::string &name) {
		const std::string_view plain = plainName(name);
		if (auto given = c_.host.get(plain)) {
			return std::move(*given);
		}
		const auto found = c_.state.variables.find(plain);
		return found == c_.state.variables.end() ? Value{std::string{}} : found->second;
	}

	bool set(const std::string &name, const Value &value) {
		const std::string_view plain = plainName(name);
		if (c_.host.set(plain, value)) {
			return true;
		}
		const auto found = c_.state.variables.find(plain);
		if (found != c_.state.variables.end()) {
			found->second = value;
			return true;
		}
		if (c_.state.variables.size() >= kMostVariables) {
			return false;
		}
		c_.state.variables.emplace(plain, value);
		return true;
	}

	bool isRoot(const Instance *instance) const { return instance == c_.path.front(); }

	// Nothing if there is no such frame, as it is with the disc's own movies: they count on it.
	bool go(long frame) {
		if (target_ == nullptr) {
			return true;
		}
		const std::uint16_t frames = timelineOf(c_.movie, *target_, isRoot(target_)).frames;
		if (frame >= 0 && frame < frames) {
			target_->next = static_cast<std::uint16_t>(frame);
			target_->sent = true;
			target_->playing = false;
		}
		return true;
	}

	bool goLabel(std::string_view name) {
		if (target_ == nullptr) {
			return true;
		}
		for (const formats::FrameCode &code : timelineOf(c_.movie, *target_, isRoot(target_)).code) {
			if (code.label && c_.movie.string(*code.label) == name) {
				return go(code.frame);
			}
		}
		// A label that is not there leads to the frame it is at, whose code runs again: a menu waits so for a popup's answer.
		return go(target_->frame);
	}

	// The timeline a name leads to: names of clips with slashes between, from here or, after a slash, from the root.
	Instance *find(std::string_view name) const {
		std::vector<Instance *> path = c_.path;
		if (name.starts_with("_level0")) {
			name.remove_prefix(7);
			path.resize(1);
		}
		if (name.starts_with('/')) {
			path.resize(1);
		}
		while (!name.empty()) {
			const std::size_t end = std::min(name.find('/'), name.size());
			const std::string_view part = name.substr(0, end);
			name.remove_prefix(std::min(end + 1, name.size()));
			if (part.empty()) {
				continue;
			}
			if (part == "..") {
				if (path.size() > 1) {
					path.pop_back();
				}
				continue;
			}
			Instance *child = childOf(*path.back(), path.size() == 1, part);
			if (child == nullptr) {
				return nullptr;
			}
			path.push_back(child);
		}
		return path.back();
	}

	Instance *childOf(Instance &parent, bool root, std::string_view name) const {
		const formats::Timeline &timeline = timelineOf(c_.movie, parent, root);
		for (Instance &child : parent.children) {
			for (const formats::MovieKey &key : timeline.layers[child.layer].keys) {
				// The last key at or before the frame with this thing names it.
				if (key.frame <= parent.frame && key.thing == child.thing && key.name && c_.movie.string(*key.name) == name) {
					return &child;
				}
			}
		}
		return nullptr;
	}

	Value propertyOf(const Instance *instance, int property) {
		if (instance == nullptr) {
			return std::string{};
		}
		if (property == kCurrentFrame) {
			return instance->frame + 1.0;
		}
		if (property == kTotalFrames) {
			return static_cast<double>(timelineOf(c_.movie, *instance, isRoot(instance)).frames);
		}
		if (property == kAlpha) {
			return instance->alpha.value_or(100);
		}
		if (property == kVisible) {
			return truth(instance->visible);
		}
		const auto &set = property == kX ? instance->x : property == kY ? instance->y : property == kScaleX ? instance->scaleX : instance->scaleY;
		if (set && property <= kScaleY) {
			return *set;
		}
		// Nothing on the disc asks for these: where a key put it.
		++c_.state.problems;
		return std::string{};
	}

	void setProperty(Instance *instance, int property, double value) {
		if (instance == nullptr) {
			return;
		}
		if (property == kVisible) {
			instance->visible = value != 0;
		} else if (property == kAlpha) {
			instance->alpha = std::clamp(value, 0.0, 100.0);
		} else if (property == kX) {
			instance->x = value;
		} else if (property == kY) {
			instance->y = value;
		} else if (property == kScaleX) {
			instance->scaleX = value;
		} else if (property == kScaleY) {
			instance->scaleY = value;
		} else {
			++c_.state.problems;
		}
	}

	CodeContext &c_;
	std::span<const std::byte> code_;
	Instance *target_;  // what gotos and the like are for. None if a name led nowhere
	std::size_t at_ = 0;
	std::vector<Value> stack_;
	bool ended_ = false;
};

}  // namespace

void run(CodeContext &context, std::span<const std::byte> code) { Machine(context, code).run(); }

const formats::Timeline &timelineOf(const Movie &movie, const Instance &instance, bool root) {
	if (root) {
		return movie.main;
	}
	const auto [kind, index] = movie.dictionary[instance.thing];
	return kind == ThingKind::Clip ? movie.clips[index] : movie.buttons[index].states;
}

std::string_view plainName(std::string_view name) {
	for (const std::string_view prefix : {"_level0:", "/:"}) {
		if (name.starts_with(prefix)) {
			return name.substr(prefix.size());
		}
	}
	return name;
}

double toNumber(const Value &value) {
	if (const auto *number = std::get_if<double>(&value)) {
		return *number;
	}
	std::string_view text = std::get<std::string>(value);
	while (!text.empty() && text.front() == ' ') {
		text.remove_prefix(1);
	}
	if (text.starts_with('+')) {
		text.remove_prefix(1);
	}
	double number = 0;
	const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
	return error == std::errc{} && std::isfinite(number) ? number : 0;
}

std::string toText(const Value &value) {
	if (const auto *text = std::get_if<std::string>(&value)) {
		return *text;
	}
	const double number = std::get<double>(value);
	std::array<char, 64> out{};
	const bool whole = std::trunc(number) == number && std::abs(number) < 1e15;
	const auto [end, error] = whole ? std::to_chars(out.data(), out.data() + out.size(), static_cast<long long>(number))
									: std::to_chars(out.data(), out.data() + out.size(), number, std::chars_format::general, 15);
	return {out.data(), end};
}

}  // namespace socom::ui
