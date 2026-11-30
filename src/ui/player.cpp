#include "ui/player.h"

#include <algorithm>
#include <bit>
#include <cmath>

#include "ui/code.h"

namespace socom::ui {

namespace {

using formats::Movie;
using formats::MovieKey;
using formats::ThingKind;
using formats::Timeline;

constexpr std::size_t kMostInstances = 20'000;
constexpr std::size_t kDeepest = 64;
constexpr std::uint32_t kMagic = 0x49554F53;  // "SOUI"
constexpr std::uint32_t kVersion = 1;
constexpr std::size_t kLongestText = 8192;
constexpr std::size_t kMostVariables = 4096;

const MovieKey *keyAt(const formats::MovieLayer &layer, std::uint16_t frame) {
	const auto after = std::ranges::upper_bound(layer.keys, frame, {}, &MovieKey::frame);
	return after == layer.keys.begin() ? nullptr : &*std::prev(after);
}

class Stepper {
public:
	Stepper(const Movie &movie, const formats::Texts *texts, PlayerState &state, Host &host)
		: movie_(movie), texts_(texts), state_(state), host_(host) {}

	void act(std::uint32_t pressed) {
		std::vector<Instance *> path;
		handle(state_.root, pressed, path);
		runEntered(state_.root, path);
	}

private:
	// path leads to the instance, without it.
	void handle(Instance &instance, std::uint32_t pressed, std::vector<Instance *> &path) {
		path.push_back(&instance);
		for (Instance &child : instance.children) {
			const auto [kind, index] = movie_.dictionary[child.thing];
			if (kind == ThingKind::Button) {
				for (const formats::ButtonHandler &handler : movie_.buttons[index].handlers) {
					if ((handler.condition & pressed) != 0) {
						CodeContext context{movie_, texts_, state_, host_, path};
						run(context, handler.code);
					}
				}
			}
			handle(child, pressed, path);
		}
		path.pop_back();
	}

public:
	static void goOn(const Movie &movie, PlayerState &state) {
		if (state.started) {
			advance(movie, state.root, true);
		} else {
			state.started = true;
			state.root = {};
		}
		std::size_t count = 0;
		place(movie, state, state.root, true, 0, count);
	}

private:
	// Goes where it was sent, or on if it plays. A single frame that plays is not new again.
	static void advance(const Movie &movie, Instance &instance, bool root) {
		const std::uint16_t frames = timelineOf(movie, instance, root).frames;
		instance.entered = false;
		const bool button = !root && movie.dictionary[instance.thing].kind == ThingKind::Button;
		if (instance.sent) {
			instance.frame = instance.next;
			instance.entered = true;
		} else if (instance.playing && frames > 1 && !button) {
			instance.frame = static_cast<std::uint16_t>((instance.frame + 1) % frames);
			instance.entered = true;
		}
		instance.sent = false;
		for (Instance &child : instance.children) {
			advance(movie, child, false);
		}
	}

	// Makes the clips that the frame has, and drops those that it has not. One that is still the same thing stays as it is.
	static void place(const Movie &movie, PlayerState &state, Instance &instance, bool root, std::size_t depth, std::size_t &count) {
		const Timeline &one = timelineOf(movie, instance, root);
		std::vector<Instance> now;
		for (std::size_t layer = 0; layer < one.layers.size() && depth < kDeepest; ++layer) {
			const MovieKey *key = keyAt(one.layers[layer], instance.frame);
			if (key == nullptr) {
				continue;
			}
			const ThingKind kind = movie.dictionary[key->thing].kind;
			if (kind != ThingKind::Clip && kind != ThingKind::Button) {
				continue;
			}
			if (++count > kMostInstances) {
				++state.problems;
				break;
			}
			const auto old = std::ranges::lower_bound(instance.children, layer, {}, &Instance::layer);
			if (old != instance.children.end() && old->layer == layer && old->thing == key->thing) {
				now.push_back(std::move(*old));
			} else {
				Instance made;
				made.layer = static_cast<std::uint16_t>(layer);
				made.thing = key->thing;
				now.push_back(std::move(made));
			}
		}
		instance.children = std::move(now);
		for (Instance &child : instance.children) {
			place(movie, state, child, false, depth + 1, count);
		}
	}

	// Parents first. Nothing is made or dropped meanwhile, so the places of instances stay.
	void runEntered(Instance &instance, std::vector<Instance *> &path) {
		path.push_back(&instance);
		if (instance.entered) {
			for (const formats::FrameCode &code : timelineOf(movie_, instance, path.size() == 1).code) {
				if (code.frame == instance.frame) {
					for (const auto &one : code.codes) {
						CodeContext context{movie_, texts_, state_, host_, path};
						run(context, one);
					}
				}
			}
		}
		for (Instance &child : instance.children) {
			runEntered(child, path);
		}
		path.pop_back();
	}

