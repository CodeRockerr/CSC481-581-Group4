// Brick Breaker on the Group 4 engine (Milestone 5, third game).
// Engine pieces in use: pooled GameObjectManager, components, physics (paddle velocity and
// gravity on shards, player timeline), Collision, EventManager, GameplayEvents (input intent,
// Death -> Spawn chain), SpawnPoint, textured/animated sprites, pause/speed keys.
#include "BreakerLevel.h"
#include "common/ArcadeArt.h"
#include "common/ArcadeKit.h"

#include "Collision.h"
#include "Components.h"
#include "Engine.h"
#include "Event.h"
#include "EventObjects.h"
#include "GamePlayEvents.h"
#include "PlayerIntent.h"
#include "SpawnPoint.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace
{
    enum class Phase
    {
        Playing,
        Won,
        Lost
    };

    struct Controls
    {
        float axis = 0.0f;
        bool launch = false;
    };

    struct State
    {
        Phase phase = Phase::Playing;
        int score = 0;
        int lives = Breaker::StartingLives;
        int remaining = 0;
        float multiballCooldown = 0.0f;
        float clock = 0.0f;
        bool multiballRequested = false;
        bool ballOnPaddle = true;   // waiting to be launched
        bool deathPending = false;  // a Death event is queued; don't raise another
        int aimSide = 1;            // --verify: which half of the paddle the bot aims with
        std::uint32_t paddleId = 0;
        std::uint32_t serveId = 0;
        std::size_t levelObjects = 0;
        int splits = 0;
        int droppedSpawns = 0;
    };

    // Pushes `ball` out of `other` along the shallower overlap and reflects that velocity
    // component. Returns false when they do not overlap.
    bool bounceOff(Transform &ball, Breaker::Ball &motion, const SDL_FRect &other)
    {
        const float overlapX = std::min(ball.x + ball.width, other.x + other.w) - std::max(ball.x, other.x);
        const float overlapY = std::min(ball.y + ball.height, other.y + other.h) - std::max(ball.y, other.y);
        if (overlapX <= 0.0f || overlapY <= 0.0f)
            return false;
        const float ballCx = ball.x + ball.width * 0.5f, ballCy = ball.y + ball.height * 0.5f;
        const float otherCx = other.x + other.w * 0.5f, otherCy = other.y + other.h * 0.5f;
        if (overlapX < overlapY)
        {
            const float side = ballCx < otherCx ? -1.0f : 1.0f;
            ball.x += side * overlapX;
            motion.vx = side * std::fabs(motion.vx);
        }
        else
        {
            const float side = ballCy < otherCy ? -1.0f : 1.0f;
            ball.y += side * overlapY;
            motion.vy = side * std::fabs(motion.vy);
        }
        return true;
    }

    // Bevelled brick, 44 x 13 texture pixels. Steel bricks get rivets and a cracked second frame.
    SDL_Texture *makeBrick(Art::TextureBank &bank, SDL_Color base, bool steel)
    {
        const int w = 44, h = 13, frames = steel ? 2 : 1;
        return bank.paint(w * frames, h, false, [=](int px, int y)
                          {
            const int x = px % w, frame = px / w;
            const SDL_Color white{255, 255, 255, 255}, black{0, 0, 0, 255};
            SDL_Color c = Art::mix(base, black, 0.10f + 0.25f * static_cast<float>(y) / static_cast<float>(h)); // top-lit
            if (y >= 2 && y <= 4)
                c = Art::mix(c, white, 0.10f);                    // soft gloss band
            if (y == 0 || x == 0)
                c = Art::mix(base, white, 0.45f);                 // lit edges
            if (y == h - 1 || x == w - 1)
                c = Art::mix(base, black, 0.55f);                 // shadow edges
            if (steel && ((x == 3 || x == w - 4) && (y == 3 || y == h - 4)))
                c = Art::mix(base, white, 0.65f);                 // rivets
            if (steel && frame == 1)
            {
                // A crack running across the face.
                const int crackY = 6 + static_cast<int>(std::lround(2.5 * std::sin(x * 0.55)));
                if (x > 6 && x < w - 6 && (y == crackY || (x % 9 == 0 && y == crackY + 1)))
                    c = Art::mix(base, black, 0.75f);
            }
            return c; });
    }
}

