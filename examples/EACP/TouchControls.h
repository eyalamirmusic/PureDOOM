#pragma once

#include <eacp/Core/Geometry/Geometry.h>
#include <eacp/Core/Utils/Containers.h>

#include <DOOM/DOOM.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

// The on-screen controls a phone or a tablet plays with, as data: where each one
// sits, which finger holds what, and the keys and the turn that comes out of it.
// Nothing here draws or touches the engine, so Tests/Port can drive it with
// made-up fingers and read back exactly what DOOM would have been handed;
// TouchOverlay draws it, and View feeds it and drains it (docs/RENDERER.md,
// "Touch controls").
namespace PureDoom
{
using TouchPoint = eacp::Geometry::Point<float>;
using TouchRect = eacp::Geometry::Rectangle<float>;
using TouchInsets = eacp::Geometry::Insets<float>;

// What the screen is doing, which decides what a finger means. Game is a level
// being played; Menu is the menu or a message that any key dismisses; Prompt is
// a message waiting for y or n; Other is everything a key or a tap only skips -
// the attract loop, the intermission, the finale.
enum class TouchMode
{
    Game,
    Menu,
    Prompt,
    Other
};

enum class TouchButton
{
    Fire,
    Use,
    Weapon,
    Run,
    Menu,
    Map,
    Yes,
    No
};

inline constexpr auto touchButtonCount = 8;

inline constexpr eacp::Array<TouchButton, touchButtonCount> allTouchButtons = {
    TouchButton::Fire,
    TouchButton::Use,
    TouchButton::Weapon,
    TouchButton::Run,
    TouchButton::Menu,
    TouchButton::Map,
    TouchButton::Yes,
    TouchButton::No};

TouchRect touchCircleRect(TouchPoint centre, float radius);

std::string_view touchButtonLabel(TouchButton button);
bool isRoundButton(TouchButton button);
bool isTouchButtonShown(TouchButton button, TouchMode mode);

// Where everything goes, in view points. Laid out against the safe area, so a
// notch or a home indicator never sits over a control, and sized off the
// shorter side, so portrait and landscape get controls of the same size.
struct TouchLayout
{
    float unit = 0.0f;

    // The stick floats: a finger anywhere in its zone puts the stick's centre
    // under it. It is drawn at rest here while no finger holds it.
    TouchRect stickZone;
    TouchPoint stickRest;
    float stickRadius = 0.0f;

    // The rest of the screen, where a drag turns the player.
    TouchRect lookZone;

    eacp::Array<TouchRect, touchButtonCount> buttons;

    const TouchRect& rectFor(TouchButton button) const;
};

TouchLayout layoutTouchControls(const TouchRect& bounds,
                                const TouchInsets& safeArea);

// The button under a point, of those this mode shows. A round button answers a
// little outside its circle, because a thumb lands where it lands.
std::optional<TouchButton>
    hitTouchButton(const TouchLayout& layout, TouchMode mode, TouchPoint point);

struct TouchKeyAction
{
    Doom::Key key = Doom::Key::Unknown;
    bool down = false;

    bool operator==(const TouchKeyAction&) const = default;
};

// The weapon a "next weapon" press asks for, as DOOM's own number key: the
// first slot after the current one that is owned, wrapping. Slot 1 (the fist,
// or the chainsaw) is always owned. Unknown when there is nothing to change to.
inline constexpr auto weaponSlotCount = 7;

Doom::Key nextWeaponKey(const eacp::Array<bool, weaponSlotCount>& ownedSlots,
                        int currentSlot);

// 1, 0 or nothing for "on", "off" or "unset" - the PUREDOOM_TOUCH_CONTROLS
// environment variable's and the web page's ?touch= parameter's spelling.
std::optional<bool> parseTouchOverride(std::string_view value);

// The bitmap a label is drawn from: one byte of coverage per pixel, a 5x7
// glyph per character with a column between, and a blank border all round so
// a clamped sampler reads nothing outside it. The width is padded to a whole
// four bytes, which is what a texture row is uploaded in.
struct TouchLabelBitmap
{
    int width = 0;
    int height = 0;

