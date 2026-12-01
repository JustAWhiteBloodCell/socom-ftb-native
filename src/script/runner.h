#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

#include "formats/program.h"

// Runs the scripts of the disc. Knows the flow of them and their variables; what else commands do is up to who runs them.
namespace socom::script {

using formats::Command;

// A block that runs.
struct Thread {
	std::uint32_t script = 0, block = 0;  // numbers
	std::uint32_t at = 0;                 // which command is next
	std::uint32_t wait = 0;               // steps that are left to wait
	std::uint32_t waitsFor = 0;           // a run of a script that has to end first. 0: none
	std::uint32_t run = 0;                // of which run of the script this is a part
	std::uint32_t self = 0;               // the variable the run is for, as a task's, or 0
	std::uint32_t again = 0;              // 1: the next command has been run before and was not yet done
	std::uint32_t who = 0;                // whom the run is for, as who runs it numbers them, or 0
	bool operator==(const Thread &) const = default;
};

// Everything that running scripts depends on, besides the program. Plain data.
struct State {
	std::map<std::uint32_t, std::uint32_t> variables;  // 24 bits, by hash
	std::vector<Thread> threads;                       // in the order they run
	std::set<std::uint32_t> invalid;                   // names of scripts that do not start any more when they are called
	std::uint32_t runs = 0;                            // started until now
	std::uint64_t random = 0x9E3779B97F4A7C15;
	std::uint32_t problems = 0;  // code that cannot be run, as for ever in one step
	bool operator==(const State &) const = default;

	std::uint32_t variable(std::uint32_t name) const;
	void set(std::uint32_t name, std::uint32_t value);
};

// What the commands do that are not the runner's.
class Machine {
public:
	enum class Done { Yes, NotYet };  // NotYet: the same again in the next step

	Machine() = default;
	Machine(const Machine &) = delete;
	Machine &operator=(const Machine &) = delete;
	virtual ~Machine() = default;

	bool again = false;         // whether what is run was not yet done the step before
	std::uint32_t ofRun = 0;    // which run of the script it is a part of
	std::uint32_t runsFor = 0;  // whom the script runs for, or 0
	// Scripts to start for someone in the next step, by name. Each can run for several at once.
	struct Start {
		std::uint32_t name = 0, who = 0;
	};
	std::vector<Start> starts;
	std::uint32_t pause = 0;  // steps that the block waits after what was run
	std::uint32_t self = 0;  // the variable that the script runs for whose command it is, or 0

	virtual Done run(State &state, const formats::Script &script, const Command &command) = 0;
	// A condition.
	virtual bool test(State &state, const formats::Script &script, const Command &command) = 0;
};

// The program may not go before it. Of scripts with the same name the first counts.
class Runner {
public:
	explicit Runner(const formats::Program &program) : program_(program) {}

	// What starts by itself when the program is loaded, and does not run yet.
	void load(State &state) const;
	// False if there is no such script. One that runs goes on as it was, docs/re/story.md.
	bool start(State &state, std::uint32_t name, std::uint32_t self = 0, std::uint32_t who = 0) const;
	void stop(State &state, std::uint32_t name) const;
	// Ends those of some scripts, by their places in the program, and runs of one of them only the last of the blocks that wait to be called.
	// False if there is none.
	bool finish(State &state, const std::vector<std::uint32_t> &scripts, std::uint32_t name) const;
	// One step of 1/60 s of all that runs.
	void step(State &state, Machine &machine) const;

	// Whether a state can be one of this program.
	[[nodiscard]] bool fits(const State &state) const;
	[[nodiscard]] std::vector<std::byte> save(const State &state) const;
	// The state, if it is whole and fits the program. Otherwise why not.
	[[nodiscard]] std::expected<State, std::string> load(std::span<const std::byte> bytes) const;

private:
	friend class Step;
	void begin(State &state, std::uint32_t script, std::uint32_t self, std::uint32_t who) const;

	const formats::Program &program_;
};

// A state by itself, as part of another one. Reading it says why not; whether it fits a program is still to be asked.
[[nodiscard]] std::vector<std::byte> write(const State &state);
[[nodiscard]] std::expected<State, std::string> read(std::span<const std::byte> bytes);

}  // namespace socom::script
