#pragma once

#include "Component.h"
#include "Event.h"
#include "common/ArcadeArt.h"

#include <cstddef>
#include <cstdint>

namespace Invaders
{
    constexpr float ViewWidth = 1280.0f;
    constexpr float ViewHeight = 720.0f;

    // Designer-chosen pool size: every GameObject of this game (background, stars, invaders,
    // bullets, explosion particles, HUD text) comes out of one block of this many slots.
    // The level itself uses about 250; the rest is headroom for bullets and explosions.
    constexpr std::size_t PoolCapacity = 320;

    constexpr float HudBottom = 62.0f;

    constexpr int Rows = 5;
    constexpr int Columns = 11;
    constexpr float Pixel = 4.0f;                      // one sprite pixel on screen
    constexpr float InvaderWidth = 11 * Pixel;         // 44
    constexpr float InvaderHeight = 8 * Pixel;         // 32
    constexpr float InvaderGapX = 20.0f;
    constexpr float InvaderGapY = 18.0f;
    constexpr float FormationLeft = (ViewWidth - (Columns * InvaderWidth + (Columns - 1) * InvaderGapX)) * 0.5f;
    constexpr float FormationTop = 100.0f;
    constexpr float SideMargin = 30.0f;
    constexpr float MarchSpeed = 70.0f;        // px/s with a full formation
    constexpr float MarchSpeedPerKill = 4.0f;  // added for every invader destroyed
    constexpr float DropStep = 24.0f;

    constexpr float PlayerWidth = 15 * Pixel;  // 60
    constexpr float PlayerHeight = 8 * Pixel;  // 32
    constexpr float PlayerY = 640.0f;
    constexpr float GroundY = PlayerY + PlayerHeight + 8.0f;
    constexpr float PlayerSpeed = 430.0f;
    constexpr float LoseLineY = PlayerY - 6.0f; // invaders reaching this line end the game
    constexpr int StartingLives = 3;
    constexpr float RespawnShield = 1.5f;       // seconds of invulnerability after a hit

    constexpr float BulletWidth = 6.0f;
    constexpr float BulletHeight = 22.0f;
    constexpr float EnemyBulletWidth = 9.0f;
    constexpr float EnemyBulletHeight = 21.0f;
    constexpr float PlayerBulletSpeed = 640.0f;
    constexpr float EnemyBulletSpeed = 270.0f;
    constexpr float FireCooldown = 0.32f;
    constexpr float EnemyFireSlow = 1.10f; // seconds between enemy shots, full formation
    constexpr float EnemyFireFast = 0.35f; // seconds between enemy shots, last invader

    // Chord: move-left + move-right held together. Alone the keys move the ship;
    // together they fire a five-bolt spread. Arrives as an Input event with this action.
    constexpr const char *SpreadShotAction = "chord_spread_shot";
    constexpr int SpreadBullets = 5;
    constexpr float SpreadAngleStep = 0.20f; // radians between neighbouring bolts
    constexpr float SpreadCooldown = 3.0f;

    constexpr int StarCount = 60;
    constexpr int ShardsPerKill = 8;

    // Game event: a player bullet (source) hit an invader (target).
    constexpr EventType InvaderHit = EventTypes::FirstGame + 1;

    struct Invader : Component
    {
        Invader(int row, int column, int points) : row(row), column(column), points(points) {}
        int row;
        int column;
        int points;
    };

    struct Bullet : Component
    {
        explicit Bullet(bool fromPlayer) : fromPlayer(fromPlayer) {}
        bool fromPlayer;
    };

    struct Star : Component
    {
        Star(float twinkleRate, float phase, Uint8 brightness) : twinkleRate(twinkleRate), phase(phase), brightness(brightness) {}
        float twinkleRate;
        float phase;
        Uint8 brightness;
    };

    // Three invader kinds, by row: top row, next two, bottom two.
    constexpr int kindOfRow(int row) { return row == 0 ? 0 : (row < 3 ? 1 : 2); }
    constexpr int pointsForRow(int row) { return row == 0 ? 30 : (row < 3 ? 20 : 10); }

    // Cool palette: lavender, ice blue, sea green. One family, not a rainbow.
    constexpr SDL_Color KindColor[3] = {{196, 181, 253, 255}, {125, 211, 252, 255}, {94, 234, 212, 255}};

    // ---- original pixel art (11 x 8 per frame, two frames each) ----
    // '#' body (tinted per kind), 'o' eye (stays dark), '.' empty.
    inline const std::vector<std::vector<const char *>> KindArt[3] = {
        {   // Seer: an eye with trailing tendrils
            {"....###....", "..#######..", ".##ooooo##.", "##oo#.#oo##", "##ooooooo##", ".#########.", "..#.#.#.#..", ".#..#.#..#."},
            {"....###....", "..#######..", ".##ooooo##.", "##oo.#.oo##", "##ooooooo##", ".#########.", "..#.#.#.#..", "...#.#.#..."},
        },
        {   // Manta: wide wings that flap
            {"#.........#", "##.......##", "###.###.###", "#####o#####", ".#########.", "..##.#.##..", "..#.....#..", "..........."},
            {"##.......##", "###.....###", ".###.#.###.", "..###o###..", "..#######..", "...#.#.#...", "..#.....#..", "..........."},
        },
        {   // Skitter: a beetle with moving legs
            {"...#####...", ".#########.", "##.##o##.##", "###########", ".#.#####.#.", "#.#.....#.#", "#.........#", "..........."},
            {"...#####...", ".#########.", "##.##o##.##", "###########", ".#.#####.#.", ".#.#...#.#.", "..#.....#..", "..........."},
        },
    };

    // Ship, 15 x 8. 'o' cockpit, 'e' engine light.
    inline const std::vector<std::vector<const char *>> ShipArt = {
        {".......#.......", "......###......", "......#o#......", ".....#####.....", ".##.#######.##.", "###############", "####.#####.####", ".e...........e."}};

    // Enemy shot, 3 x 7, two frames (a zig-zag that wriggles).
    inline const std::vector<std::vector<const char *>> EnemyShotArt = {
        {".#.", "#..", ".#.", "..#", ".#.", "#..", ".#."},
        {".#.", "..#", ".#.", "#..", ".#.", "..#", ".#."}};
}