    // The part of the bitmap the text covers, border included: where the
    // padding starts is not text.
    int textWidth = 0;
    eacp::Vector<std::uint8_t> pixels;
};

TouchLabelBitmap rasterizeTouchLabel(std::string_view text);

// The stick as it is drawn: where its base is and where the knob is.
struct TouchStickView
{
    TouchPoint centre;
    TouchPoint knob;
    bool held = false;
};

class TouchControls
{
public:
    // The engine's weapon state when a "next weapon" press needs it; the View
    // answers from Engine::weaponSlots.
    std::function<Doom::Key()> nextWeapon = [] { return Doom::Key::Unknown; };

    void setLayout(const TouchRect& bounds, const TouchInsets& safeArea);

    // A change lets go of every key the controls hold and forgets the fingers
    // that are down, which keep nothing until they lift: a finger that opened
    // the menu by its button must not go on to choose in it.
    void setMode(TouchMode modeToUse);

    void touchBegan(int id, TouchPoint pos);
    void touchMoved(int id, TouchPoint pos);
    void touchEnded(int id, TouchPoint pos);

    // Lifts every finger and lets go of every key, as a lost window would.
    void cancelAll();

    // The stick's continuous part: its turn in the game and its repeat in the
    // menu. Once a display refresh, with the time since the last.
    void advance(double seconds);

    // What has come out since the last take. The turn is in DOOM's mouse units,
    // which is what View hands the engine once a tic (View::flushMouse).
    eacp::Vector<TouchKeyAction> takeKeys();
    float takeTurn();

    TouchMode mode() const { return currentMode; }
    const TouchLayout& layout() const { return currentLayout; }
    bool isPressed(TouchButton button) const;
    bool runEnabled() const { return runOn; }
    TouchStickView stickView() const;

    // How far a held stick must lean before it counts, and the hysteresis below
    // which a key it is holding lets go.
    static constexpr float stickPress = 0.4f;
    static constexpr float stickRelease = 0.3f;
    static constexpr float turnDeadzone = 0.15f;

    // Mouse units a second at full lean (8192 a full turn at the default
    // sensitivity), and per point of a look drag.
    static constexpr float stickTurnRate = 3600.0f;
    static constexpr float lookTurnPerPoint = 6.0f;

    // The menu's arrows repeat as a held key's do.
    static constexpr double repeatDelay = 0.4;
    static constexpr double repeatInterval = 0.12;

private:
    enum class Role
    {
        Inert,
        Stick,
        Look,
        Button,
        Tap
    };

    struct Finger
    {
        int id = 0;
        Role role = Role::Inert;
        TouchPoint down;
        TouchPoint last;
        TouchButton button = TouchButton::Fire;
        Doom::Key key = Doom::Key::Unknown;
        bool moved = false;
    };

    Finger* find(int id);
    void begin(Finger& finger);
    void beginButton(Finger& finger, TouchButton button);
    void end(Finger& finger);

    void press(Doom::Key key);
    void release(Doom::Key key);
    void releaseAll();

    TouchPoint stickLean(const Finger& finger) const;
    void updateStick(Finger& finger);
    void updateGameStick(TouchPoint lean);
    void updateMenuStick(TouchPoint lean);
    void setHeld(Doom::Key& slot, Doom::Key key);

    TouchMode currentMode = TouchMode::Other;
    TouchLayout currentLayout;
    eacp::Vector<Finger> fingers;
    eacp::Vector<Doom::Key> held;
    eacp::Vector<TouchKeyAction> pending;

    float turn = 0.0f;
    bool runOn = false;

    // The stick's keys: what forward and back, and the menu's arrow, hold now.
    Doom::Key stickForward = Doom::Key::Unknown;
    Doom::Key stickArrow = Doom::Key::Unknown;
    double arrowHeldFor = 0.0;
    double nextRepeat = 0.0;
};
} // namespace PureDoom
