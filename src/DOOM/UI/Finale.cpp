// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// $Id:$
//
// Copyright (C) 1993-1996 by id Software, Inc.
//
// This source is available for distribution and/or modification
// only under the terms of the DOOM Source Code License as
// published by id Software. All rights reserved.
//
// The source is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// FITNESS FOR A PARTICULAR PURPOSE. See the DOOM Source Code License
// for more details.
//
// $Log:$
//
// DESCRIPTION:
//        Game completion, final screen animation.
//
//-----------------------------------------------------------------------------

// Rewritten out of vanilla f_finale into namespace Doom.
//
// The end-of-episode finale: the scrolling text screen, the character cast call,
// and the DOOM II bunny scroll. The finale's runtime state is a FinaleState
// owned by the Engine (UI/FinaleState.h), reached through a hoisted local per
// function; the two externs below are other subsystems' globals. It has its own
// frame golden now (Tests/Goldens/finale.frames, via Tests/FinaleReplay.h - no
// demo reaches a finale, so nothing else covers this file).

#include "../Host/Platform.h"
#include "../Host/Text.h"

#include "../Game/MapSpawns.h"
#include "../Game/Strings.h" // Data.
#include "Hud.h"
#include "../Math/Swap.h" // Functions.
#include "../Game/SoundData.h" // Data.
#include "../Game/GameFlow.h"
#include "../Game/GameSession.h"
#include "../Game/GameVersion.h"
#include "../Game/OverlayState.h"
#include "../Game/PlayerState.h"
#include "../Game/RefreshFlags.h"
#include "../Render/GraphicsData.h"
#include "../Wad/WadFile.h"

#include "Finale.h"
#include "FinaleState.h"
#include "HudFont.h"

#include "../Render/Video.h"
#include "../Containers.h"

// Other subsystems' globals/functions this file reads.
#include "../Game/Sound.h"

