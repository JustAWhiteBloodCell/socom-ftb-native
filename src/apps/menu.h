#pragma once

#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "assets/interface.h"
#include "campaign.h"
#include "formats/mission_list.h"
#include "script/runner.h"
#include "text_entry.h"
#include "ui/session.h"

namespace socom::apps {

// What menus are given of the disc: their scripts, one program for each world they can be in, and what is known of missions.
// A world that is missing is told when it is asked for.
struct Worlds {
	const formats::Program *menus = nullptr;
	const formats::Program *films = nullptr;
	const std::vector<formats::MissionCard> *missions = nullptr;
	const formats::Texts *texts = nullptr;
	const std::map<std::uint32_t, assets::Team> *teams = nullptr;  // by missions
	const std::vector<assets::Variable> *variables = nullptr;
	const assets::Armory *armory = nullptr;
	const std::map<std::uint32_t, assets::Offer> *offers = nullptr;  // by missions of the story
};

// What menus get from the program: variables, time and scripts. There is no network behind it, and one profile, so
// what cannot be done is counted, so that it can be told, and goes on as if it were done.
class MenuProgram final : public ui::Outside {
public:
	explicit MenuProgram(Worlds worlds = {});

	// One more step of 1/60 s, after that of the movies: runs the scripts, which open and close movies.
	void step(const ui::Session &session, ui::SessionState &menus);
	// Into a world: its movies are gone, and what starts by itself there does.
	void enter(const formats::Program *world, ui::SessionState &menus);

	std::optional<ui::Value> get(std::string_view name) const override;
	bool set(std::string_view name, const ui::Value &value) override;
	void call(std::string_view command, std::string_view argument) override;

	const std::map<std::string, ui::Value, std::less<>> &values() const { return values_; }
	const script::State &scripts() const { return scripts_; }
	// The mission that menus have started, once.
	std::optional<std::uint32_t> takeStarted() { return std::exchange(started_, std::nullopt); }
	// Of that: the seed it is made up by, if it is none of the story.
	std::optional<std::uint64_t> dynamic() const { return dynamic_; }
	// What the player takes into it, as names, if that is not what it gives.
	std::vector<std::uint32_t> items() const;
	// Whom the team screen chose as teammate, by gv_Sidekick: 0 Lonestar, 1 Wraith, 2 Bronco. docs/re/ui-missions.md
	std::uint32_t sidekick() const;
	// And how many air strikes.
	std::uint8_t strikes() const { return strikes_; }
	// And supply drops.
	std::uint8_t drops() const { return drops_; }
	// What the player's influence is called.
	std::string influenceText() const;
	// What menus have asked for since to be heard, for who plays it, in order. No more than so much a step.
	struct Heard {
		enum class What : std::uint8_t { Play, FadeAll, StopAll };
		What what = What::Play;
		std::uint32_t name = 0;  // of a sound, as a hash
		bool operator==(const Heard &) const = default;
	};
	// Who can show films says so; otherwise they are counted and left out.
	void showFilms() { shows_ = true; }
	// The film that is to be shown now, as a path below the game's own directory. Scripts wait until it is told to be over.
	const std::optional<std::string> &film() const { return film_; }
	void endFilm() { filmOver_ = film_.has_value(); }
	// What starts the music where the scripts that do are not run.
	void startMusic();
	// What menus have asked for of what is kept, in order, for who keeps it.
	enum class Keep : std::uint8_t { Save, Load, Delete, SetAside };
	std::vector<Keep> takeKept() { return std::exchange(kept_, {}); }
	std::vector<Heard> takeSounds() { return std::exchange(sounds_, {}); }
	// Pictures of a mission in place of textures of the library, both as hashes.
	struct Pictures {
		std::uint32_t mission = 0;
		std::map<std::uint32_t, std::uint32_t> shown;
		bool operator==(const Pictures &) const = default;
	};
	const Pictures &pictures() const { return pictures_; }
	// What the armory shows of the one it is for, for the models of the items: of which mission, what they have, the place that is chosen, and whether it is being changed.
	struct Shown {
		std::uint32_t mission = 0;
		assets::Loadout loadout;
		std::optional<std::size_t> chosen;
		bool changing = false;
		std::optional<std::size_t> help;  // the place whose more info is shown
		bool operator==(const Shown &) const = default;
	};
	[[nodiscard]] std::optional<Shown> shown() const;
	// What one of the team in the mission that is chosen has, from 1: the player's as chosen in the armory.
	[[nodiscard]] const assets::Loadout *loadout(std::uint32_t who) const;
	// Whom the team screens asked to draw last, as valve_UiCharSet counts: 1 the player, 2 to 4 the others. docs/re/ui-missions.md
	[[nodiscard]] std::optional<std::uint32_t> soldier() const { return soldier_; }
	// The mission that is chosen, if one is.
	[[nodiscard]] std::optional<std::uint32_t> chosenMission() const;
	// Back into the menus from the mission that is chosen. The numbers are the game's own.
	enum class Over : std::uint8_t { Won = 1, Lost = 2, Left = 4 };
	// back: what it handed back, if that is known. What was earned counts when the mission is won, and not when it was played again.
	void finish(Over how, ui::SessionState &menus, const std::optional<MissionResult> &back = std::nullopt);
	// What stays, and what has stayed.
	Campaign campaign() const;
	void resume(const Campaign &campaign);
	// Calls that nothing was done for, with their arguments, and how often. No more than so many are kept apart.
	const std::map<std::string, std::uint32_t, std::less<>> &undone() const { return undone_; }

private:
	friend class MenuMachine;