int main(int argc, char *argv[])
{
    bool verify = false;
    std::string shotPrefix;
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--verify") == 0)
            verify = true;
        else if (std::strcmp(argv[i], "--shots") == 0 && i + 1 < argc)
            shotPrefix = argv[++i];
    }

    Engine engine("Brick Breaker - Milestone 5", 1280, 720);
    GameObjectManager &objects = engine.getObjects();
    EventManager &events = engine.getEvents();
    Camera &camera = engine.getCamera();
    Timeline &playerTime = engine.getTimeline(Engine::PlayerTime);

    // Milestone 5: all GameObjects of this game live in one fixed block.
    objects.usePool(Breaker::PoolCapacity);
    objects.setReferenceResolution(static_cast<int>(Breaker::ViewWidth), static_cast<int>(Breaker::ViewHeight));
    objects.setScaleMode(ScaleMode::Percentage);
    engine.getRenderer().setClearColor(SDL_Color{10, 13, 22, 255});
    camera.setViewport(Breaker::ViewWidth, Breaker::ViewHeight);

    // ------------------------------------------------------------------ art (made once)
    Art::TextureBank bank(engine.getRenderer().getHandle());
    SDL_Texture *font = Art::Font::make(bank);
    SDL_Texture *solid = bank.solid();
    SDL_Texture *glow = bank.glow();
    SDL_Texture *brickTex[Breaker::Rows];
    for (int row = 0; row < Breaker::Rows; ++row)
        brickTex[row] = makeBrick(bank, Breaker::RowColor[row], row < Breaker::ToughRows);
    // Backdrop: dark slate, lighter towards the top, with a faint 32 px grid.
    SDL_Texture *backTex = bank.paint(640, 360, false, [](int x, int y)
                                      {
        const float v = static_cast<float>(y) / 359.0f, u = static_cast<float>(x) / 639.0f;
        SDL_Color c = Art::mix(SDL_Color{17, 23, 38, 255}, SDL_Color{8, 10, 18, 255}, v);
        const float vignette = std::clamp(std::hypot(u - 0.5f, v - 0.45f) * 1.3f, 0.0f, 1.0f);
        c = Art::mix(c, SDL_Color{4, 5, 10, 255}, vignette * vignette * 0.7f);
        if (x % 16 == 0 || y % 16 == 0)
            c = Art::mix(c, SDL_Color{60, 80, 120, 255}, 0.18f);
        return c; });
    // Paddle: dark body, bright cyan top strip, rounded ends.
    SDL_Texture *paddleTex = bank.paint(65, 9, false, [](int x, int y)
                                        {
        const bool corner = (x == 0 || x == 64) && (y == 0 || y == 8);
        if (corner)
            return SDL_Color{0, 0, 0, 0};
        if (y <= 1)
            return Art::mix(Art::Color::Accent, SDL_Color{255, 255, 255, 255}, y == 0 ? 0.4f : 0.0f);
        SDL_Color c = Art::mix(SDL_Color{51, 65, 85, 255}, SDL_Color{22, 30, 45, 255}, static_cast<float>(y) / 8.0f);
        if (x == 0 || x == 64)
            c = Art::mix(c, Art::Color::Accent, 0.5f);
        if (x == 32 && y > 3)
            c = Art::mix(c, Art::Color::Accent, 0.35f);
        return c; });
    // Ball: white core with an ice-blue rim.
    SDL_Texture *ballTex = bank.paint(14, 14, true, [](int x, int y)
                                      {
        const float d = std::hypot(static_cast<float>(x) - 6.5f, static_cast<float>(y) - 6.5f) / 7.0f;
        if (d > 1.0f)
            return SDL_Color{0, 0, 0, 0};
        const SDL_Color c = Art::mix(SDL_Color{255, 255, 255, 255}, Art::Color::Accent, std::clamp((d - 0.45f) * 2.0f, 0.0f, 1.0f));
        return SDL_Color{c.r, c.g, c.b, static_cast<Uint8>(255.0f * std::clamp((1.0f - d) * 6.0f, 0.0f, 1.0f))}; });

    GameplayEvents gameplay(events, objects, camera);
    State state;
    Arcade::Hud hud;
    Art::TextLine serveText;
    std::mt19937 rng(581481u);

    auto cosmeticRoom = [&]()
    { return objects.poolAvailable() > Breaker::SlotsKeptForBalls; };

    // Balls are made during play. tryCreate() returns nullptr when the pool is full.
    auto spawnBall = [&](float x, float y, float vx, float vy) -> GameObject *
    {
        GameObject *ball = objects.tryCreate("ball");
        if (!ball)
        {
            ++state.droppedSpawns;
            return nullptr;
        }
        ball->add<Transform>(x, y, Breaker::BallSize, Breaker::BallSize);
        Sprite &s = ball->add<Sprite>(ballTex);
        s.layer = 4;
        ball->add<Collider>(0.0f, 0.0f, 0.0f, 0.0f, true);
        ball->add<Breaker::Ball>(vx, vy);
        return ball;
    };

    auto placeBallOnPaddle = [&]()
    {
        state.ballOnPaddle = true;
        if (GameObject *paddle = objects.find(state.paddleId))
        {
            const Transform &pt = *paddle->get<Transform>();
            spawnBall(pt.x + (pt.width - Breaker::BallSize) * 0.5f, pt.y - Breaker::BallSize - 1.0f, 0.0f, 0.0f);
        }
    };

    // ------------------------------------------------------------------ level
    auto buildLevel = [&]()
    {
        // Restart path: clear() hands every object back to the pool; the block is kept.
        objects.clear();
        gameplay.resetTransientState();
        state = State{};

        Art::quad(objects, "backdrop", backTex, 0.0f, 0.0f, Breaker::ViewWidth, Breaker::ViewHeight, SDL_Color{255, 255, 255, 255}, -20);

        // Walls: dark frame with a thin lit inner edge.
        const float playHeight = Breaker::ViewHeight - Breaker::PlayTop;
        const float t = Breaker::WallThickness;
        const SDL_FRect walls[3] = {{0.0f, Breaker::PlayTop, t, playHeight},
                                    {Breaker::ViewWidth - t, Breaker::PlayTop, t, playHeight},
                                    {0.0f, Breaker::PlayTop, Breaker::ViewWidth, t}};
        const SDL_FRect edges[3] = {{t - 2.0f, Breaker::PlayTop + t, 2.0f, playHeight - t},
                                    {Breaker::ViewWidth - t, Breaker::PlayTop + t, 2.0f, playHeight - t},
                                    {t - 2.0f, Breaker::PlayTop + t - 2.0f, Breaker::ViewWidth - 2.0f * t + 4.0f, 2.0f}};
        for (int i = 0; i < 3; ++i)
        {
            GameObject &wall = Art::quad(objects, "wall", solid, walls[i].x, walls[i].y, walls[i].w, walls[i].h, SDL_Color{22, 30, 48, 255}, 0);
            wall.add<Collider>();
            wall.add<Breaker::Wall>();
            Art::quad(objects, "wall-edge", solid, edges[i].x, edges[i].y, edges[i].w, edges[i].h, Art::withAlpha(Art::Color::Accent, 90), 1);
        }

        const float gridWidth = Breaker::Columns * Breaker::BrickWidth + (Breaker::Columns - 1) * Breaker::BrickGap;
        const float left = (Breaker::ViewWidth - gridWidth) * 0.5f;
        for (int row = 0; row < Breaker::Rows; ++row)
        {
            const bool tough = row < Breaker::ToughRows;
            for (int column = 0; column < Breaker::Columns; ++column)
            {
                GameObject &brick = Art::quad(objects, "brick", brickTex[row],
                                              left + static_cast<float>(column) * (Breaker::BrickWidth + Breaker::BrickGap),
                                              Breaker::BricksTop + static_cast<float>(row) * (Breaker::BrickHeight + Breaker::BrickGap),
                                              Breaker::BrickWidth, Breaker::BrickHeight, SDL_Color{255, 255, 255, 255}, 2);
                brick.get<Sprite>()->frameCount = tough ? 2 : 1;
                brick.add<Collider>();
                brick.add<Breaker::Brick>(row, tough ? 2 : 1, Breaker::pointsForRow(row));
            }
        }
        state.remaining = Breaker::Rows * Breaker::Columns;

        const float startX = (Breaker::ViewWidth - Breaker::PaddleWidth) * 0.5f;
        GameObject &spawn = objects.create("spawn-point");
        spawn.add<Transform>(startX, Breaker::PaddleY, 8.0f, 8.0f);
        spawn.add<SpawnPoint>("start");

        GameObject &paddle = Art::quad(objects, "paddle", paddleTex, startX, Breaker::PaddleY, Breaker::PaddleWidth,
                                       Breaker::PaddleHeight, SDL_Color{255, 255, 255, 255}, 3);
        paddle.add<Collider>();
        paddle.add<PhysicsBody>(Engine::PlayerTime, false);
        paddle.add<PlayerInput>(Breaker::PaddleSpeed, 0.0f);
        paddle.add<PlayerIntent>(); // InputSystem raises Input events for objects with both
        state.paddleId = paddle.getId();

        Arcade::Hud::Setup setup;
        setup.viewWidth = Breaker::ViewWidth;
        setup.bottom = Breaker::HudBottom;
        setup.hintY = Breaker::PaddleY + 36.0f;
        setup.panelY = 400.0f; // below the bricks
        setup.lives = Breaker::StartingLives;
        setup.lifeIcon = paddleTex;
        setup.lifeIconW = 32.0f;
        setup.lifeIconH = 8.0f;
        setup.hint = "A D MOVE   SPACE SERVE   A+D MULTIBALL";
        hud.build(objects, font, solid, setup);
        serveText.build(objects, font, 0.0f, Breaker::PaddleY - 70.0f, 14, 2.0f, Art::Color::Accent, Arcade::HudLayer);
        serveText.centre(objects, "SPACE TO SERVE", Breaker::ViewWidth * 0.5f);

        state.levelObjects = objects.size();
        placeBallOnPaddle(); // the first ball is a play-time object, like every later one
    };

    auto finish = [&](Phase phase)
    {
        if (state.phase != Phase::Playing)
            return;
        state.phase = phase;
        hud.showResult(objects, phase == Phase::Won, phase == Phase::Won ? "BOARD CLEAR" : "GAME OVER", state.score);
        serveText.set(objects, "");
        objects.forEach<Breaker::Ball>([](GameObject &, Breaker::Ball &ball)
                                       { ball.vx = ball.vy = 0.0f; });
        objects.forEach<PhysicsBody>([](GameObject &, PhysicsBody &body)
                                     { body.velocityX = body.velocityY = 0.0f; });
    };

    // Cosmetic particles: real pooled objects. Shards fall under the engine's gravity.
    auto shatter = [&](const Transform &brick, SDL_Color color)
    {
        if (cosmeticRoom())
            if (GameObject *flash = objects.tryCreate("flash"))
            {
                flash->add<Transform>(brick.x - 10.0f, brick.y - 24.0f, brick.width + 20.0f, brick.height + 48.0f);
                Sprite &s = flash->add<Sprite>(glow);
                s.color = Art::withAlpha(color, 150);
                s.layer = 5;
                flash->add<Art::Particle>(0.2f, 150);
            }
        std::uniform_real_distribution<float> spread(-170.0f, 170.0f), lift(-260.0f, -60.0f);
        for (int i = 0; i < Breaker::ShardsPerBrick; ++i)
        {
            if (!cosmeticRoom())
            {
                ++state.droppedSpawns;
                return;
            }
            GameObject *shard = objects.tryCreate("shard");
            if (!shard)
                return;
            const float size = 4.0f + static_cast<float>(i % 3) * 2.0f;
            shard->add<Transform>(brick.x + brick.width * (0.15f + 0.17f * static_cast<float>(i)), brick.y + brick.height * 0.4f, size, size);
            Sprite &s = shard->add<Sprite>(solid);
            s.color = color;
            s.layer = 5;
            PhysicsBody &body = shard->add<PhysicsBody>(Engine::PlayerTime, true);
            body.velocityX = spread(rng);
            body.velocityY = lift(rng);
            shard->add<Art::Particle>(0.8f, 255);
        }
    };

    auto trailPuff = [&](const Transform &ball)
    {
        if (!cosmeticRoom())
            return;
        if (GameObject *puff = objects.tryCreate("trail"))
        {
            puff->add<Transform>(ball.x - 6.0f, ball.y - 6.0f, ball.width + 12.0f, ball.height + 12.0f);
            Sprite &s = puff->add<Sprite>(glow);
            s.color = Art::withAlpha(Art::Color::Accent, 110);
            s.layer = 3;
            puff->add<Art::Particle>(0.16f, 110);
        }
    };

    // ------------------------------------------------------------------ event handlers
    // Chord action: the engine's chord system raises this Input event; the handler only records the wish.
    // A chord pressed while the player timeline is paused is dropped, so it cannot split on resume.
    Arcade::registerMoveChord(Breaker::MultiballAction);
    events.subscribe(EventTypes::Input, [&](const Event &event)
                     {
        if (playerTime.isPaused())
            return;
        const auto *input = std::get_if<InputEvent>(&event.payload);
        if (input && input->value != 0.0f && Arcade::isMoveChord(input->action, Breaker::MultiballAction))
            state.multiballRequested = true; });

    events.subscribe(Breaker::BrickHit, [&](const Event &event)
                     {
        GameObject *brick = EventObjects::resolve(objects, event.target);
        // Two balls can hit a one-hit brick in the same frame; the second event finds it inactive.
        if (!brick || !brick->active || state.phase != Phase::Playing)
            return;
        Breaker::Brick &info = *brick->get<Breaker::Brick>();
        if (GameObject *ball = EventObjects::resolve(objects, event.source))
        {
            Breaker::Ball &motion = *ball->get<Breaker::Ball>();
            const float speed = std::hypot(motion.vx, motion.vy);
            const float faster = std::min(speed + Breaker::BallSpeedPerBrick, Breaker::BallMaxSpeed);
            if (speed > 0.0f)
            {
                motion.vx *= faster / speed;
                motion.vy *= faster / speed;
            }
        }
        if (--info.hits > 0)
        {
            brick->get<Sprite>()->frame = 1; // cracked
            return;
        }
        brick->active = false;
        objects.destroy(brick->getId());
        state.score += info.points;
        shatter(*brick->get<Transform>(), Breaker::RowColor[info.row]);
        if (--state.remaining == 0)
            finish(Phase::Won); });

    GameplayEvents::Rules rules;
    // Losing every ball is a Death of the paddle; the engine's Death -> Spawn chain handles it.
    rules.onDeath = [&](GameObject &, const Event &) -> std::optional<std::string>
    {
        // deathPending stays set until the new ball exists (onSpawned): the Spawn event is
        // dispatched after this one, and a frame with no ball in between must not cost a life.
        if (--state.lives <= 0)
        {
            finish(Phase::Lost);
            return std::nullopt; // no respawn
        }
        return std::string("start"); // the engine moves the paddle to this SpawnPoint
    };
    rules.onSpawned = [&](GameObject &, const Event &)
    {
        placeBallOnPaddle();
        state.deathPending = false;
    };
    gameplay.setRules(std::move(rules));

    buildLevel();

    // ------------------------------------------------------------------ --verify support
    // A scripted player. It only decides Controls and raises the chord event; every rule runs
    // through the same code as a human game. Stage 1 serves and then stops playing.
    auto botControls = [&](bool aggressive)
    {
        Controls controls;
        controls.launch = true;
        GameObject *paddle = objects.find(state.paddleId);
        if (!paddle)
            return controls;
        const Transform &pt = *paddle->get<Transform>();
        const float center = pt.x + pt.width * 0.5f;
        if (!aggressive)
        {
            // Walk to the left wall and stay there.
            controls.axis = pt.x > Breaker::WallThickness + 4.0f ? -1.0f : 0.0f;
            return controls;
        }

        // Follow the falling ball closest to the paddle, hitting it off-centre to vary the angle.
        float bestY = -1.0f, target = center;
        objects.forEach<Transform, Breaker::Ball>([&](GameObject &, Transform &t, Breaker::Ball &b)
                                                  {
            if (b.vy <= 0.0f && !state.ballOnPaddle)
                return;
            if (t.y > bestY)
            {
                bestY = t.y;
                target = t.x + t.width * 0.5f - static_cast<float>(state.aimSide) * pt.width * 0.22f;
            } });
        if (std::fabs(target - center) > 8.0f)
            controls.axis = target < center ? -1.0f : 1.0f;
        if (state.multiballCooldown <= 0.0f && !state.ballOnPaddle)
            Arcade::pressMoveChordForTest(events, objects);
        return controls;
    };

    int verifyStage = 0;
    int verifyFrames = 0;
    int settleFrames = 0;
    float verifyClock = 0.0f;
    bool midShotTaken = false;
    std::string verifyError;
    Phase firstResult = Phase::Playing;
    int firstScore = 0;
    int firstSplits = 0;
    std::size_t firstPeak = 0;
    // Pause checks (stage 0). The bot keeps pressing Space and A + D while paused:
    //   1. before the serve: the ball must stay on the paddle;
    //   2. once the ball moves and the chord is ready: no split, and no request left for the resume.
    constexpr int PauseCheckFrames = 30;
    int pauseCheck = 0;           // which check is running (1 or 2), 0 = none
    int pauseChecksDone = 0;
    int pauseFrame = 0;
    int pausedSplits = 0;
    std::size_t pausedBalls = 0;
    auto countBalls = [&]
    {
        std::size_t n = 0;
        objects.forEach<Breaker::Ball>([&](GameObject &, Breaker::Ball &)
                                       { ++n; });
        return n;
    };
    auto verifyFail = [&](const std::string &message)
    {
        if (verifyError.empty())
            verifyError = message;
        Arcade::requestQuit();
    };
    if (verify)
        playerTime.setScale(4.0);

    std::uint64_t frame = 0;
    engine.run(
        [&](float)
        {
            ++frame;
            const float dt = engine.getFrameDelta(Engine::PlayerTime); // 0 while paused

            if (verify)
            {
                ++verifyFrames;
                verifyClock += dt;
                if (!objects.usesPool() || objects.poolInUse() != objects.size() ||
                    objects.poolInUse() > Breaker::PoolCapacity)
                    verifyFail("pool and manager disagree about live objects");
                if (verifyClock > 600.0f)
                    verifyFail("stage " + std::to_string(verifyStage) + " did not finish in time");

                const bool startServeCheck = pauseChecksDone == 0 && state.ballOnPaddle;
                const bool startSplitCheck = pauseChecksDone == 1 && !state.ballOnPaddle &&
                                             state.multiballCooldown <= 0.0f;
                if (verifyStage == 0 && pauseCheck == 0 && state.phase == Phase::Playing &&
                    (startServeCheck || startSplitCheck))
                {
                    pauseCheck = pauseChecksDone + 1;
                    pauseFrame = 0;
                    pausedSplits = state.splits;
                    pausedBalls = countBalls();
                    playerTime.pause();
                }
                else if (pauseCheck != 0)
                {
                    if (pauseCheck == 1 && !state.ballOnPaddle)
                        verifyFail("the ball was served while the game was paused");
                    if (state.splits != pausedSplits || countBalls() > pausedBalls)
                        verifyFail("the multiball split while the game was paused");
                    if (state.multiballRequested)
                        verifyFail("a chord pressed while paused was kept for after the resume");
                    if (++pauseFrame >= PauseCheckFrames)
                    {
                        playerTime.unpause();
                        pauseCheck = 0;
                        ++pauseChecksDone;
                    }
                }
            }

            // ---- restart (Enter) ----
            bool restart = state.phase != Phase::Playing && Input::isKeyJustPressed(SDL_SCANCODE_RETURN);
            if (verify && state.phase != Phase::Playing && ++settleFrames == 20)
            {
                if (!shotPrefix.empty())
                    Arcade::saveScreenshot(engine.getRenderer().getHandle(),
                                           shotPrefix + (state.phase == Phase::Won ? "_won.bmp" : "_lost.bmp"));
                if (verifyStage == 0)
                {
                    firstResult = state.phase;
                    firstScore = state.score;
                    firstSplits = state.splits;
                    firstPeak = objects.poolPeakUsage();
                    if (state.score <= 0)
                        verifyFail("the scripted player scored nothing");
                    if (pauseChecksDone != 2)
                        verifyFail("the pause checks did not finish");
                    if (state.splits == 0)
                        verifyFail("the multiball chord never fired");
                }
                else if (state.phase != Phase::Lost)
                    verifyFail("an idle player must lose");
                restart = true;
            }
            if (restart)
            {
                buildLevel();
                settleFrames = 0;
                verifyClock = 0.0f;
                if (verify)
                {
                    // One ball sits on the paddle after a restart.
                    if (objects.size() != state.levelObjects + 1 || objects.poolInUse() != state.levelObjects + 1 ||
                        state.score != 0 || state.lives != Breaker::StartingLives)
                        verifyFail("restart did not return the game to its starting state");
                    if (++verifyStage == 2)
                    {
                        std::cout << "breaker verify: first run " << (firstResult == Phase::Won ? "WON" : "LOST")
                                  << " with score " << firstScore << " and " << firstSplits
                                  << " multiball splits, pause checks OK (serve + split), idle run LOST, level objects " << state.levelObjects
                                  << ", pool peak " << firstPeak << "/" << objects.poolCapacity()
                                  << ", spawns refused " << state.droppedSpawns << ", frames " << verifyFrames << '\n';
                        Arcade::requestQuit();
                    }
                }
                return;
            }

            state.clock += dt;

            const bool paused = playerTime.isPaused();
            GameObject *paddle = objects.find(state.paddleId);
            if (state.phase == Phase::Playing && paddle)
            {
                Transform &pt = *paddle->get<Transform>();
                PhysicsBody &body = *paddle->get<PhysicsBody>();
                const PlayerInput &input = *paddle->get<PlayerInput>();

                // ---- input: event-driven intent, or the script in --verify ----
                Controls controls;
                if (verify)
                    controls = botControls(verifyStage == 0);
                else
                {
                    // Left and Right together give axis 0, so the chord also stops the paddle.
                    controls.axis = input.horizontalAxis();
                    controls.launch = input.jumpPressed();
                }

                body.velocityX = controls.axis * input.moveSpeed;
                pt.x = std::clamp(pt.x, Breaker::WallThickness, Breaker::ViewWidth - Breaker::WallThickness - pt.width);
                state.multiballCooldown -= dt;
                if (paused) // no serving or splitting while paused; the request is discarded below
                    controls.launch = false;

                // ---- serve ----
                if (state.ballOnPaddle)
                {
                    objects.forEach<Transform, Breaker::Ball>([&](GameObject &, Transform &t, Breaker::Ball &b)
                                                              {
                        t.x = pt.x + (pt.width - t.width) * 0.5f;
                        t.y = pt.y - t.height - 1.0f;
                        if (controls.launch)
                        {
                            const float angle = (frame % 2 == 0 ? 1.0f : -1.0f) * 0.30f;
                            b.vx = std::sin(angle) * Breaker::BallSpeed;
                            b.vy = -std::cos(angle) * Breaker::BallSpeed;
                        } });
                    if (controls.launch)
                        state.ballOnPaddle = false;
                }

                // ---- chord action: split every moving ball into three ----
                if (!paused && state.multiballRequested && state.multiballCooldown <= 0.0f && !state.ballOnPaddle)
                {
                    struct Seed
                    {
                        float x, y, vx, vy;
                    };
                    std::vector<Seed> seeds; // never create objects while iterating them
                    objects.forEach<Transform, Breaker::Ball>([&](GameObject &, Transform &t, Breaker::Ball &b)
                                                              { seeds.push_back({t.x, t.y, b.vx, b.vy}); });
                    for (const Seed &s : seeds)
                        for (float turn : {-Breaker::SplitAngle, Breaker::SplitAngle})
                        {
                            const float c = std::cos(turn), sn = std::sin(turn);
                            float vx = s.vx * c - s.vy * sn, vy = s.vx * sn + s.vy * c;
                            if (std::fabs(vy) < 120.0f) // never leave a ball sliding sideways forever
                                vy = vy < 0.0f ? -120.0f : 120.0f;
                            spawnBall(s.x, s.y, vx, vy);
                        }
                    state.multiballCooldown = Breaker::MultiballCooldown;
                    ++state.splits;
                }
                state.multiballRequested = false;

                // ---- balls: move in sub-steps; walls and paddle bounce now, bricks become events ----
                const SDL_FRect paddleBox = paddle->get<Collider>()->boundsFor(pt);
                int ballsInPlay = 0;
                std::vector<Transform> puffs; // trail puffs to create after the loop
                if (!state.ballOnPaddle)
                    objects.forEach<Transform, Breaker::Ball>([&](GameObject &ball, Transform &t, Breaker::Ball &b)
                                                              {
                        const float distance = std::hypot(b.vx, b.vy) * dt;
                        const int steps = std::max(1, static_cast<int>(std::ceil(distance / Breaker::MaxStep)));
                        const float stepDt = dt / static_cast<float>(steps);
                        for (int s = 0; s < steps; ++s)
                        {
                            t.x += b.vx * stepDt;
                            t.y += b.vy * stepDt;

                            objects.forEach<Transform, Breaker::Wall>([&](GameObject &, Transform &wt, Breaker::Wall &)
                                                                      { bounceOff(t, b, wt.getBounds()); });

                            if (b.vy > 0.0f && Collision::checkCollision(ball, *paddle))
                            {
                                // Where it lands on the paddle decides the angle, not how it came in.
                                const float rel = std::clamp((t.x + t.width * 0.5f - paddleBox.x) / paddleBox.w, 0.0f, 1.0f);
                                const float angle = (rel * 2.0f - 1.0f) * Breaker::MaxBounceAngle;
                                const float speed = std::hypot(b.vx, b.vy);
                                b.vx = std::sin(angle) * speed;
                                b.vy = -std::cos(angle) * speed;
                                t.y = paddleBox.y - t.height - 0.5f;
                                if (verify)
                                    state.aimSide = -state.aimSide;
                            }

                            bool hitBrick = false;
                            objects.forEach<Transform, Breaker::Brick>([&](GameObject &brick, Transform &bt, Breaker::Brick &)
                                                                       {
                                if (hitBrick || !brick.active || !bounceOff(t, b, bt.getBounds()))
                                    return;
                                hitBrick = true; // one brick per sub-step keeps corner hits sane
                                Event hit;
                                hit.type = Breaker::BrickHit;
                                hit.source = EventObjects::of(ball);
                                hit.target = EventObjects::of(brick);
                                events.raise(std::move(hit)); });
                        }

                        if (t.y > Breaker::ViewHeight)
                        {
                            ball.active = false; // gone from every later forEach this frame
                            objects.destroy(ball.getId());
                            return;
                        }
                        b.trailTimer -= dt;
                        if (b.trailTimer <= 0.0f && dt > 0.0f)
                        {
                            b.trailTimer = Breaker::TrailEvery;
                            puffs.push_back(t);
                        }
                        ++ballsInPlay; });
                for (const Transform &at : puffs)
                    trailPuff(at);

                // ---- every ball lost: a Death of the paddle (lives, respawn, game over) ----
                if (!state.ballOnPaddle && ballsInPlay == 0 && !state.deathPending)
                {
                    state.deathPending = true;
                    gameplay.raiseDeath(*paddle, nullptr, "ball lost");
                }
            }

            Art::updateParticles(objects, dt, Breaker::ViewHeight);

            // ---- HUD ----
            hud.update(objects, state.score, state.lives, "MULTIBALL", state.multiballCooldown <= 0.0f,
                       1.0f - state.multiballCooldown / Breaker::MultiballCooldown,
                       playerTime.isPaused() && state.phase == Phase::Playing, state.clock);
            const bool blinkOn = static_cast<int>(SDL_GetTicks() / 450) % 2 == 0;
            serveText.set(objects, state.phase == Phase::Playing && state.ballOnPaddle && blinkOn ? "SPACE TO SERVE" : "");

            if (verify && !shotPrefix.empty() && !midShotTaken && verifyStage == 0 && state.splits >= 2 && verifyClock > 12.0f)
            {
                midShotTaken = true;
                Arcade::saveScreenshot(engine.getRenderer().getHandle(), shotPrefix + "_play.bmp");
            }

            if (frame % 15 == 0)
            {
                char title[200];
                std::snprintf(title, sizeof(title), "Brick Breaker | score %d | pool %zu/%zu (peak %zu)%s",
                              state.score, objects.poolInUse(), objects.poolCapacity(), objects.poolPeakUsage(),
                              playerTime.isPaused() ? " | PAUSED" : "");
                SDL_SetWindowTitle(engine.getWindow().getHandle(), title);
            }
        });

    if (!verifyError.empty())
    {
        std::cerr << "breaker verify FAILED: " << verifyError << '\n';
        return 1;
    }
    return 0;
}
