// Code of movies made in a test.
#pragma once

#include <bit>
#include <cstdint>
#include <string>

namespace built {

// Code, with the movie's strings as it goes.
class Code {
public:
	explicit Code(std::string &strings) : strings_(strings) {}
	Code &push(const std::string &text) { return op(0x96).raw("\0", 1).number(string(text)); }
	Code &push(const char *text) { return push(std::string(text)); }
	Code &push(int value) { return push(static_cast<double>(value)); }
	Code &push(double value) { return op(0x96).raw("\1", 1).number(std::bit_cast<std::uint32_t>(static_cast<float>(value))); }
	Code &pushHash(std::uint32_t which) { return op(0x96).raw("\0", 1).number(which << 16); }
	Code &op(int code) {
		bytes += static_cast<char>(code);
		return *this;
	}
	Code &url(const std::string &what, const std::string &argument) { return op(0x83).number(string(what)).number(string(argument)); }
	Code &target(const std::string &name) { return op(0x8B).number(string(name)); }
	Code &label(const std::string &name) { return op(0x8C).number(string(name)); }
	Code &frame(int n) { return op(0x81).half(n); }
	Code &jump(int by) { return op(0x99).half(by); }
	Code &jumpIf(int by) { return op(0x9D).half(by); }
	Code &gotoExpression(int play) { return op(0x9F).raw(play != 0 ? "\1" : "\0", 1); }
	Code &url2() { return op(0x9A).raw("\0", 1); }
	Code &end() { return op(0); }
	std::string bytes;

private:
	Code &raw(const char *data, std::size_t size) {
		bytes.append(data, size);
		return *this;
	}
	Code &number(std::uint32_t v) {
		for (int i = 0; i < 4; ++i) {
			bytes += static_cast<char>(v >> (8 * i));
		}
		return *this;
	}
	Code &half(int v) {
		bytes += static_cast<char>(v);
		bytes += static_cast<char>(v >> 8);
		return *this;
	}
	std::uint32_t string(const std::string &text) {
		std::size_t at = 0;
		while (at < strings_.size()) {
			const std::string here = strings_.c_str() + at;
			if (here == text) {
				return static_cast<std::uint32_t>(at);
			}
			at += here.size() + 1;
		}
		strings_ += text + '\0';
		return static_cast<std::uint32_t>(at);
	}
	std::string &strings_;
};

}  // namespace built