#include <algorithm>
namespace Doom
{
void drawPatchFlipped(int x, int y, int scrn, Patch* patch); // v_video

constexpr int TEXTSPEED = 3;
constexpr int TEXTWAIT = 250;

struct CastInfo
{
    std::string_view name;
    MobjType type = MobjType::Player;
};

// The finale's runtime state lives on the Engine (UI/FinaleState.h, moved by the
// file-scope-statics sweep - REFACTOR.md, Step 5). It used to be reached through file-scope
// `static T& x = finaleState().x;` reference aliases until the file-local-alias sweep (REFACTOR.md,
// Step 9 strand (a)) retired them; every function below reaches finaleState() through a hoisted
// local instead (or inline where a function touches it exactly once). The immutable reference data -
// the per-ending text pointers and the castorder[] cast list - stays file-local: it is fixed
// constants, not per-run state, and never moved onto FinaleState.

std::string_view e1text = E1TEXT;
std::string_view e2text = E2TEXT;
std::string_view e3text = E3TEXT;
std::string_view e4text = E4TEXT;

std::string_view c1text = C1TEXT;
std::string_view c2text = C2TEXT;
std::string_view c3text = C3TEXT;
std::string_view c4text = C4TEXT;
std::string_view c5text = C5TEXT;
std::string_view c6text = C6TEXT;

// The Plutonia (P*TEXT) and TNT (T*TEXT) ending texts have no table here:
// startFinale below selects on GameMode, which names no Final Doom mission, so
// nothing could ever have read them. The string constants stay in
// Game/StringsEnglish.h with the rest of the text resources.

Array<CastInfo, 18> castorder = {{CC_ZOMBIE, MobjType::Possessed},
                                 {CC_SHOTGUN, MobjType::Shotguy},
                                 {CC_HEAVY, MobjType::Chainguy},
                                 {CC_IMP, MobjType::Troop},
                                 {CC_DEMON, MobjType::Sergeant},
                                 {CC_LOST, MobjType::Skull},
                                 {CC_CACO, MobjType::Head},
                                 {CC_HELL, MobjType::Knight},
                                 {CC_BARON, MobjType::Bruiser},
                                 {CC_ARACH, MobjType::Baby},
                                 {CC_PAIN, MobjType::Pain},
                                 {CC_REVEN, MobjType::Undead},
                                 {CC_MANCU, MobjType::Fatso},
                                 {CC_ARCH, MobjType::Vile},
                                 {CC_SPIDER, MobjType::Spider},
                                 {CC_CYBER, MobjType::Cyborg},
                                 {CC_HERO, MobjType::Player},

                                 {{}, static_cast<MobjType>(0)}};

//
// startCast
//

void startCast();
bool castResponder(Event& ev);
void castDrawer();

//
// startFinale
//
void startFinale()
{
    auto& flow = gameFlow();
    auto& fin = finaleState();

    flow.gameaction = GameAction::Nothing;
    flow.gamestate = GameState::Finale;
    refreshFlags().viewactive = false;
    overlayState().automapactive = false;

    // Okay - IWAD dependend stuff.
    // This has been changed severly, and
    //  some stuff might have changed in the process.
    switch (gameVersion().gamemode)
    {
        // DOOM 1 - E1, E3 or E4, but each nine missions
        case GameMode::Shareware:
        case GameMode::Registered:
        case GameMode::Retail:
        {
            changeMusic(MusicEnum::Victor, true);

            switch (gameSession().gameepisode)
            {
                case 1:
                    fin.finaleflat = "FLOOR4_8";
                    fin.finaletext = e1text;
                    break;
                case 2:
                    fin.finaleflat = "SFLR6_1";
                    fin.finaletext = e2text;
                    break;
                case 3:
                    fin.finaleflat = "MFLR8_4";
                    fin.finaletext = e3text;
                    break;
                case 4:
                    fin.finaleflat = "MFLR8_3";
                    fin.finaletext = e4text;
                    break;
                default:
                    // Ouch.
                    break;
            }
            break;
        }

        // DOOM II and missions packs with E1, M34
        case GameMode::Commercial:
        {
            changeMusic(MusicEnum::ReadM, true);

            switch (gameSession().gamemap)
            {
                case 6:
                    fin.finaleflat = "SLIME16";
                    fin.finaletext = c1text;
                    break;
                case 11:
                    fin.finaleflat = "RROCK14";
                    fin.finaletext = c2text;
                    break;
                case 20:
                    fin.finaleflat = "RROCK07";
                    fin.finaletext = c3text;
                    break;
                case 30:
                    fin.finaleflat = "RROCK17";
                    fin.finaletext = c4text;
                    break;
                case 15:
                    fin.finaleflat = "RROCK13";
                    fin.finaletext = c5text;
                    break;
                case 31:
                    fin.finaleflat = "RROCK19";
                    fin.finaletext = c6text;
                    break;
                default:
                    // Ouch.
                    break;
            }
            break;
        }

        // Indeterminate.
        case GameMode::Indetermined:
            changeMusic(MusicEnum::ReadM, true);
            fin.finaleflat = "F_SKY1"; // Not used anywhere else.
            fin.finaletext = c1text; // FIXME - other text, music?
            break;
    }

    fin.finalestage = 0;
    fin.finalecount = 0;
}

bool finaleResponder(Event& event)
{
    if (finaleState().finalestage == 2)
        return castResponder(event);

    return false;
}

//
// finaleTicker
//
void finaleTicker()
{
    const auto& version = gameVersion();
    const auto& players_ = playerState();
    auto& fin = finaleState();

    // check for skipping
    if ((version.gamemode == GameMode::Commercial) && (fin.finalecount > 50))
    {
        // go on to the next level
        auto anyPressed = false;
        for (const auto& player: players_.players)
            if (player.cmd.buttons)
            {
                anyPressed = true;
                break;
            }

        if (anyPressed)
        {
            if (gameSession().gamemap == 30)
                startCast();
            else
                gameFlow().gameaction = GameAction::WorldDone;
        }
    }

    // advance animation
    fin.finalecount++;

    if (fin.finalestage == 2)
    {
        castTicker();
        return;
    }

    if (version.gamemode == GameMode::Commercial)
        return;

    if (!fin.finalestage
        && fin.finalecount
               > static_cast<int>(fin.finaletext.size()) * TEXTSPEED + TEXTWAIT)
    {
        fin.finalecount = 0;
        fin.finalestage = 1;
        gameFlow().wipegamestate = GS_FORCE_WIPE;
        if (gameSession().gameepisode == 3)
            startMusic(MusicEnum::Bunny);
    }
}

//
// textWrite
//
void textWrite()
{
    auto& font = hudFont();
    auto& fin = finaleState();

    // erase the entire screen to a tiled background
    auto* src = static_cast<byte*>(cacheLumpName(fin.finaleflat));
    auto* dest = videoState().screens[0];

    for (auto y = 0; y < SCREENHEIGHT; y++)
    {
        for (auto x = 0; x < SCREENWIDTH / 64; x++)
        {
            doom_memcpy(dest, src + ((y & 63) << 6), 64);
            dest += 64;
        }
        if (SCREENWIDTH & 63)
        {
            doom_memcpy(dest, src + ((y & 63) << 6), SCREENWIDTH & 63);
            dest += (SCREENWIDTH & 63);
        }
    }

    markRect({0, 0}, {SCREENWIDTH, SCREENHEIGHT});

    // draw some of the text onto the screen
    auto cx = 10;
    auto cy = 10;
    auto text = fin.finaletext;
    std::size_t position = 0;

    auto count = (fin.finalecount - 10) / TEXTSPEED;
    if (count < 0)
        count = 0;
    for (; count; count--)
    {
        if (position == text.size())
            break;
        auto character = text[position++];
        if (character == '\n')
        {
            cx = 10;
            cy += 11;
            continue;
        }

        // `>` where UI/Menu.cpp writes `>=`, so c == HU_FONTSIZE indexes one past
        // the 63-entry font. Preserved, not fixed: both spellings are vanilla's own
        // (f_finale.c and m_misc.c use `>`, m_menu.c `>=`), and this file has three
        // of them. Only a backtick reaches it - toUpper leaves '`' alone and it sits
        // at HU_FONTSTART + 63 - and no finale text contains one. See REFACTOR.md's
        // preserved defects, which also says why this one is worth more attention
        // than vanilla's: hu_font is an Array, so the day a caller does pass user
        // text through here, Windows Debug asserts where 1993 drew a garbage glyph.
        //
        // An int, as in castPrint below: written back into a char, the `c < 0` half
        // of the test depended on char's signedness, and was dead code wherever
        // char is unsigned.
        auto c = toUpper(character) - HU_FONTSTART;
        if (c < 0 || c > HU_FONTSIZE)
        {
            cx += 4;
            continue;
        }

        auto w = littleEndian(font.hu_font[c]->width);
        if (cx + w > SCREENWIDTH)
            break;
        drawPatch({cx, cy}, 0, font.hu_font[c]);
        cx += w;
    }
}

//
// Final DOOM 2 animation
// Casting by id Software.
//   in order of appearance
//
void startCast()
{
    auto& fin = finaleState();

    gameFlow().wipegamestate = GS_FORCE_WIPE;
    fin.castnum = 0;
    fin.caststate = &states()[toIndex(
        mobjinfo()[toIndex(castorder[fin.castnum].type)].seestate)];
    fin.casttics = fin.caststate->tics;
    fin.castdeath = false;
    fin.finalestage = 2;
    fin.castframes = 0;
    fin.castonmelee = 0;
    fin.castattacking = false;
    changeMusic(MusicEnum::Evil, true);
}

//
// castTicker
//
void castTicker()
{
    auto& fin = finaleState();

    StateNum st;
    SfxEnum sfx;

    if (--fin.casttics > 0)
        return; // not time to change state yet

    // Stop attacking: return to the see frame with the attack cleared. Vanilla
    // reached this body by label from two places, so it is a lambda now.
    auto stopAttack = [&]
    {
        fin.castattacking = false;
        fin.castframes = 0;
        fin.caststate = &states()[toIndex(
            mobjinfo()[toIndex(castorder[fin.castnum].type)].seestate)];
    };

    // Set the tics for the state now on screen; a -1 rest frame becomes 15. Every
    // path ends on this tail, including the gross hack's early return below.
    auto setCastTics = [&]
    {
        fin.casttics = fin.caststate->tics;
        if (fin.casttics == -1)
            fin.casttics = 15;
    };

    if (fin.caststate->tics == -1 || fin.caststate->nextstate == StateNum::Null)
    {
        // switch from deathstate to next monster
        fin.castnum++;
        fin.castdeath = false;
        if (castorder[fin.castnum].name.empty())
            fin.castnum = 0;
        if (mobjinfo()[toIndex(castorder[fin.castnum].type)].seesound
            != SfxEnum::None)
            startSound(nullptr,
                       mobjinfo()[toIndex(castorder[fin.castnum].type)].seesound);
        fin.caststate = &states()[toIndex(
            mobjinfo()[toIndex(castorder[fin.castnum].type)].seestate)];
        fin.castframes = 0;
    }
    else
    {
        // just advance to next state in animation
        if (fin.caststate == &states()[toIndex(StateNum::PlayAtk1)])
        {
            // Oh, gross hack! The player's attack frame has no natural end, so
            // stop attacking rather than advance it, then finish the tic.
            stopAttack();
            setCastTics();
            return;
        }
        st = fin.caststate->nextstate;
        fin.caststate = &states()[toIndex(st)];
        fin.castframes++;

        // sound hacks....
        switch (st)
        {
            case StateNum::PlayAtk1:
                sfx = SfxEnum::Dshtgn;
                break;
            case StateNum::PossAtk2:
                sfx = SfxEnum::Pistol;
                break;
            case StateNum::SposAtk2:
                sfx = SfxEnum::Shotgn;
                break;
            case StateNum::VileAtk2:
                sfx = SfxEnum::Vilatk;
                break;
            case StateNum::SkelFist2:
                sfx = SfxEnum::Skeswg;
                break;
            case StateNum::SkelFist4:
                sfx = SfxEnum::Skepch;
                break;
            case StateNum::SkelMiss2:
                sfx = SfxEnum::Skeatk;
                break;
            case StateNum::FattAtk8:
            case StateNum::FattAtk5:
            case StateNum::FattAtk2:
                sfx = SfxEnum::Firsht;
                break;
            case StateNum::CposAtk2:
            case StateNum::CposAtk3:
            case StateNum::CposAtk4:
                sfx = SfxEnum::Shotgn;
                break;
            case StateNum::TrooAtk3:
                sfx = SfxEnum::Claw;
                break;
            case StateNum::SargAtk2:
                sfx = SfxEnum::Sgtatk;
                break;
            case StateNum::BossAtk2:
            case StateNum::Bos2Atk2:
            case StateNum::HeadAtk2:
                sfx = SfxEnum::Firsht;
                break;
            case StateNum::SkullAtk2:
                sfx = SfxEnum::Sklatk;
                break;
            case StateNum::SpidAtk2:
            case StateNum::SpidAtk3:
                sfx = SfxEnum::Shotgn;
                break;
            case StateNum::BspiAtk2:
                sfx = SfxEnum::Plasma;
                break;
            case StateNum::CyberAtk2:
            case StateNum::CyberAtk4:
            case StateNum::CyberAtk6:
                sfx = SfxEnum::Rlaunc;
                break;
            case StateNum::PainAtk3:
                sfx = SfxEnum::Sklatk;
                break;
            default:
                sfx = SfxEnum::None;
                break;
        }

        if (sfx != SfxEnum::None)
            startSound(nullptr, sfx);
    }

    if (fin.castframes == 12)
    {
        // go into attack frame
        fin.castattacking = true;
        if (fin.castonmelee)
            fin.caststate = &states()[toIndex(
                mobjinfo()[toIndex(castorder[fin.castnum].type)].meleestate)];
        else
            fin.caststate = &states()[toIndex(
                mobjinfo()[toIndex(castorder[fin.castnum].type)].missilestate)];
        fin.castonmelee ^= 1;
        if (fin.caststate == &states()[toIndex(StateNum::Null)])
        {
            if (fin.castonmelee)
                fin.caststate = &states()[toIndex(
                    mobjinfo()[toIndex(castorder[fin.castnum].type)].meleestate)];
            else
                fin.caststate = &states()[toIndex(
                    mobjinfo()[toIndex(castorder[fin.castnum].type)].missilestate)];
        }
    }

    if (fin.castattacking)
    {
        if (fin.castframes == 24
            || fin.caststate
                   == &states()[toIndex(
                       mobjinfo()[toIndex(castorder[fin.castnum].type)].seestate)])
        {
            stopAttack();
        }
    }

    setCastTics();
}

//
// castResponder
//
bool castResponder(Event& ev)
{
    auto& fin = finaleState();

    if (ev.type != EventType::KeyDown)
        return false;

    if (fin.castdeath)
        return true; // already in dying frames

    // go into death frame
    fin.castdeath = true;
    fin.caststate = &states()[toIndex(
        mobjinfo()[toIndex(castorder[fin.castnum].type)].deathstate)];
    fin.casttics = fin.caststate->tics;
    fin.castframes = 0;
    fin.castattacking = false;
    if (mobjinfo()[toIndex(castorder[fin.castnum].type)].deathsound != SfxEnum::None)
        startSound(nullptr,
                   mobjinfo()[toIndex(castorder[fin.castnum].type)].deathsound);

    return true;
}

void castPrint(std::string_view text)
{
    auto& font = hudFont();

    int c;
    int w;

    // find width
    auto width = 0;

    for (auto character: text)
    {
        c = toUpper(character) - HU_FONTSTART;
        if (c < 0 || c > HU_FONTSIZE)
        {
            width += 4;
            continue;
        }

        w = littleEndian(font.hu_font[c]->width);
        width += w;
    }

    // draw it
    auto cx = 160 - width / 2;

    for (auto character: text)
    {
        c = toUpper(character) - HU_FONTSTART;
        if (c < 0 || c > HU_FONTSIZE)
        {
            cx += 4;
            continue;
        }

        w = littleEndian(font.hu_font[c]->width);
        drawPatch({cx, 180}, 0, font.hu_font[c]);
        cx += w;
    }
}

//
// castDrawer
//
void castDrawer()
{
    auto& fin = finaleState();

    // erase the entire screen to a background
    drawPatch({0, 0}, 0, static_cast<Patch*>(cacheLumpName("BOSSBACK")));

    castPrint(castorder[fin.castnum].name);

    // draw the current frame in the middle of the screen
    auto* sprdef = &graphicsData().sprites[toIndex(fin.caststate->sprite)];
    auto* sprframe = &sprdef->spriteframes[fin.caststate->frame & FF_FRAMEMASK];
    int lump = sprframe->lump[0];
    bool flip = static_cast<bool>(sprframe->flip[0]);

    auto* patch =
        static_cast<Patch*>(cacheLumpNum(lump + graphicsData().firstspritelump));
    if (flip)
        drawPatchFlipped({160, 170}, 0, patch);
    else
        drawPatch({160, 170}, 0, patch);
}

//
// drawPatchCol
//
void drawPatchCol(int x, Patch* patch, int col)
{
    auto* column = reinterpret_cast<Column*>(reinterpret_cast<byte*>(patch)
                                             + littleEndian(patch->columnofs[col]));
    auto* desttop = videoState().screens[0] + x;

    // step through the posts in a column
    while (column->topdelta != 0xff)
    {
        auto* source = reinterpret_cast<byte*>(column) + 3;
        auto* dest = desttop + column->topdelta * SCREENWIDTH;
        auto count = column->length;

        while (count--)
        {
            *dest = *source++;
            dest += SCREENWIDTH;
        }
        column = reinterpret_cast<Column*>(reinterpret_cast<byte*>(column)
                                           + column->length + 4);
    }
}

//
// bunnyScroll
//
void bunnyScroll()
{
    auto& fin = finaleState();

    auto* p1 = static_cast<Patch*>(cacheLumpName("PFUB2"));
    auto* p2 = static_cast<Patch*>(cacheLumpName("PFUB1"));

    markRect({0, 0}, {SCREENWIDTH, SCREENHEIGHT});

    auto scrolled = 320 - (fin.finalecount - 230) / 2;
    scrolled = std::clamp(scrolled, 0, 320);

    for (auto x = 0; x < SCREENWIDTH; x++)
    {
        if (x + scrolled < 320)
            drawPatchCol(x, p1, x + scrolled);
        else
            drawPatchCol(x, p2, x + scrolled - 320);
    }

    if (fin.finalecount < 1130)
        return;
    if (fin.finalecount < 1180)
    {
        drawPatch({(SCREENWIDTH - 13 * 8) / 2, (SCREENHEIGHT - 8 * 8) / 2},
                  0,
                  static_cast<Patch*>(cacheLumpName("END0")));
        fin.laststage = 0;
        return;
    }

    auto stage = (fin.finalecount - 1180) / 5;
    if (stage > 6)
        stage = 6;
    if (stage > fin.laststage)
    {
        startSound(nullptr, SfxEnum::Pistol);
        fin.laststage = stage;
    }

    drawPatch({(SCREENWIDTH - 13 * 8) / 2, (SCREENHEIGHT - 8 * 8) / 2},
              0,
              static_cast<Patch*>(cacheLumpName(concat("END", stage))));
}

//
// drawFinale
//
void drawFinale()
{
    auto& fin = finaleState();

    if (fin.finalestage == 2)
    {
        castDrawer();
        return;
    }

    if (!fin.finalestage)
        textWrite();
    else
    {
        switch (gameSession().gameepisode)
        {
            case 1:
                if (gameVersion().gamemode == GameMode::Retail)
                    drawPatch(
                        {0, 0}, 0, static_cast<Patch*>(cacheLumpName("CREDIT")));
                else
                    drawPatch(
                        {0, 0}, 0, static_cast<Patch*>(cacheLumpName("HELP2")));
                break;
            case 2:
                drawPatch({0, 0}, 0, static_cast<Patch*>(cacheLumpName("VICTORY2")));
                break;
            case 3:
                bunnyScroll();
                break;
            case 4:
                drawPatch({0, 0}, 0, static_cast<Patch*>(cacheLumpName("ENDPIC")));
                break;
        }
    }
}

} // namespace Doom