	const Movie &movie_;
	const formats::Texts *texts_;
	PlayerState &state_;
	Host &host_;
};

class Writer {
public:
	void number(std::uint64_t value, std::size_t size) {
		for (std::size_t i = 0; i < size; ++i) {
			bytes.push_back(static_cast<std::byte>(value >> (8 * i)));
		}
	}
	void text(std::string_view value) {
		number(value.size(), 4);
		for (const char c : value) {
			bytes.push_back(static_cast<std::byte>(c));
		}
	}
	void real(double value) { number(std::bit_cast<std::uint64_t>(value), 8); }
	void instance(const Instance &one) {
		for (const std::uint16_t value : {one.layer, one.thing, one.frame, one.next}) {
			number(value, 2);
		}
		for (const bool value : {one.playing, one.sent, one.entered, one.visible}) {
			number(value ? 1 : 0, 1);
		}
		for (const auto *value : {&one.x, &one.y, &one.scaleX, &one.scaleY, &one.alpha}) {
			number(value->has_value() ? 1 : 0, 1);
			real(value->value_or(0));
		}
		number(one.children.size(), 4);
		for (const Instance &child : one.children) {
			instance(child);
		}
	}
	std::vector<std::byte> bytes;
};

class Reader {
public:
	Reader(std::span<const std::byte> bytes, const Movie &movie) : bytes_(bytes), movie_(movie) {}
	std::uint64_t number(std::size_t size) {
		if (size > bytes_.size() - at_) {
			good = false;
			return 0;
		}
		std::uint64_t value = 0;
		for (std::size_t i = 0; i < size; ++i) {
			value |= std::to_integer<std::uint64_t>(bytes_[at_++]) << (8 * i);
		}
		return value;
	}
	bool flag() {
		const std::uint64_t value = number(1);
		good = good && value <= 1;
		return value == 1;
	}
	double real() {
		const auto value = std::bit_cast<double>(number(8));
		good = good && std::isfinite(value);
		return value;
	}
	std::string text() {
		const std::uint64_t size = number(4);
		if (size > kLongestText || size > bytes_.size() - at_) {
			good = false;
			return {};
		}
		std::string out;
		for (std::uint64_t i = 0; i < size; ++i) {
			out.push_back(static_cast<char>(number(1)));
		}
		return out;
	}
	// Only what the movie could have come to: the things its frame has.
	Instance instance(const Timeline *parent, std::uint16_t parentFrame, std::size_t depth) {
		Instance one;
		one.layer = static_cast<std::uint16_t>(number(2));
		one.thing = static_cast<std::uint16_t>(number(2));
		one.frame = static_cast<std::uint16_t>(number(2));
		one.next = static_cast<std::uint16_t>(number(2));
		one.playing = flag();
		one.sent = flag();
		one.entered = flag();
		one.visible = flag();
		for (auto *value : {&one.x, &one.y, &one.scaleX, &one.scaleY, &one.alpha}) {
			const bool has = flag();
			const double is = real();
			if (has) {
				*value = is;
			}
		}
		good = good && (!one.alpha || (*one.alpha >= 0 && *one.alpha <= 100)) && depth <= kDeepest && ++count_ <= kMostInstances + 1;
		const std::uint64_t children = number(4);
		if (parent != nullptr && good) {
			const MovieKey *key = one.layer < parent->layers.size() ? keyAt(parent->layers[one.layer], parentFrame) : nullptr;
			const ThingKind kind = key != nullptr ? movie_.dictionary[key->thing].kind : ThingKind::None;
			good = key != nullptr && key->thing == one.thing && (kind == ThingKind::Clip || kind == ThingKind::Button);
		}
		if (!good) {
			return one;
		}
		const Timeline &timeline = timelineOf(movie_, one, parent == nullptr);
		good = one.frame < std::max<std::uint16_t>(timeline.frames, 1) && one.next < std::max<std::uint16_t>(timeline.frames, 1) &&
			   children <= timeline.layers.size();
		for (std::uint64_t i = 0; good && i < children; ++i) {
			one.children.push_back(instance(&timeline, one.frame, depth + 1));
			good = good && (i == 0 || one.children[i].layer > one.children[i - 1].layer);
		}
		return one;
	}
	bool atEnd() const { return at_ == bytes_.size(); }
	bool good = true;

private:
	std::span<const std::byte> bytes_;
	const Movie &movie_;
	std::size_t at_ = 0;
	std::size_t count_ = 0;
};

}  // namespace

void Player::advance(PlayerState &state) const { Stepper::goOn(movie_, state); }

void Player::act(PlayerState &state, std::uint32_t pressed, Host &host) const { Stepper(movie_, texts_, state, host).act(pressed); }

std::vector<std::byte> Player::save(const PlayerState &state) const {
	Writer out;
	out.number(kMagic, 4);
	out.number(kVersion, 4);
	out.number(movie_.hash, 4);
	out.number(state.started ? 1 : 0, 1);
	out.number(state.problems, 4);
	out.instance(state.root);
	out.number(state.variables.size(), 4);
	for (const auto &[name, value] : state.variables) {
		out.text(name);
		const auto *number = std::get_if<double>(&value);
		out.number(number != nullptr ? 1 : 0, 1);
		if (number != nullptr) {
			out.real(*number);
		} else {
			out.text(std::get<std::string>(value));
		}
	}
	return std::move(out.bytes);
}

std::expected<PlayerState, std::string> Player::load(std::span<const std::byte> bytes) const {
	Reader in(bytes, movie_);
	if (in.number(4) != kMagic) {
		return std::unexpected("not a saved movie");
	}
	if (const std::uint64_t version = in.number(4); version != kVersion) {
		return std::unexpected("saved by version " + std::to_string(version) + ", this is " + std::to_string(kVersion));
	}
	if (in.number(4) != movie_.hash) {
		return std::unexpected("of another movie");
	}
	PlayerState state;
	state.started = in.flag();
	state.problems = static_cast<std::uint32_t>(in.number(4));
	state.root = in.instance(nullptr, 0, 0);
	const std::uint64_t variables = in.number(4);
	in.good = in.good && variables <= kMostVariables;
	for (std::uint64_t i = 0; in.good && i < variables; ++i) {
		std::string name = in.text();
		Value value = in.flag() ? Value{in.real()} : Value{in.text()};
		// As a map has them, so that the same state has the same bytes.
		in.good = in.good && (state.variables.empty() || state.variables.rbegin()->first < name);
		state.variables.insert_or_assign(std::move(name), std::move(value));
	}
	if (!in.good || !in.atEnd()) {
		return std::unexpected("damaged");
	}
	return state;
}

}  // namespace socom::ui
