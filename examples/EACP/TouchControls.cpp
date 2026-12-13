#include "TouchControls.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace PureDoom
{
namespace
{
constexpr auto glyphWidth = 5;
constexpr auto glyphHeight = 7;
constexpr auto glyphAdvance = glyphWidth + 1;

struct Glyph
{
    char character = ' ';
    eacp::Array<std::uint8_t, glyphHeight> rows;
};

// Only the letters the labels spell, five columns to a row, high bit leftmost.
constexpr eacp::Array<Glyph, 13> glyphs = {
    Glyph {'A', {0x0e, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11}},
    Glyph {'E', {0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x1f}},
    Glyph {'F', {0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x10}},
    Glyph {'I', {0x1f, 0x04, 0x04, 0x04, 0x04, 0x04, 0x1f}},
    Glyph {'M', {0x11, 0x1b, 0x15, 0x15, 0x11, 0x11, 0x11}},
    Glyph {'N', {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}},
    Glyph {'O', {0x0e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e}},
    Glyph {'P', {0x1e, 0x11, 0x11, 0x1e, 0x10, 0x10, 0x10}},
    Glyph {'R', {0x1e, 0x11, 0x11, 0x1e, 0x14, 0x12, 0x11}},
    Glyph {'S', {0x0f, 0x10, 0x10, 0x0e, 0x01, 0x01, 0x1e}},
    Glyph {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e}},
    Glyph {'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0a}},
    Glyph {'Y', {0x11, 0x11, 0x0a, 0x04, 0x04, 0x04, 0x04}},
};

const Glyph* glyphFor(char character)
{
    for (const auto& glyph: glyphs)
        if (glyph.character == character)
            return &glyph;

    return nullptr;
}

constexpr eacp::Array<Doom::Key, weaponSlotCount> weaponKeys = {Doom::Key::Digit1,
                                                                Doom::Key::Digit2,
                                                                Doom::Key::Digit3,
                                                                Doom::Key::Digit4,
                                                                Doom::Key::Digit5,
                                                                Doom::Key::Digit6,
                                                                Doom::Key::Digit7};

int buttonIndex(TouchButton button)
{
    for (auto i = 0; i < touchButtonCount; ++i)
        if (allTouchButtons[i] == button)
            return i;

    return 0;
}

float pointDistance(TouchPoint a, TouchPoint b)
{
    return std::hypot(a.x - b.x, a.y - b.y);
}
} // namespace

TouchRect touchCircleRect(TouchPoint centre, float radius)
{
    return {centre.x - radius, centre.y - radius, radius * 2.0f, radius * 2.0f};
}

std::string_view touchButtonLabel(TouchButton button)
{
    switch (button)
    {
        case TouchButton::Fire:
            return "FIRE";
        case TouchButton::Use:
            return "USE";
        case TouchButton::Weapon:
            return "WPN";
        case TouchButton::Run:
            return "RUN";
        case TouchButton::Menu:
            return "MENU";
        case TouchButton::Map:
            return "MAP";
        case TouchButton::Yes:
            return "YES";
        case TouchButton::No:
            return "NO";
    }

    return {};
}

bool isRoundButton(TouchButton button)
{
    switch (button)
    {
        case TouchButton::Fire:
        case TouchButton::Use:
        case TouchButton::Weapon:
        case TouchButton::Run:
            return true;
        case TouchButton::Menu:
        case TouchButton::Map:
        case TouchButton::Yes:
        case TouchButton::No:
            return false;
    }

    return false;
}

bool isTouchButtonShown(TouchButton button, TouchMode mode)
{
    switch (button)
    {
        case TouchButton::Fire:
        case TouchButton::Use:
        case TouchButton::Weapon:
        case TouchButton::Run:
        case TouchButton::Map:
            return mode == TouchMode::Game;
        case TouchButton::Menu:
            return mode != TouchMode::Prompt;
        case TouchButton::Yes:
        case TouchButton::No:
            return mode == TouchMode::Prompt;
    }

    return false;
}

const TouchRect& TouchLayout::rectFor(TouchButton button) const
{
    return buttons[buttonIndex(button)];
}

TouchLayout layoutTouchControls(const TouchRect& bounds, const TouchInsets& safeArea)
{
    auto area = bounds.inset(safeArea);
    auto unit = std::clamp(std::min(area.w, area.h) * 0.12f, 36.0f, 72.0f);
    auto margin = unit * 0.4f;

    auto layout = TouchLayout {};
    layout.unit = unit;

    auto set = [&](TouchButton button, const TouchRect& rect)
    { layout.buttons[buttonIndex(button)] = rect; };

    // The thumb's cluster, around the button it rests on most.
    auto fireRadius = unit * 0.85f;
    auto smallRadius = unit * 0.6f;
    auto reach = fireRadius + smallRadius + unit * 0.25f;
    auto fire = TouchPoint {area.right() - margin - fireRadius,
                            area.bottom() - margin - fireRadius};

    set(TouchButton::Fire, touchCircleRect(fire, fireRadius));
    set(TouchButton::Use, touchCircleRect({fire.x - reach, fire.y}, smallRadius));
    set(TouchButton::Weapon, touchCircleRect({fire.x, fire.y - reach}, smallRadius));
    set(TouchButton::Run,
        touchCircleRect({fire.x - reach * 0.75f, fire.y - reach * 0.75f},
                        smallRadius));

    auto pillWidth = unit * 1.6f;
    auto pillHeight = unit * 0.7f;

    set(TouchButton::Menu,
        {area.x + margin, area.y + margin, pillWidth, pillHeight});
    set(TouchButton::Map,
        {area.right() - margin - pillWidth, area.y + margin, pillWidth, pillHeight});

    auto answerWidth = unit * 2.0f;
    auto answerHeight = unit * 0.9f;
    auto answerY = area.y + area.h * 0.7f;
    auto middle = area.center().x;

    set(TouchButton::Yes,
        {middle - unit * 0.25f - answerWidth, answerY, answerWidth, answerHeight});
    set(TouchButton::No,
        {middle + unit * 0.25f, answerY, answerWidth, answerHeight});

    layout.stickRadius = unit * 1.1f;
    layout.stickRest = {area.x + margin + layout.stickRadius,
                        area.bottom() - margin - layout.stickRadius};

    // Below the strip the two small buttons sit in, the screen splits down the
    // middle: the stick's half and the look's.
    auto playTop = std::min(area.y + margin * 2.0f + pillHeight, bounds.bottom());
    auto split = bounds.center().x;

    layout.stickZone = {
        bounds.x, playTop, split - bounds.x, bounds.bottom() - playTop};
    layout.lookZone = {
        split, playTop, bounds.right() - split, bounds.bottom() - playTop};

    return layout;
}

std::optional<TouchButton>
    hitTouchButton(const TouchLayout& layout, TouchMode mode, TouchPoint point)
{
    for (auto button: allTouchButtons)
    {
        if (!isTouchButtonShown(button, mode))
            continue;

        const auto& rect = layout.rectFor(button);

        if (isRoundButton(button))
        {
            if (pointDistance(point, rect.center()) <= rect.w * 0.5f * 1.2f)
                return button;
        }
        else if (rect.inset(-layout.unit * 0.15f).contains(point))
            return button;
    }

    return std::nullopt;
}

Doom::Key nextWeaponKey(const eacp::Array<bool, weaponSlotCount>& ownedSlots,
                        int currentSlot)
{
    if (currentSlot < 1 || currentSlot > weaponSlotCount)
        currentSlot = 1;

    for (auto step = 1; step < weaponSlotCount; ++step)
    {
        auto slot = (currentSlot - 1 + step) % weaponSlotCount;

        if (slot == 0 || ownedSlots[slot])
            return weaponKeys[slot];
    }

    return Doom::Key::Unknown;
}

std::optional<bool> parseTouchOverride(std::string_view value)
{
    if (value == "1" || value == "on" || value == "true" || value == "yes")
        return true;

    if (value == "0" || value == "off" || value == "false" || value == "no")
        return false;

    return std::nullopt;
}

TouchLabelBitmap rasterizeTouchLabel(std::string_view text)
{
    auto bitmap = TouchLabelBitmap {};
    bitmap.textWidth = 1 + (int) text.size() * glyphAdvance;
    bitmap.width = (bitmap.textWidth + 3) / 4 * 4;
    bitmap.height = glyphHeight + 2;
    bitmap.pixels.resize(bitmap.width * bitmap.height);

    for (auto i = 0; i < (int) text.size(); ++i)
    {
        const auto* glyph = glyphFor(text[(std::size_t) i]);

        if (glyph == nullptr)
            continue;

        for (auto row = 0; row < glyphHeight; ++row)
            for (auto column = 0; column < glyphWidth; ++column)
            {
                auto bits = (int) glyph->rows[row];

                if (((bits >> (glyphWidth - 1 - column)) & 1) == 0)
                    continue;

                auto x = 1 + i * glyphAdvance + column;
                auto y = 1 + row;
                bitmap.pixels[y * bitmap.width + x] = 255;
            }
    }

    return bitmap;
}

void TouchControls::setLayout(const TouchRect& bounds, const TouchInsets& safeArea)
{
    currentLayout = layoutTouchControls(bounds, safeArea);
}

void TouchControls::setMode(TouchMode modeToUse)
{
    if (modeToUse == currentMode)
        return;

    releaseAll();

    for (auto& finger: fingers)
        finger.role = Role::Inert;

    currentMode = modeToUse;

    if (currentMode == TouchMode::Game && runOn)
        press(Doom::Key::Shift);
}

void TouchControls::touchBegan(int id, TouchPoint pos)
{
    if (auto* stale = find(id))
        touchEnded(id, stale->last);

    auto& finger = fingers.add(Finger {});
    finger.id = id;
    finger.down = pos;
    finger.last = pos;
    begin(finger);
}

void TouchControls::touchMoved(int id, TouchPoint pos)
{
    auto* finger = find(id);

    if (finger == nullptr)
        return;

    auto previous = finger->last;
    finger->last = pos;

    if (pointDistance(pos, finger->down) > currentLayout.unit * 0.3f)
        finger->moved = true;

    switch (finger->role)
    {
        case Role::Stick:
            updateStick(*finger);
            return;
        case Role::Look:
            turn += (pos.x - previous.x) * lookTurnPerPoint;
            return;
        case Role::Inert:
        case Role::Button:
        case Role::Tap:
            return;
    }
}

void TouchControls::touchEnded(int id, TouchPoint pos)
{
    touchMoved(id, pos);

    for (auto i = 0; i < fingers.size(); ++i)
    {
        if (fingers[i].id != id)
            continue;

        auto finger = fingers[i];
        fingers.removeAt(i);
        end(finger);
        return;
    }
}

void TouchControls::cancelAll()
{
    releaseAll();
    fingers.clear();

    if (currentMode == TouchMode::Game && runOn)
        press(Doom::Key::Shift);
}

void TouchControls::advance(double seconds)
{
    if (stickArrow != Doom::Key::Unknown)
    {
        arrowHeldFor += seconds;

        while (arrowHeldFor >= nextRepeat)
        {
            pending.add({stickArrow, true});
            nextRepeat += repeatInterval;
        }
    }

    if (currentMode != TouchMode::Game)
        return;

    for (const auto& finger: fingers)
    {
        if (finger.role != Role::Stick)
            continue;

        auto lean = stickLean(finger).x;
        auto amount = std::abs(lean);

        if (amount <= turnDeadzone)
            return;

        // Squared past the deadzone: fine aim near the middle, a quick turn at
        // the rim.
        auto scaled = (amount - turnDeadzone) / (1.0f - turnDeadzone);
        auto sign = lean < 0.0f ? -1.0f : 1.0f;

        turn += sign * scaled * scaled * stickTurnRate * (float) seconds;
        return;
    }
}

eacp::Vector<TouchKeyAction> TouchControls::takeKeys()
{
    auto out = pending;
    pending.clear();
    return out;
}

float TouchControls::takeTurn()
{
    auto out = turn;
    turn = 0.0f;
    return out;
}

bool TouchControls::isPressed(TouchButton button) const
{
    for (const auto& finger: fingers)
        if (finger.role == Role::Button && finger.button == button)
            return true;

    return false;
}

TouchStickView TouchControls::stickView() const
{
    for (const auto& finger: fingers)
    {
        if (finger.role != Role::Stick)
            continue;

        auto lean = stickLean(finger);
        auto radius = currentLayout.stickRadius;

        return {finger.down,
                {finger.down.x + lean.x * radius, finger.down.y + lean.y * radius},
                true};
    }

    return {currentLayout.stickRest, currentLayout.stickRest, false};
}

TouchControls::Finger* TouchControls::find(int id)
{
    for (auto& finger: fingers)
        if (finger.id == id)
            return &finger;

    return nullptr;
}

void TouchControls::begin(Finger& finger)
{
    if (auto button = hitTouchButton(currentLayout, currentMode, finger.down))
    {
        beginButton(finger, *button);
        return;
    }

    auto stickFree = !stickView().held;
    auto inStickZone = currentLayout.stickZone.contains(finger.down);

    switch (currentMode)
    {
        case TouchMode::Game:
            finger.role = inStickZone && stickFree ? Role::Stick : Role::Look;
            return;

        case TouchMode::Menu:
            finger.role = inStickZone && stickFree ? Role::Stick : Role::Tap;
            return;

        case TouchMode::Prompt:
            finger.role = Role::Inert;
            return;

        // Space rather than Enter: the attract loop opens the menu on any key,
        // but the intermission and the finale read only fire and use, off the
        // tic's command - which is also why it is held for as long as the
        // finger is down rather than tapped.
        case TouchMode::Other:
            finger.role = Role::Tap;
            finger.key = Doom::Key::Space;
            press(finger.key);
            return;
    }
}

void TouchControls::beginButton(Finger& finger, TouchButton button)
{
    finger.role = Role::Button;
    finger.button = button;

    switch (button)
    {
        case TouchButton::Fire:
            finger.key = Doom::Key::Ctrl;
            break;
        case TouchButton::Use:
            finger.key = Doom::Key::Space;
            break;
        case TouchButton::Weapon:
            finger.key = nextWeapon();
            break;
        case TouchButton::Menu:
            finger.key = Doom::Key::Escape;
            break;
        case TouchButton::Map:
            finger.key = Doom::Key::Tab;
            break;
        case TouchButton::Yes:
            finger.key = Doom::Key::Y;
            break;
        case TouchButton::No:
            finger.key = Doom::Key::N;
            break;
        case TouchButton::Run:
            runOn = !runOn;

            if (runOn)
                press(Doom::Key::Shift);
            else
                release(Doom::Key::Shift);

            return;
    }

    if (finger.key != Doom::Key::Unknown)
        press(finger.key);
}

void TouchControls::end(Finger& finger)
{
    switch (finger.role)
    {
        case Role::Inert:
        case Role::Look:
            return;

        case Role::Stick:
            setHeld(stickForward, Doom::Key::Unknown);
            setHeld(stickArrow, Doom::Key::Unknown);

            if (currentMode == TouchMode::Menu && !finger.moved)
            {
                pending.add({Doom::Key::Enter, true});
                pending.add({Doom::Key::Enter, false});
            }

            return;

        case Role::Tap:
            if (currentMode == TouchMode::Menu && !finger.moved)
            {
                pending.add({Doom::Key::Enter, true});
                pending.add({Doom::Key::Enter, false});
            }

            break;

        case Role::Button:
            break;
    }

    if (finger.key == Doom::Key::Unknown)
        return;

    for (const auto& other: fingers)
        if (other.role != Role::Inert && other.key == finger.key)
            return;

    release(finger.key);
}

void TouchControls::press(Doom::Key key)
{
    if (held.contains(key))
        return;

    held.add(key);
    pending.add({key, true});
}

void TouchControls::release(Doom::Key key)
{
    if (held.removeAllMatches(key) == 0)
        return;

    pending.add({key, false});
}

void TouchControls::releaseAll()
{
    for (auto key: held)
        pending.add({key, false});

    held.clear();
    stickForward = Doom::Key::Unknown;
    stickArrow = Doom::Key::Unknown;
}

TouchPoint TouchControls::stickLean(const Finger& finger) const
{
    auto radius = std::max(currentLayout.stickRadius, 1.0f);
    auto x = (finger.last.x - finger.down.x) / radius;
    auto y = (finger.last.y - finger.down.y) / radius;
    auto length = std::hypot(x, y);

    if (length > 1.0f)
    {
        x /= length;
        y /= length;
    }

    return {x, y};
}

void TouchControls::updateStick(Finger& finger)
{
    auto lean = stickLean(finger);

    switch (currentMode)
    {
        case TouchMode::Game:
            updateGameStick(lean);
            return;
        case TouchMode::Menu:
            updateMenuStick(lean);
            return;
        case TouchMode::Prompt:
        case TouchMode::Other:
            return;
    }
}

// Forward and back are W and S, which configureDefaults binds them to; the turn
// is analog, through advance.
void TouchControls::updateGameStick(TouchPoint lean)
{
    auto threshold = [this](Doom::Key key)
    { return stickForward == key ? stickRelease : stickPress; };

    auto want = Doom::Key::Unknown;

    if (-lean.y >= threshold(Doom::Key::W))
        want = Doom::Key::W;
    else if (lean.y >= threshold(Doom::Key::S))
        want = Doom::Key::S;

    setHeld(stickForward, want);
}

// The menu's own keys, on whichever axis the stick leans furthest along.
void TouchControls::updateMenuStick(TouchPoint lean)
{
    struct Direction
    {
        Doom::Key key;
        float amount;
    };

    auto directions = std::array {Direction {Doom::Key::UpArrow, -lean.y},
                                  Direction {Doom::Key::DownArrow, lean.y},
                                  Direction {Doom::Key::LeftArrow, -lean.x},
                                  Direction {Doom::Key::RightArrow, lean.x}};

    auto want = Doom::Key::Unknown;
    auto furthest = 0.0f;

    for (const auto& direction: directions)
    {
        auto threshold = stickArrow == direction.key ? stickRelease : stickPress;

        if (direction.amount >= threshold && direction.amount > furthest)
        {
            want = direction.key;
            furthest = direction.amount;
        }
    }

    if (want == stickArrow)
        return;

    setHeld(stickArrow, want);
    arrowHeldFor = 0.0;
    nextRepeat = repeatDelay;
}

void TouchControls::setHeld(Doom::Key& slot, Doom::Key key)
{
    if (slot == key)
        return;

    if (slot != Doom::Key::Unknown)
        release(slot);

    slot = key;

    if (key != Doom::Key::Unknown)
        press(key);
}
} // namespace PureDoom
