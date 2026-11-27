#pragma once

#include "Component.h"
#include "Event.h"
#include "common/ArcadeArt.h"

#include <cstddef>
#include <cstdint>

namespace Breaker
{
    constexpr float ViewWidth = 1280.0f;
    constexpr float ViewHeight = 720.0f;

    // Designer-chosen pool size: every GameObject of this game (background, walls, bricks,
    // paddle, balls, trails, shards, HUD text) comes out of one block of this many slots.
    // The level itself uses about 215; the rest is for objects made during play.
    constexpr std::size_t PoolCapacity = 340;
    // Trails and shards are cosmetic. They may only use the pool while this many slots stay
    // free, so a multiball split can always get its balls even in a busy frame.
    constexpr std::size_t SlotsKeptForBalls = 30;

    constexpr float HudBottom = 62.0f;
    constexpr float PlayTop = 72.0f; // below the HUD strip
    constexpr float WallThickness = 14.0f;

    constexpr int Rows = 6;
    constexpr int Columns = 12;
    constexpr float BrickPixel = 2.0f;               // one brick-texture pixel on screen
    constexpr float BrickWidth = 44 * BrickPixel;    // 88
    constexpr float BrickHeight = 13 * BrickPixel;   // 26
    constexpr float BrickGap = 6.0f;
    constexpr float BricksTop = 124.0f;
    constexpr int ToughRows = 2; // the top two rows take two hits

    constexpr float PaddleWidth = 130.0f;
    constexpr float PaddleHeight = 18.0f;
    constexpr float PaddleY = 650.0f;
    constexpr float PaddleSpeed = 720.0f;
    constexpr float MaxBounceAngle = 1.05f; // radians from vertical at the paddle's edge

    constexpr float BallSize = 14.0f;
    constexpr float BallSpeed = 470.0f;
    constexpr float BallSpeedPerBrick = 3.0f;
    constexpr float BallMaxSpeed = 760.0f;
    constexpr float MaxStep = 5.0f; // px per collision sub-step; smaller than the ball, so no tunnelling

    constexpr int StartingLives = 3;

    // Chord: move-left + move-right held together. Alone the keys move the paddle;
    // together they split every live ball into three. Arrives as an Input event.
    constexpr const char *MultiballAction = "chord_multiball";
    constexpr float MultiballCooldown = 6.0f;
    constexpr float SplitAngle = 0.35f; // radians between the split balls

    constexpr int ShardsPerBrick = 5;
    constexpr float TrailEvery = 0.035f; // seconds between trail puffs per ball

    // Game event: a ball (source) hit a brick (target).
    constexpr EventType BrickHit = EventTypes::FirstGame + 21;

    struct Brick : Component
    {
        Brick(int row, int hits, int points) : row(row), hits(hits), points(points) {}
        int row;
        int hits; // hits left
        int points;
    };

    struct Ball : Component
    {
        Ball(float vx, float vy) : vx(vx), vy(vy) {}
        // The ball is moved by the game in small sub-steps, not by the engine's PhysicsBody pass:
        // the engine integrates once per frame with no swept collision, and a fast ball would pass
        // through a 26 px brick in a single frame.
        float vx;
        float vy;
        float trailTimer = 0.0f;
    };

    struct Wall : Component
    {
    };

    constexpr int pointsForRow(int row) { return row < ToughRows ? 50 : (row < 4 ? 20 : 10); }

    // One cool family from indigo to cyan, with brushed steel for the two-hit rows.
    constexpr SDL_Color RowColor[Rows] = {
        {148, 163, 184, 255}, {148, 163, 184, 255}, {129, 140, 248, 255},
        {96, 165, 250, 255},  {56, 189, 248, 255},  {34, 211, 238, 255}};
}
