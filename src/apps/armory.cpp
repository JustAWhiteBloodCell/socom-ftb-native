#include "armory.h"

#include <algorithm>
#include <array>
#include <string_view>

#include "sim/combat.h"

namespace socom::apps {

namespace {

constexpr std::size_t kThings = assets::Loadout::kThings, kEquipment = 2, kOfSecond = kThings + 2;

const formats::Firearm *thing(const assets::Armory &armory, std::uint32_t name) {
	const auto found = std::ranges::find(armory.firearms.weapons, name, &formats::Firearm::name);
	return found == armory.firearms.weapons.end() ? nullptr : &*found;
}

sim::Use useOf(const assets::Armory &armory, const formats::Firearm &one) {
	return one.ammunition < armory.firearms.ammunition.size() ? sim::useOf(one, armory.firearms.ammunition[one.ammunition]) : sim::Use::None;
}

// A mission here has nothing for what launches grenades, and shows neither a laser nor warmth.
bool attaches(const formats::Attachment &one, std::size_t place) {
	constexpr std::uint32_t kThermal = 0x8081B02A;
	return one.sort == 0 || (place == kThings + 1 ? one.sort == formats::kScope && one.name != kThermal : one.sort == formats::kBarrel);
}

std::vector<std::uint32_t> attachments(const assets::Armory &armory, const assets::Loadout &loadout, std::size_t place, std::int32_t influence) {
	std::vector<std::uint32_t> out;
	const auto weapon = std::ranges::find(armory.weapons.weapons, loadout.items[place == kOfSecond ? 1 : 0], &formats::Weapons::Weapon::name);
	if (weapon == armory.weapons.weapons.end()) {
		return out;
	}
	for (const bool empty : {true, false}) {
		for (std::size_t i = 0; i < armory.firearms.attachments.size(); ++i) {
			const formats::Attachment &one = armory.firearms.attachments[i];
			if ((one.sort == 0) == empty && attaches(one, place) && static_cast<std::int64_t>(one.influence) <= influence && std::ranges::contains(weapon->points, i, &formats::Weapons::Point::attachment)) {
				out.push_back(one.name);
			}
		}
	}
	return out;
}

}  // namespace

std::optional<std::size_t> placeOf(std::uint32_t menus) {
	constexpr std::array<std::uint32_t, 8> kPlaces{1, 2, 3, 4, 9, 5, 6, 7};
	const auto found = std::ranges::find(kPlaces, menus);
	return found == kPlaces.end() ? std::nullopt : std::optional(static_cast<std::size_t>(found - kPlaces.begin()));
}

std::vector<std::uint32_t> offered(const assets::Armory &armory, const assets::Loadout &loadout, std::size_t place, std::int32_t influence) {
	constexpr std::array<std::uint32_t, 2> kSorts{0x2800149C, 0x5F916AFA};  // of the primary and the secondary
	if (place >= loadout.items.size()) {
		return {};
	}
	if (place >= kThings) {
		return attachments(armory, loadout, place, influence);
	}
	// A mission here takes two sorts of grenades, one launcher, and each thing once.
	std::size_t grenades = 0, launchers = 0;
	for (std::size_t i = kEquipment; place >= kEquipment && i < kThings; ++i) {
		const formats::Firearm *other = i == place ? nullptr : thing(armory, loadout.items[i]);
		grenades += other != nullptr && other->sort == formats::kGrenade ? 1U : 0U;
		launchers += other != nullptr && useOf(armory, *other) == sim::Use::Launcher ? 1U : 0U;
	}
	std::vector<std::uint32_t> out;
	for (const formats::Firearm &one : armory.firearms.weapons) {
		const sim::Use use = useOf(armory, one);
		bool fits = static_cast<std::int64_t>(one.influence) <= influence;
		if (place < kEquipment) {
			fits = fits && use == sim::Use::Gun && one.sort == kSorts[place];
		} else {
			bool elsewhere = false;
			for (std::size_t i = kEquipment; i < kThings; ++i) {
				elsewhere = elsewhere || (i != place && loadout.items[i] == one.name);
			}
			fits = fits && !elsewhere && (use == sim::Use::Medkit || (use == sim::Use::Launcher && launchers == 0) || (use == sim::Use::Grenade && grenades < 2));
		}
		if (fits) {
			out.push_back(one.name);
		}
	}
	return out;
}

assets::Loadout changed(const assets::Armory &armory, const assets::Loadout &loadout, std::size_t place, bool forward, std::int32_t influence) {
	assets::Loadout out = loadout;
	const std::vector<std::uint32_t> all = offered(armory, loadout, place, influence);
	if (all.empty()) {
		return out;
	}
	const auto now = std::ranges::find(all, loadout.items[place]);
	const auto at = static_cast<std::size_t>(now - all.begin());
	// From one that is not among them to the first.
	out.items[place] = now == all.end() ? all.front() : all[(at + (forward ? 1 : all.size() - 1)) % all.size()];
	for (std::size_t i = kThings; place < kEquipment && out.items[place] != loadout.items[place] && i < out.items.size(); ++i) {
		if ((i == kOfSecond) == (place == 1)) {
			const std::vector<std::uint32_t> on = offered(armory, out, i, influence);
			out.items[i] = on.empty() ? 0 : on.front();
		}
	}
	return out;
}

std::optional<Choice> choiceOf(const assets::Armory &armory, std::uint32_t name) {
	if (const formats::Firearm *one = thing(armory, name)) {
		return Choice{one->text, one->cost, one->magazines, one->title, one->about, one->modes};
	}
	const auto extra = std::ranges::find(armory.firearms.attachments, name, &formats::Attachment::name);
	return extra == armory.firearms.attachments.end() ? std::nullopt : std::optional(Choice{extra->text, extra->cost, 0, 0, 0, 0});
}

std::vector<std::pair<std::string, ui::Value>> shownOf(const assets::Armory &armory, const formats::Texts &texts, const assets::Loadout &has,
													  const std::set<std::uint32_t> &bought, std::uint32_t equity, std::optional<std::size_t> now) {
	constexpr std::uint32_t kLocked = 0x23094FAC, kCost = 0x1BCDCB94, kAvailable = 0x2EE2B10F;
	constexpr std::array<std::pair<std::uint8_t, std::uint32_t>, 3> kModes{{{formats::kSingle, 0x53E23BB6}, {formats::kBurst, 0xDEC14B54}, {formats::kAutomatic, 0x04BFA39A}}};
	struct Shown {
		std::string_view name, cost, status, count;
	};
	constexpr std::array<Shown, 8> kShown{{{"armory_primaryWeaponName", "armory_primCost", "armory_statusPrim", ""}, {"armory_secondaryWeaponName", "armory_secCost", "armory_statusSec", ""},
		{"armory_equipName1", "armory_eqCost1", "armory_statusEq1", "armory_quantityEq1"}, {"armory_equipName2", "armory_eqCost2", "armory_statusEq2", "armory_quantityEq2"}, {"armory_equipName3", "armory_eqCost3", "armory_statusEq3", "armory_quantityEq3"},
		{"armory_primAttachName1", "armory_primAttachCost1", "armory_statusAtt1", ""}, {"armory_primAttachName2", "armory_primAttachCost2", "armory_statusAtt2", ""}, {"armory_secAttachName", "armory_secAttachCost", "armory_statusAtt3", ""}}};
	const auto textOf = [&](std::uint32_t hash) { return std::string(texts.find(hash).value_or(std::string_view{})); };
	std::vector<std::pair<std::string, ui::Value>> out;
	const auto put = [&](std::string_view name, ui::Value value) { out.emplace_back(std::string(name), std::move(value)); };
	for (std::size_t i = 0; i < kShown.size() && i < has.items.size(); ++i) {
		const auto choice = choiceOf(armory, has.items[i]);
		const std::uint32_t cost = choice && !bought.contains(has.items[i]) ? choice->cost : 0;
		// Too much for the player has a space before it, as the game writes it.
		const std::string costs = cost == 0 ? std::string{} : (cost > equity ? " " : "") + textOf(kCost) + std::to_string(cost);
		put(kShown[i].name, choice ? textOf(choice->text) : std::string{});
		put(kShown[i].cost, costs);
		put(kShown[i].status, cost == 0 ? std::string{} : textOf(kLocked));
		if (!kShown[i].count.empty()) {
			put(kShown[i].count, choice ? "x " + std::to_string(choice->count) : std::string{});
		}
		if (now == i) {
			put("armory_currentItemCost", static_cast<double>(cost));
			// More info has its sort and name, where the record has them, docs/re/ui-missions.md.
			put("armory_currentItemName", choice ? textOf(choice->title != 0 ? choice->title : choice->text) : std::string{});
			put("armory_currentItemCostHelp", costs);
			put("armory_currentItemDesc", choice && choice->about != 0 ? textOf(choice->about) : std::string{});
			put("armory_currentItemStatus", choice ? textOf(cost == 0 ? kAvailable : kLocked) : std::string{});
			std::string modes;
			for (const auto &[mode, text] : kModes) {
				if (choice && (choice->modes & mode) != 0) {
					modes += (modes.empty() ? "" : ", ") + textOf(text);
				}
			}
			put("armory_currentItemFireModes", modes);
		}
	}
	return out;
}

}  // namespace socom::apps
