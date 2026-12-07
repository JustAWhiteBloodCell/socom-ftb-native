#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace socom::sim {

// The clips the engine plays, by what they show. Each game numbers its clips its own way: Fireteam Bravo 1 lacks some
// of Fireteam Bravo 2's and has others, so the same clip has another number (docs/re/animations.md). A clip is known
// by the hash of its name, which both games share, and the disc says its number. FTB2's numbers are in the comments.
// The simulation keeps clips so; only what shows them asks for numbers.
enum class Clip : std::uint8_t {
	None,        // only standing still
	FirstStill,  // 4, until the player does anything
	Still,       // 5
	Forward,     // 12, a blend, as are the other ways of going
	Back,        // 44
	Right,       // 42
	Left,        // 40
	CrouchedStill,    // 9
	CrouchedForward,  // 34
	CrouchedBack,     // 38
	CrouchedRight,    // 37
	CrouchedLeft,     // 36
	ProneStill,  // 81
	ProneGoes,   // 83, ahead and back
	ProneRight,  // 84
	ProneLeft,   // 85
	Raised,          // 7, still with the weapon up after it was used
	CrouchedRaised,  // 221
	ProneRaised,     // 82
	FromStanding,    // 73, to the next stance; getting up is a clip backwards
	FromCrouching,   // 74
	FromProne,       // 79
	Reload,                // 129
	CrouchedReload,        // 128
	ProneReload,           // 136
	ReloadSecond,          // 137, of the shotgun
	CrouchedReloadSecond,  // 138
	ProneReloadSecond,     // 139
	Throw,           // 142
	CrouchedThrow,   // 157
	ProneThrow,      // 158
	CrouchedSwap,    // 191
	ReloadOver,        // 135, over going
	ReloadSecondOver,  // 140
	ThrowOver,         // 143
	SwapOver,          // 170
	Blow,   // 223
	Stab,   // 222
	Help,   // 410, a teammate up
	CrouchedLauncher,  // 175
	ProneLauncher,     // 176, going down to lie
	FallOfHead1,  // 374
	FallOfHead2,  // 375
	FallOfHead3,  // 376
	FallOfHead4,  // 377
	FallOfLimb,   // 367
	FallCrouched1,  // 370
	FallCrouched2,  // 371
	FallCrouched3,  // 372
	FallCrouched4,  // 384
	Fall1,  // 368
	Fall2,  // 383
	Fall3,  // 388
	Fall4,  // 394
	Fall5,  // 398
	Fall6,  // 399
	BlownAhead,      // 122, the way they face
	BlownDownAhead,  // 123
	GetsUpAhead,     // 124
	BlownBack,       // 125
	BlownDownBack,   // 126
	GetsUpBack,      // 127
	StabbedDown,  // 266
	Rises,        // 323, helped up
	Flinch1,  // 302
	Flinch2,  // 303
	Flinch3,  // 304
	Cowers,     // 292
	Coughs,     // 270
	OpensDoor,  // 213
	Restrained,   // 326
	Surrendered,  // 202
	FightAhead,   // 35
	FightBack,    // 39
	MateKilled,  // none; Fireteam Bravo 1's 390, its teammate killed
	Count
};
inline constexpr std::size_t kClips = static_cast<std::size_t>(Clip::Count);

// The hashes of their names, by Clip. Read from both discs' BONE entries: docs/re/animations.md.
inline constexpr std::array<std::uint32_t, kClips> kClipNames{
	0,
	0xCE3FBAB8, 0x5736EB02, 0x54757C59, 0x1476410D, 0x2A7F16F2, 0xAB91A26F,
	0x03295FA5, 0x058C9A6F, 0x3387C751, 0x1853E9F2, 0x5F024143,
	0xF84679AB, 0xBC605B44, 0xBAF9CA58, 0x8D182DCB,
	0xEA7E42EF, 0x924FDD12, 0xF52C7A7F,
	0xDB7CBBD5, 0xBFD20E7A, 0x3D415044,
	0x31329C91, 0x2AC0C781, 0xA66B61EA, 0x84572D2B, 0x9654BFCC, 0x386359CB,
	0x23EA24F0, 0x53E34A0C, 0xBCF2A343, 0x8F651E81,
	0xF4BB7705, 0x36704776, 0x705DE746, 0x21AA7FFC,
	0xB1AE8323, 0xB721F99C, 0x5D33A78C,
	0x516F840D, 0xE1854745,
	0x477A7B50, 0xDE732AEA, 0xA9741A7C, 0x37108FDF, 0x70C5AA28,
	0x417FC27B, 0xB157FC30, 0x285EAD8A, 0xD87693C1,
	0x3208D2B5, 0x07C29ABE, 0xE765BC2F, 0x4262263A, 0x147CA8F7, 0xB3C45EBF,
	0x4177A2E7, 0x30933DF4, 0xF96CFA71, 0x81848971, 0x80DB37D2, 0xC32FC530,
	0x106A688E, 0x8CD6D940,
	0xC0F8C97F, 0x59F198C5, 0x2EF6A853,
	0x970E12DF, 0xA37CF92C, 0x20577EEF,
	0x8E871A63, 0x6A8089D2, 0xCC7E66A5, 0xB6998F50,
	0x1E1663D8,
};

static_assert(std::ranges::count(kClipNames, 0u) == 1, "a name for each clip but None");

[[nodiscard]] constexpr std::uint32_t nameOf(Clip clip) { return kClipNames[static_cast<std::size_t>(clip)]; }

// What a disc numbers them: 0 for None and for a clip it has none of.
struct ClipNumbers {
	std::array<std::uint16_t, kClips> numbers{};
	[[nodiscard]] constexpr std::uint16_t operator[](Clip clip) const { return numbers[static_cast<std::size_t>(clip)]; }
	template <std::size_t N>
	[[nodiscard]] constexpr std::array<std::uint16_t, N> operator[](const std::array<Clip, N> &clips) const {
		std::array<std::uint16_t, N> out{};
		for (std::size_t i = 0; i < N; ++i) {
			out[i] = (*this)[clips[i]];
		}
		return out;
	}
	bool operator==(const ClipNumbers &) const = default;
};

}  // namespace socom::sim
