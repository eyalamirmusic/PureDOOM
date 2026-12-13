// The port's on-screen touch controls, as data. What a finger does is decided
// entirely by TouchControls - which control it landed on, which key that holds,
// how far the stick leans - and View only forwards the fingers in and the keys
// out, so everything a player could get wrong-handed is checkable here without
// a screen or a GPU: where the controls sit, what each finger is taken as, and
// the exact key events and turn DOOM would be handed.
//
// The last case boots the engine for the weapon slots "next weapon" reads.

#include "../Common.h"

#include <EngineAccess.h>
#include <TouchControls.h>

#include <DOOM/DOOM.h>

#include <cmath>

namespace PortTouchTests
{
using namespace nano;
using namespace PureDoom;

namespace
{
const auto landscape = TouchRect {0.0f, 0.0f, 844.0f, 390.0f};
const auto portrait = TouchRect {0.0f, 0.0f, 390.0f, 844.0f};
const auto desktop = TouchRect {0.0f, 0.0f, 1280.0f, 960.0f};

// A phone in landscape: the notch on the left, the home indicator below.
const auto notched = TouchInsets {0.0f, 47.0f, 21.0f, 47.0f};

using Keys = eacp::Vector<TouchKeyAction>;

TouchKeyAction down(Doom::Key key)
{
    return {key, true};
}

TouchKeyAction up(Doom::Key key)
{
    return {key, false};
}

TouchControls controlsIn(TouchMode mode, const TouchRect& bounds = landscape)
{
    auto controls = TouchControls {};
    controls.setLayout(bounds, {});
    controls.setMode(mode);
    controls.takeKeys();
    return controls;
}

TouchPoint centreOf(const TouchControls& controls, TouchButton button)
{
    return controls.layout().rectFor(button).center();
}

TouchPoint offset(TouchPoint point, float x, float y)
{
    return {point.x + x, point.y + y};
}

bool overlaps(const TouchRect& a, const TouchRect& b)
{
    return a.intersects(b) && !a.intersection(b).isEmpty();
}

bool circlesOverlap(const TouchRect& a, const TouchRect& b)
{
    auto ca = a.center();
    auto cb = b.center();

    return std::hypot(ca.x - cb.x, ca.y - cb.y) < (a.w + b.w) * 0.5f;
}

void checkLayoutFits(const TouchRect& bounds, const TouchInsets& safeArea)
{
    auto layout = layoutTouchControls(bounds, safeArea);
    auto area = bounds.inset(safeArea);

    for (auto button: allTouchButtons)
        check(area.contains(layout.rectFor(button)),
              "every control sits inside the safe area");

    auto gameButtons = eacp::Vector<TouchButton> {};

    for (auto button: allTouchButtons)
        if (isTouchButtonShown(button, TouchMode::Game))
            gameButtons.add(button);

    for (auto i = 0; i < gameButtons.size(); ++i)
        for (auto j = i + 1; j < gameButtons.size(); ++j)
        {
            const auto& a = layout.rectFor(gameButtons[i]);
            const auto& b = layout.rectFor(gameButtons[j]);
            auto round =
                isRoundButton(gameButtons[i]) && isRoundButton(gameButtons[j]);

            check(round ? !circlesOverlap(a, b) : !overlaps(a, b),
                  "no two of the game's controls overlap");
        }

    check(
        !overlaps(layout.rectFor(TouchButton::Yes), layout.rectFor(TouchButton::No)),
        "yes and no are apart");
    check(layout.stickZone.contains(layout.stickRest),
          "the stick rests inside the zone it floats in");
    check(!overlaps(layout.stickZone, layout.lookZone),
          "the stick's half and the look's are separate");
    check(!layout.stickZone.contains(layout.rectFor(TouchButton::Menu).center()),
          "the menu button is above the stick's zone");
    check(layout.unit >= 36.0f && layout.unit <= 72.0f,
          "the unit stays a thumb's size");
}

auto tLayout = test("Port/touchLayoutFitsEveryShape") = []
{
    checkLayoutFits(landscape, {});
    checkLayoutFits(portrait, {});
    checkLayoutFits(desktop, {});
    checkLayoutFits(landscape, notched);
    checkLayoutFits(portrait, TouchInsets {47.0f, 0.0f, 34.0f, 0.0f});

    auto plain = layoutTouchControls(landscape, {});
    auto inset = layoutTouchControls(landscape, notched);
    check(inset.rectFor(TouchButton::Fire).right()
              <= landscape.right() - notched.right,
          "the fire button moves clear of the right inset");
    check(plain.unit == layoutTouchControls(portrait, {}).unit,
          "portrait and landscape get controls of one size");
};

auto tHitTest = test("Port/touchHitTestsTheShownButtons") = []
{
    auto layout = layoutTouchControls(landscape, {});

    for (auto button: allTouchButtons)
    {
        auto centre = layout.rectFor(button).center();
        auto hit = hitTouchButton(layout, TouchMode::Game, centre);

        if (isTouchButtonShown(button, TouchMode::Game))
            check(hit.has_value() && *hit == button, "a shown button answers");
        else
            check(!hit.has_value(), "a hidden button does not");
    }

    auto yes = layout.rectFor(TouchButton::Yes).center();
    auto prompt = hitTouchButton(layout, TouchMode::Prompt, yes);
    check(prompt.has_value() && *prompt == TouchButton::Yes, "yes answers a prompt");

    check(!hitTouchButton(layout, TouchMode::Game, landscape.center()).has_value(),
          "the middle of the screen is no button");

    auto fire = layout.rectFor(TouchButton::Fire);
    auto nearMiss = TouchPoint {fire.center().x - fire.w * 0.55f, fire.center().y};
    auto missed = hitTouchButton(layout, TouchMode::Game, nearMiss);
    check(missed.has_value() && *missed == TouchButton::Fire,
          "a thumb just outside the circle still fires");
};

auto tStickAndFire = test("Port/touchStickAndFireTogether") = []
{
    auto controls = controlsIn(TouchMode::Game);
    auto rest = controls.layout().stickRest;
    auto radius = controls.layout().stickRadius;

    controls.touchBegan(1, rest);
    check(controls.takeKeys().empty(), "a stick that has not leaned holds nothing");

    controls.touchMoved(1, offset(rest, 0.0f, -radius));
    check(controls.takeKeys() == Keys {down(Doom::Key::W)}, "leaning up walks");

    controls.touchBegan(2, centreOf(controls, TouchButton::Fire));
    check(controls.takeKeys() == Keys {down(Doom::Key::Ctrl)},
          "fire comes down while the stick is held");
    check(controls.isPressed(TouchButton::Fire), "fire draws pressed");
    check(controls.stickView().held, "the stick draws held");

    controls.touchEnded(2, centreOf(controls, TouchButton::Fire));
    check(controls.takeKeys() == Keys {up(Doom::Key::Ctrl)},
          "lifting fire lets go of fire alone");

    controls.touchMoved(1, offset(rest, 0.0f, radius));
    check(controls.takeKeys() == Keys {up(Doom::Key::W), down(Doom::Key::S)},
          "leaning down swaps forward for back");

    controls.touchMoved(1, offset(rest, 0.0f, radius * 0.35f));
    check(controls.takeKeys().empty(), "back holds through the hysteresis");

    controls.touchEnded(1, rest);
    check(controls.takeKeys() == Keys {up(Doom::Key::S)}, "lifting the stick stops");
};

auto tTurning = test("Port/touchTurnsByStickAndDrag") = []
{
    auto controls = controlsIn(TouchMode::Game);
    auto rest = controls.layout().stickRest;
    auto radius = controls.layout().stickRadius;

    controls.touchBegan(1, rest);
    controls.touchMoved(1, offset(rest, radius * 2.0f, 0.0f));
    controls.advance(0.5);

    auto right = controls.takeTurn();
    check(std::abs(right - TouchControls::stickTurnRate * 0.5f) < 1.0f,
          "a full lean turns at the full rate, clamped at the rim");
    check(controls.takeKeys().empty(), "a sideways lean is no forward key");

    controls.touchMoved(1, offset(rest, -radius * 0.1f, 0.0f));
    controls.advance(0.5);
    check(controls.takeTurn() == 0.0f, "inside the deadzone nothing turns");

    controls.touchMoved(1, offset(rest, -radius, 0.0f));
    controls.advance(0.25);
    check(controls.takeTurn() < 0.0f, "leaning left turns left");
    controls.touchEnded(1, rest);

    auto look = controls.layout().lookZone.center();
    controls.touchBegan(2, look);
    controls.touchMoved(2, offset(look, 10.0f, 0.0f));
    controls.touchMoved(2, offset(look, 25.0f, 30.0f));
    check(std::abs(controls.takeTurn() - 25.0f * TouchControls::lookTurnPerPoint)
              < 0.01f,
          "a drag on the right turns by its horizontal distance");
    controls.touchEnded(2, offset(look, 25.0f, 30.0f));
    check(controls.takeKeys().empty(), "a look drag holds no key");
};

auto tSecondStickFinger = test("Port/touchSecondFingerOnTheLeftLooks") = []
{
    auto controls = controlsIn(TouchMode::Game);
    auto rest = controls.layout().stickRest;

    controls.touchBegan(1, rest);
    controls.touchBegan(2, offset(rest, 10.0f, -10.0f));
    controls.touchMoved(2, offset(rest, 30.0f, -10.0f));

    check(controls.stickView().centre == rest, "the first finger keeps the stick");
    check(std::abs(controls.takeTurn() - 20.0f * TouchControls::lookTurnPerPoint)
              < 0.01f,
          "the second one looks");
};

auto tButtons = test("Port/touchButtonsHoldTheirKeys") = []
{
    auto controls = controlsIn(TouchMode::Game);

    auto tap = [&](TouchButton button)
    {
        controls.touchBegan(7, centreOf(controls, button));
        controls.touchEnded(7, centreOf(controls, button));
        return controls.takeKeys();
    };

    check(tap(TouchButton::Use)
              == Keys {down(Doom::Key::Space), up(Doom::Key::Space)},
          "use is the use key");
    check(tap(TouchButton::Map) == Keys {down(Doom::Key::Tab), up(Doom::Key::Tab)},
          "map is the automap key");
    check(tap(TouchButton::Menu)
              == Keys {down(Doom::Key::Escape), up(Doom::Key::Escape)},
          "menu is escape");

    controls.nextWeapon = [] { return Doom::Key::Digit3; };
    check(tap(TouchButton::Weapon)
              == Keys {down(Doom::Key::Digit3), up(Doom::Key::Digit3)},
          "next weapon presses the number the engine's slots pick");

    check(tap(TouchButton::Run) == Keys {down(Doom::Key::Shift)},
          "run toggles on and stays held");
    check(controls.runEnabled(), "run reads as on");
    check(tap(TouchButton::Run) == Keys {up(Doom::Key::Shift)}, "and off again");

    controls.touchBegan(1, centreOf(controls, TouchButton::Use));
    controls.touchBegan(2, centreOf(controls, TouchButton::Use));
    controls.touchEnded(1, centreOf(controls, TouchButton::Use));
    check(controls.takeKeys() == Keys {down(Doom::Key::Space)},
          "a key two fingers hold stays down until both lift");
    controls.touchEnded(2, centreOf(controls, TouchButton::Use));
    check(controls.takeKeys() == Keys {up(Doom::Key::Space)}, "then it lets go");
};

auto tModeChange = test("Port/touchModeChangeLetsGo") = []
{
    auto controls = controlsIn(TouchMode::Game);
    auto rest = controls.layout().stickRest;
    auto radius = controls.layout().stickRadius;

    controls.touchBegan(1, centreOf(controls, TouchButton::Run));
    controls.touchEnded(1, centreOf(controls, TouchButton::Run));
    controls.touchBegan(2, centreOf(controls, TouchButton::Fire));
    controls.touchBegan(3, rest);
    controls.touchMoved(3, offset(rest, 0.0f, -radius));
    controls.takeKeys();

    controls.setMode(TouchMode::Menu);
    auto released = controls.takeKeys();
    check(released.size() == 3, "every held key comes up");

    for (const auto& action: released)
        check(!action.down, "and only comes up");

    controls.touchMoved(3, offset(rest, 0.0f, radius));
    controls.touchEnded(2, centreOf(controls, TouchButton::Fire));
    controls.touchEnded(3, rest);
    check(controls.takeKeys().empty(),
          "a finger from before the change does nothing in the menu");

    controls.setMode(TouchMode::Game);
    check(controls.takeKeys() == Keys {down(Doom::Key::Shift)},
          "run comes back with the game");
};

auto tMenu = test("Port/touchDrivesTheMenu") = []
{
    auto controls = controlsIn(TouchMode::Menu);
    auto rest = controls.layout().stickRest;
    auto radius = controls.layout().stickRadius;
    auto enter = Keys {down(Doom::Key::Enter), up(Doom::Key::Enter)};

    auto right = controls.layout().lookZone.center();
    controls.touchBegan(1, right);
    controls.touchEnded(1, offset(right, 3.0f, 2.0f));
    check(controls.takeKeys() == enter, "a tap chooses");

    controls.touchBegan(2, rest);
    controls.touchEnded(2, rest);
    check(controls.takeKeys() == enter, "so does a tap on the stick");

    controls.touchBegan(3, rest);
    controls.touchMoved(3, offset(rest, 0.0f, radius));
    check(controls.takeKeys() == Keys {down(Doom::Key::DownArrow)},
          "the stick steps down the menu");

    controls.advance(TouchControls::repeatDelay - 0.01);
    check(controls.takeKeys().empty(), "nothing repeats before the delay");

    controls.advance(0.02 + TouchControls::repeatInterval);
    check(controls.takeKeys()
              == Keys {down(Doom::Key::DownArrow), down(Doom::Key::DownArrow)},
          "then it repeats as a held key does");

    controls.touchMoved(3, offset(rest, -radius, radius * 0.2f));
    check(controls.takeKeys()
              == Keys {up(Doom::Key::DownArrow), down(Doom::Key::LeftArrow)},
          "the axis it leans furthest along wins");

    controls.touchEnded(3, offset(rest, -radius, 0.0f));
    check(controls.takeKeys() == Keys {up(Doom::Key::LeftArrow)},
          "a stick that stepped does not also choose");

    controls.advance(1.0);
    check(controls.takeTurn() == 0.0f, "the menu turns nobody");
};

auto tPromptAndOther = test("Port/touchAnswersPromptsAndSkips") = []
{
    auto prompt = controlsIn(TouchMode::Prompt);
    auto yes = centreOf(prompt, TouchButton::Yes);
    auto no = centreOf(prompt, TouchButton::No);

    prompt.touchBegan(1, landscape.center());
    prompt.touchEnded(1, landscape.center());
    check(prompt.takeKeys().empty(), "a prompt is not answered by a stray tap");

    prompt.touchBegan(1, yes);
    prompt.touchEnded(1, yes);
    check(prompt.takeKeys() == Keys {down(Doom::Key::Y), up(Doom::Key::Y)},
          "yes is y");

    prompt.touchBegan(1, no);
    prompt.touchEnded(1, no);
    check(prompt.takeKeys() == Keys {down(Doom::Key::N), up(Doom::Key::N)},
          "no is n");

    auto other = controlsIn(TouchMode::Other);
    other.touchBegan(4, landscape.center());
    check(other.takeKeys() == Keys {down(Doom::Key::Space)},
          "outside a level a finger holds use, which skips what can be skipped");
    other.touchEnded(4, landscape.center());
    check(other.takeKeys() == Keys {up(Doom::Key::Space)},
          "for as long as it is down");

    other.touchBegan(5, centreOf(other, TouchButton::Menu));
    other.cancelAll();
    check(other.takeKeys() == Keys {down(Doom::Key::Escape), up(Doom::Key::Escape)},
          "cancelling lets go of what was held");
};

auto tWeapons = test("Port/touchNextWeaponCycles") = []
{
    auto owned = eacp::Array<bool, weaponSlotCount> {};
    owned[0] = true;
    owned[1] = true;

    check(nextWeaponKey(owned, 2) == Doom::Key::Digit1, "pistol wraps to the fist");
    check(nextWeaponKey(owned, 1) == Doom::Key::Digit2, "fist goes to the pistol");

    owned[2] = true;
    owned[4] = true;
    check(nextWeaponKey(owned, 3) == Doom::Key::Digit5, "an empty slot is skipped");
    check(nextWeaponKey(owned, 5) == Doom::Key::Digit1, "the last owned wraps");

    auto fistOnly = eacp::Array<bool, weaponSlotCount> {};
    fistOnly[0] = true;
    check(nextWeaponKey(fistOnly, 1) == Doom::Key::Unknown,
          "with only fists there is nothing to change to");
};

auto tOverride = test("Port/touchOverrideParses") = []
{
    check(parseTouchOverride("1") == std::optional {true}, "1 is on");
    check(parseTouchOverride("on") == std::optional {true}, "on is on");
    check(parseTouchOverride("0") == std::optional {false}, "0 is off");
    check(parseTouchOverride("false") == std::optional {false}, "false is off");
    check(!parseTouchOverride("").has_value(), "empty is unset");
    check(!parseTouchOverride("maybe").has_value(), "anything else is unset");
};

auto tLabels = test("Port/touchLabelsRasterize") = []
{
    for (auto button: allTouchButtons)
    {
        auto text = touchButtonLabel(button);
        auto bitmap = rasterizeTouchLabel(text);

        check(bitmap.width % 4 == 0, "rows are whole four bytes");
        check(bitmap.textWidth <= bitmap.width, "the text fits its bitmap");
        check(bitmap.pixels.size() == bitmap.width * bitmap.height,
              "one byte a pixel");

        auto lit = 0;
        auto border = 0;

        for (auto y = 0; y < bitmap.height; ++y)
            for (auto x = 0; x < bitmap.width; ++x)
            {
                auto on = bitmap.pixels[y * bitmap.width + x] != 0;
                auto edge = x == 0 || y == 0 || y == bitmap.height - 1
                            || x >= bitmap.textWidth - 1;

                lit += on ? 1 : 0;
                border += on && edge ? 1 : 0;
            }

        check(border == 0, "the border is blank, so a clamped sampler reads none");

        for (auto i = 0; i < (int) text.size(); ++i)
        {
            auto glyphLit = 0;

            for (auto y = 1; y < bitmap.height - 1; ++y)
                for (auto x = 0; x < 5; ++x)
                    glyphLit +=
                        bitmap.pixels[y * bitmap.width + 1 + i * 6 + x] != 0 ? 1 : 0;

            check(glyphLit > 0, "every letter of every label has a glyph");
        }

        check(lit > 0, "the label drew something");
    }
};

auto tEngineSlots = test("Port/touchReadsTheEnginesWeapons") = []
{
    check(doomSimBoot() != 0, "engine booted headless, no demo queued");
    check(doomSimLoadLevel(1, 1, 2) != 0, "E1M1 loaded");
    check(doomSimStepTic() != 0, "the tic ran");

    check(Engine::playingLevel(), "a loaded level is being played");
    check(!Engine::menuActive(), "with no menu up");
    check(!Engine::menuAwaitsYesNo(), "and no question asked");

    auto slots = Engine::weaponSlots();
    check(slots.current == 2, "a fresh player holds the pistol");
    check(slots.owned[0] && slots.owned[1], "and owns the fist and the pistol");

    for (auto i = 2; i < weaponSlotCount; ++i)
        check(!slots.owned[i], "and nothing else");

    check(nextWeaponKey(slots.owned, slots.current) == Doom::Key::Digit1,
          "so the next weapon is the fist");
};
} // namespace
} // namespace PortTouchTests
