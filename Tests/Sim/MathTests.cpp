// The C++ core: Fixed, Angle, BBox, Random.
//
// PrimitiveTests.cpp pins the vanilla API - Doom::FixedMul, finesine, P_Random - and it
// still does, which is what proves the shims did not change the answers. These
// test the types underneath, which is where the behaviour actually lives now.
//
// Everything here is a pure function over data the engine ships with, so these
// boot nothing and share a process with the primitives.

#include "../Common.h"

#include <DOOM/Math/Angle.h>
#include <DOOM/Math/BBox.h>
#include <DOOM/Math/Fixed.h>
#include <DOOM/Math/Swap.h>
#include <DOOM/Math/Trig.h>
#include <DOOM/Sim/Random.h>

// The vanilla API as well: several of these hold the new implementation against
// the old one, which is the claim the shims make and the only thing that can
// check it.
#include <DOOM/doomtype.h>
#include <DOOM/Math/FixedPoint.h>
#include <DOOM/Sim/Random.h>

#include <cstddef>
#include <type_traits>

namespace SimMathTests
{
using namespace nano;
using namespace Doom;

// Everything below is in an anonymous namespace: NanoTest registers a case by
// constructing a namespace-scope variable, and two test files that happen to
// name one the same way would otherwise collide at link time.
namespace
{
constexpr auto one = Fixed::fromInt(1);
constexpr auto half = Fixed {Fixed::fracUnit / 2};

// ---------------------------------------------------------------------------
// Fixed
// ---------------------------------------------------------------------------

auto tFixedIsTrivial = test("Fixed/isATrivialWrapper") = []
{
    // It has to stay one. Half the engine still holds 16.16 numbers as bare
    // int32s in structs read straight out of the WAD, and a BBox is reinterpreted
    // over a vanilla Doom::Fixed[4]. The moment Fixed grows a vtable or padding, all
    // of that quietly breaks.
    static_assert(sizeof(Fixed) == sizeof(std::int32_t));
    static_assert(std::is_trivially_copyable_v<Fixed>);
    static_assert(std::is_standard_layout_v<Fixed>);

    check(Fixed::fromInt(3).raw == 3 * Fixed::fracUnit);
    check(Fixed {196608}.toInt() == 3);
};

auto tFixedMulIsExact = test("Fixed/multiplyIsFixedMul") = []
{
    check(one * one == one);
    check(half * half == Fixed {Fixed::fracUnit / 4});
    check(Fixed::fromInt(3) * Fixed::fromInt(4) == Fixed::fromInt(12));
    check(-half * half == -Fixed {Fixed::fracUnit / 4});
};

// The multiply widens to 64 bits before shifting back. Doing it in 32 passes
// every small case above and then teleports objects at speed.
auto tFixedMulWidens = test("Fixed/multiplyWidensTo64Bit") = []
{ check(Fixed::fromInt(1000) * Fixed::fromInt(1000) == Fixed::fromInt(1000000)); };

auto tFixedDivSaturates = test("Fixed/divideSaturatesRatherThanOverflowing") = []
{
    check(fixedDiv(one, Fixed {1}) == Fixed {DOOM_MAXINT});
    check(fixedDiv(-one, Fixed {1}) == Fixed {DOOM_MININT});
    check(fixedDiv(one, Fixed {-1}) == Fixed {DOOM_MININT});

    check(one / Fixed::fromInt(2) == half);
    check(Fixed::fromInt(12) / Fixed::fromInt(4) == Fixed::fromInt(3));
};

// Addition, subtraction and negation wrap at 32 bits, and the engine leans on
// that: storeWallRange legitimately overflows a texture offset accumulating
// rowoffset on E1M1's first attract-mode frame (UBSan caught the exact sum
// pinned first below), and the frame goldens are recorded against the wrapped
// value. Signed overflow being UB, the operators compute in unsigned - where
// wrap is defined - and convert back; these hold them to the two's-complement
// answers so the overflow can neither trap nor saturate.
auto tFixedWrapsAt32Bits = test("Fixed/arithmeticWrapsAt32Bits") = []
{
    check(Fixed {2144993280} + Fixed {5767168} == Fixed {-2144206848});

    check(Fixed {DOOM_MAXINT} + Fixed {1} == Fixed {DOOM_MININT});
    check(Fixed {DOOM_MININT} - Fixed {1} == Fixed {DOOM_MAXINT});

    // The one value with no positive counterpart negates to itself.
    check(-Fixed {DOOM_MININT} == Fixed {DOOM_MININT});
    check(abs(Fixed {DOOM_MININT}) == Fixed {DOOM_MININT});

    // The int-scale multiply and the unit conversion wrap the same way.
    check(Fixed {0x40000000} * 4 == Fixed {0});
    check(Fixed::fromInt(40000) == Fixed {-1673527296});
};

// (Fixed/agreesWithVanillaFixedMul lived here. It held Doom::Fixed's operators
// against the vanilla Doom::FixedMul/Doom::FixedDiv functions - the claim the shim layer
// made. Doom::Fixed IS Doom::Fixed now and Doom::FixedMul(a, b) is literally `a * b`, so
// the comparison has become `(x * y).raw == (x * y).raw`. There is no longer
// anything for it to disagree about. The numeric behaviour it guarded is pinned
// by Fixed/multiplyWidensToAvoidOverflow and Fixed/divideSaturates above, which
// assert actual values rather than agreement between two spellings.)

// ---------------------------------------------------------------------------
// Angle
// ---------------------------------------------------------------------------

auto tAngleWrapsByItself = test("Angle/wrapsWithoutAModulo") = []
{
    static_assert(sizeof(Angle) == sizeof(std::uint32_t));

    check(ang180 + ang180 == Angle {0});
    check(ang270 + ang90 == Angle {0});
    check(Angle {0} - ang90 == ang270);
    check(ang45 + ang45 == ang90);
};

auto tAngleFineIndex = test("Angle/fineIndexBucketsTheCircle") = []
{
    check(Angle {0}.fineIndex() == 0);
    check(ang90.fineIndex() == fineAngles / 4);
    check(ang180.fineIndex() == fineAngles / 2);
    check(ang270.fineIndex() == 3 * fineAngles / 4);
};

// ---------------------------------------------------------------------------
// Trig - the same quirks PrimitiveTests pins on the vanilla names, now on the
// typed accessors, so a future rewrite of a caller cannot lose them.
// ---------------------------------------------------------------------------

auto tSineIsSampledAtBucketCentres = test("Trig/sineIsSampledAtBucketCentres") = []
{
    check(fineSine(0) == Fixed {25}); // not 0
    check(fineSine(fineAngles / 4) == Fixed {65535}); // not 65536
    check(fineCosine(0) == Fixed {65535});

    check(sine(Angle {0}) == Fixed {25});
    check(cosine(ang90) == Fixed {-25});
};

auto tCosineIsSineAQuarterTurnOn = test("Trig/cosineIsSineAQuarterTurnOn") = []
{
    for (auto i = 0; i < fineAngles; ++i)
        check(fineCosine(i) == fineSine(i + fineAngles / 4));
};

auto tSlopeDivGivesUp = test("Trig/slopeDivGivesUpOnSmallDenominators") = []
{
    check(slopeDiv(0, 1) == slopeRange); // 2048, not 0
    check(slopeDiv(0, 511) == slopeRange);
    check(slopeDiv(0, 512) == 0); // at 512 it starts dividing

    check(slopeDiv(1000000, 512) == slopeRange); // never past the table
    check(slopeDiv(1, 1000000) == 0);
};

// ---------------------------------------------------------------------------
// BBox
// ---------------------------------------------------------------------------

auto tBBoxIsLayoutCompatible = test("BBox/isLayoutCompatibleWithVanilla") = []
{
    // Doom::groupLines and Doom::markRect still hand it a bare Doom::Fixed[4], and m_bbox.cpp
    // reinterprets one as a BBox. These four are what make that legal.
    static_assert(sizeof(BBox) == 4 * sizeof(Doom::Fixed));
    static_assert(offsetof(BBox, top) == boxTop * sizeof(Doom::Fixed));
    static_assert(offsetof(BBox, bottom) == boxBottom * sizeof(Doom::Fixed));
    static_assert(offsetof(BBox, left) == boxLeft * sizeof(Doom::Fixed));
    static_assert(offsetof(BBox, right) == boxRight * sizeof(Doom::Fixed));

    check(true);
};

// The one that matters, and the one a rewrite will want to "fix".
//
// add() is `else if`, not an independent min and max per axis. On a fresh
// (inverted) box a single point therefore moves `left` and leaves `right` at its
// sentinel - a point cannot be both below the minimum and above the maximum in
// one call. Feed it points in descending x and `right` is never written at all.
//
// min/max would be the obvious "correction" and would change what Doom::groupLines
// computes for a sector's bounding box, which changes what the renderer and
// P_BlockLinesIterator see. Vanilla's answer is the one the demos were recorded
// against.
auto tBBoxAddIsElseIf = test("BBox/addIsElseIfAndNotMinMax") = []
{
    auto box = BBox::empty();

    box.add({Fixed::fromInt(10), Fixed::fromInt(10)});

    check(box.left == Fixed::fromInt(10));
    check(box.bottom == Fixed::fromInt(10));

    // Untouched: one point cannot widen both sides of an axis.
    check(box.right == Fixed {DOOM_MININT});
    check(box.top == Fixed {DOOM_MININT});

    // A second, larger point takes the other branch and the box closes up.
    box.add({Fixed::fromInt(20), Fixed::fromInt(20)});

    check(box.left == Fixed::fromInt(10));
    check(box.right == Fixed::fromInt(20));
    check(box.bottom == Fixed::fromInt(10));
    check(box.top == Fixed::fromInt(20));
};

auto tBBoxMatchesVanilla = test("BBox/matchesVanillaAddToBox") = []
{
    Doom::Fixed vanilla[4];
    Doom::clearBox(vanilla);

    auto box = BBox::empty();

    const int points[][2] = {{5, 7}, {-3, 12}, {40, -8}, {1, 1}, {-100, 100}};

    for (const auto& p: points)
    {
        const Doom::Vec2 point {Fixed::fromInt(p[0]), Fixed::fromInt(p[1])};

        Doom::addToBox(vanilla, point);
        box.add(point);
    }

    check(box.top == vanilla[boxTop]);
    check(box.bottom == vanilla[boxBottom]);
    check(box.left == vanilla[boxLeft]);
    check(box.right == vanilla[boxRight]);
};

// ---------------------------------------------------------------------------
// Random
// ---------------------------------------------------------------------------

auto tRandomStepsBeforeReading = test("Random/stepsBeforeItReads") = []
{
    auto rng = Random {};

    check(rng.playIndex == 0);
    check(rng.forPlay() == 8); // table[1], not table[0]
    check(rng.playIndex == 1);
};

auto tRandomSequenceIsTheTable = test("Random/sequenceIsTheTable") = []
{
    auto rng = Random {};

    // Every demo ever recorded depends on this exact walk.
    const int expected[] = {8, 109, 220, 222, 241, 149, 107, 75};

    for (auto value: expected)
        check(rng.forPlay() == value);
};

auto tRandomIndicesAreIndependent = test("Random/playAndMenuAreIndependent") = []
{
    auto rng = Random {};

    rng.forPlay();
    rng.forPlay();
    rng.forPlay();

    check(rng.playIndex == 3);
    check(rng.menuIndex == 0);

    rng.forMenu();

    check(rng.playIndex == 3);
    check(rng.menuIndex == 1);
};

auto tRandomWraps = test("Random/wrapsAfter256") = []
{
    auto rng = Random {};
    auto first = rng.forPlay();

    for (auto i = 1; i < 256; ++i)
        rng.forPlay();

    check(rng.playIndex == 0);
    check(rng.forPlay() == first);
};

// The endian swaps. These matter out of proportion to their size, because the
// path that uses them is compiled on no machine we build on: littleEndian() is
// the identity on a little-endian host, so a typo in swap16/swap32 would sit
// undetected until someone built for a big-endian one. swap16/swap32 themselves
// are compiled unconditionally, so they can be held to their answers here, and
// littleEndian() is then only the choice between them and the identity.
auto tSwap16 = test("Math/swap16ReversesBytes") = []
{
    check(swap16(0x1234) == 0x3412);
    check(swap16(0xff00) == 0x00ff);
    check(swap16(swap16(0xabcd)) == 0xabcd); // its own inverse
};

auto tSwap32 = test("Math/swap32ReversesBytes") = []
{
    check(swap32(0x12345678) == 0x78563412u);
    check(swap32(0xff000000) == 0x000000ffu);
    check(swap32(swap32(0xdeadbeef)) == 0xdeadbeefu); // its own inverse
};

// littleEndian() preserves the call site's type, which is the whole reason it
// replaced SHORT()/LONG(). Those picked the swap by the spelling at the call
// site and disagreed about the result type on a big-endian host - LONG() yielded
// `long`, 8 bytes here, where the little-endian path yielded the argument's own
// `int`. A width mismatch is now a compile error, not a silent truncation.
auto tLittleEndianPreservesType = test("Math/littleEndianPreservesWidth") = []
{
    static_assert(std::is_same_v<decltype(littleEndian(short {1})), short>);
    static_assert(std::is_same_v<decltype(littleEndian(int {1})), int>);
    static_assert(
        std::is_same_v<decltype(littleEndian((unsigned short) 1)), unsigned short>);

    // On this (little-endian) host it is the identity, exactly as SHORT/LONG were.
    check(littleEndian<short>(0x1234) == 0x1234);
    check(littleEndian<int>(0x12345678) == 0x12345678);
};

// (Random/vanillaNamesAliasTheObject lived here. It asserted that the vanilla
// names prndindex/rndindex were bound to Doom::Random's members - the whole point
// of the reference-alias layer. That layer is retired, so there is no aliasing
// left to assert; converting the test would have made it compare
// &randomness().playIndex with itself. The behaviour it also covered, that
// forPlay() advances playIndex, is asserted by Random/indexAdvances above.)
} // namespace
} // namespace SimMathTests
