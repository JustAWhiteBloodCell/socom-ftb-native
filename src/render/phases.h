#pragma once

#include <chrono>
#include <cstdio>
#include <string_view>
#include <vector>

namespace socom::render {

// How long the parts of a picture take, for who measures. Nobody else makes one.
class Phases {
public:
	// What comes before this is in none of the phases.
	void skip() { last_ = Clock::now(); }
	// What was done since the last lap is called that. The name has to last.
	void lap(std::string_view name) {
		const auto now = Clock::now();
		const double ms = std::chrono::duration<double, std::milli>(now - last_).count();
		last_ = now;
		for (Phase &one : all_) {
			if (one.name == name) {
				one.sum += ms;
				return;
			}
		}
		all_.push_back({name, ms});
	}
	void count() { ++pictures_; }
	void clear() {
		all_.clear();
		pictures_ = 0;
		skip();
	}

	struct Phase {
		std::string_view name;
		double sum = 0;  // milliseconds, of all pictures
	};
	[[nodiscard]] const std::vector<Phase> &all() const { return all_; }
	[[nodiscard]] std::size_t pictures() const { return pictures_; }

	// Milliseconds for each picture, on one line.
	void print() const {
		double whole = 0;
		const double each = pictures_ > 0 ? static_cast<double>(pictures_) : 1;
		for (const Phase &one : all_) {
			std::printf("%.*s %.3f, ", static_cast<int>(one.name.size()), one.name.data(), one.sum / each);
			whole += one.sum / each;
		}
		std::printf("all %.3f ms a picture, of %zu\n", whole, pictures_);
	}

private:
	using Clock = std::chrono::steady_clock;
	Clock::time_point last_ = Clock::now();
	std::vector<Phase> all_;
	std::size_t pictures_ = 0;
};

// Where there may be none.
inline void lap(Phases *phases, std::string_view name) {
	if (phases != nullptr) {
		phases->lap(name);
	}
}

}  // namespace socom::render