	// The campaign's map, as its movie describes it.
	struct Map {
		std::map<std::uint32_t, std::uint32_t> missions;                  // by places: hashes of names
		std::map<std::uint32_t, std::uint32_t> numbers;                   // by those hashes: 23 for P2c
		std::map<std::pair<std::uint32_t, char>, std::uint32_t> beside;   // by a place and a way, as L: a place
		std::uint32_t now = 0, before = 0;
	};
	// The missions that were won, to play again. docs/re/ui-missions.md
	struct List {
		bool open = false;  // rather than the map, so what is told is of the mission chosen here
		std::size_t rows = 0, first = 0, row = 0;  // how many are seen, the first of them, and which is chosen
	};
	// Places of the map.
	std::vector<std::uint32_t> listed() const;
	std::optional<ui::Value> getList(std::string_view what) const;
	bool callList(std::string_view command, std::string_view argument);
	// The place of the mission that is chosen, on the map or in the list.
	std::uint32_t chosen() const;
	bool callMap(std::string_view command, std::string_view argument);
	std::optional<ui::Value> getMap(std::string_view name) const;
	std::optional<ui::Value> getInfo(std::string_view what) const;
	// The card of the mission that is chosen: on the map only one that was not won, as others are made up as they come, which is not done.
	const formats::MissionCard *card() const;
	// The most that the player's influence has of its intel.
	const formats::Intel *intel() const;
	void hear(Heard::What what, std::uint32_t name = 0);
	void keep(Keep what);
	std::optional<ui::Value> getEntry(std::string_view what) const;
	bool callEntry(std::string_view command, std::string_view argument);
	bool callArmory(std::string_view command, std::string_view argument);
	// One more or less, if that is what was asked, and how many there are.
	bool changeStrikes(std::uint32_t who);
	void showLoadout(const assets::Loadout &has);
	// Of what is not bought.
	std::uint32_t costOf(std::uint32_t name) const;
	std::string textOf(std::uint32_t hash) const;
	void setInfluence(std::int32_t influence);
	bool callInfo(std::string_view command, std::string_view argument);
	// Of the mission at a place: 0 locked, 1 story, 2 again.
	std::optional<std::uint32_t> status(std::uint32_t place) const;

	Worlds worlds_;
	const formats::Program *world_;
	script::State scripts_;
	std::map<std::string, ui::Value, std::less<>> values_;
	std::map<std::string, std::uint32_t, std::less<>> undone_;
	std::uint32_t steps_ = 0;
	std::uint32_t mission_ = 0;  // the world that comes next, as a hash
	std::map<std::uint32_t, std::uint32_t> regions_;  // how far the missions are: 0 locked, 1 story, 2 again. By hashes of their names
	Map map_;
	mutable List list_;  // reading the next or the one before chooses it, as its movie does
	std::uint32_t equity_ = 0;
	std::set<std::uint32_t> bought_;
	std::uint8_t strikes_ = Campaign{}.strikes;
	std::uint8_t drops_ = Campaign{}.drops;
	std::optional<std::size_t> help_;
	std::optional<std::uint32_t> soldier_;  // the place of the item whose more info the armory shows
	std::optional<std::pair<std::uint32_t, assets::Loadout>> chosen_;  // for a mission, until the movies reset it
	std::int32_t influence_ = 0;
	std::optional<std::uint32_t> earned_;  // of equity, in the last mission
	std::optional<std::int32_t> influenced_;  // the influence it earned
	bool refused_ = false;  // a mission that is not there was started
	Pictures pictures_;
	std::optional<std::uint32_t> started_;
	std::optional<std::uint64_t> dynamic_;
	std::uint32_t madeUp_ = 0;  // missions that were made up and started, so that the next one is another
	// What a place where the mission was won offers now, as it is told, made up by the seed that it is started with: none elsewhere.
	struct Offered {
		const assets::Offer *offer = nullptr;
		formats::Mission made;
		std::uint64_t seed = 0;
	};
	std::optional<Offered> offered() const;
	// The card of the story's mission at a place, whether or not it was won.
	const formats::MissionCard *storyAt(std::uint32_t place) const;
	std::vector<Heard> sounds_;
	std::vector<Keep> kept_;
	std::optional<TextEntry> entry_;
	bool shows_ = false, filmOver_ = false;
	std::optional<std::string> film_;
};

// The condition of a button by its name, as "cross". None if there is no such.
[[nodiscard]] std::optional<std::uint32_t> buttonNamed(std::string_view name);

// "100:down" or "100:down+cross": at which step what is pressed.
[[nodiscard]] std::optional<std::pair<std::uint32_t, std::uint32_t>> parsePress(std::string_view text);

}  // namespace socom::apps
