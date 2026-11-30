#pragma once
// Space Invaders constants, components and the small pure helpers (so they can be unit tested).

#include "Components.h"
#include "Event.h"

#include <cstddef>

namespace Invaders
{
    constexpr float ViewWidth = 960.0f;
    constexpr float ViewHeight = 720.0f;

    // The whole game lives in ONE fixed pool of GameObjects. 48 slots are used by the level itself
    // (background, 40 invaders, player, 3 life icons, 3 pool-meter bars), the other 16 are for
    // bullets and bombs. When the pool is full a shot is simply not fired (and counted).
    constexpr std::size_t PoolCapacity = 64;

    constexpr int Rows = 4;
    constexpr int Cols = 10;
    constexpr float InvaderW = 46.0f;
    constexpr float InvaderH = 30.0f;
    constexpr float InvaderGapX = 18.0f;
    constexpr float InvaderGapY = 16.0f;
    constexpr float FormationTop = 90.0f;
    constexpr float SideMargin = 24.0f;
    constexpr float DropStep = 22.0f;

    constexpr float PlayerW = 52.0f;
    constexpr float PlayerH = 26.0f;
    constexpr float PlayerY = ViewHeight - 90.0f;
    constexpr float PlayerSpeed = 380.0f;

    constexpr float BulletW = 6.0f;
    constexpr float BulletH = 16.0f;
    constexpr float PlayerBulletSpeed = 620.0f;
    constexpr float SpreadSideSpeed = 140.0f;
    constexpr float BombSpeed = 240.0f;
    constexpr float FireCooldown = 0.30f;
    constexpr float InvulnerableTime = 1.5f;
    constexpr int MaxLives = 3;
    constexpr int MaxBombs = 5;

    // Game events. Producers (gameUpdate) raise them, the handlers in main.cpp act on them.
    constexpr EventType EventFire = EventTypes::FirstGame + 1;        // payload field "spread" (bool)
    constexpr EventType EventInvaderHit = EventTypes::FirstGame + 2;  // source = bullet, target = invader
    constexpr EventType EventPlayerHit = EventTypes::FirstGame + 3;   // source = bomb
    constexpr EventType EventGameOver = EventTypes::FirstGame + 4;    // invaders reached the player

    // Chord actions raised by the shared InputSystem (A + Space, and Left Arrow + Space).
    inline constexpr const char *ChordSpread = "spread_shot";
    inline constexpr const char *ChordSpreadArrow = "spread_shot_arrow";

    struct Invader : Component
    {
        Invader(int row, int col, int points) : row(row), col(col), points(points) {}
        int row;
        int col;
        int points;
    };

    struct Bullet : Component
    {
        explicit Bullet(bool fromPlayer) : fromPlayer(fromPlayer) {}
        bool fromPlayer;
    };

    struct LifeIcon : Component
    {
        explicit LifeIcon(int index) : index(index) {}
        int index;
    };

    struct PoolMeter : Component
    {
        enum Part { Fill, PeakMark };
        explicit PoolMeter(Part part) : part(part) {}
        Part part;
    };

    inline bool overlaps(const SDL_FRect &a, const SDL_FRect &b)
    {
        return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
    }

    // The fewer invaders are left, the faster the formation moves (like the arcade original).
    inline float formationSpeed(int alive, int total)
    {
        if (total <= 0)
            return 0.0f;
        const int killed = total - alive;
        return 45.0f + 5.5f * static_cast<float>(killed);
    }

    struct ShotVelocity
    {
        float vx;
        float vy;
    };

    // A normal shot is one bullet straight up. The chord's spread shot is three: left, straight, right.
    inline int shotPattern(bool spread, ShotVelocity out[3])
    {
        out[0] = {0.0f, -PlayerBulletSpeed};
        if (!spread)
            return 1;
        out[1] = {-SpreadSideSpeed, -PlayerBulletSpeed};
        out[2] = {SpreadSideSpeed, -PlayerBulletSpeed};
        return 3;
    }

    inline int pointsForRow(int row)
    {
        return row == 0 ? 30 : (row == 1 ? 20 : 10);
    }
}
