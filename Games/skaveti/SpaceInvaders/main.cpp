// Space Invaders on the Group 4 engine (Milestone 5, second game).
// Engine pieces in use: pooled GameObjectManager, components, physics integration on the
// player and world timelines, Collision, EventManager, GameplayEvents (input intent, collision
// producer, Death -> Spawn chain), SpawnPoint, textured/animated sprites, pause/speed keys.
#include "InvadersLevel.h"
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
        bool fire = false;
    };

    struct State
    {
        Phase phase = Phase::Playing;
        int score = 0;
        int lives = Invaders::StartingLives;
        int remaining = 0;
        int direction = 1;
        float fireCooldown = 0.0f;
        float spreadCooldown = 0.0f;
        float enemyFireTimer = Invaders::EnemyFireSlow;
        float shield = 0.0f;
        float clock = 0.0f;           // play time, drives animation and the hint fade
        bool spreadRequested = false;
        std::uint32_t playerId = 0;
        std::size_t levelObjects = 0; // objects alive right after the level is built
        int spreadsFired = 0;         // statistics for --verify
        int droppedSpawns = 0;        // spawns refused because the pool was full
    };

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

    Engine engine("Space Invaders - Milestone 5", 1280, 720);
    GameObjectManager &objects = engine.getObjects();
    EventManager &events = engine.getEvents();
    Camera &camera = engine.getCamera();
    Timeline &playerTime = engine.getTimeline(Engine::PlayerTime);

    // Milestone 5: all GameObjects of this game live in one fixed block.
    objects.usePool(Invaders::PoolCapacity);
    objects.setReferenceResolution(static_cast<int>(Invaders::ViewWidth), static_cast<int>(Invaders::ViewHeight));
    objects.setScaleMode(ScaleMode::Percentage);
    engine.getRenderer().setClearColor(SDL_Color{5, 7, 15, 255});
    camera.setViewport(Invaders::ViewWidth, Invaders::ViewHeight);

    // ------------------------------------------------------------------ art (made once)
    Art::TextureBank bank(engine.getRenderer().getHandle());
    SDL_Texture *font = Art::Font::make(bank);
    SDL_Texture *solid = bank.solid();
    SDL_Texture *glow = bank.glow();
    SDL_Texture *kindTex[3];
    for (int k = 0; k < 3; ++k)
        kindTex[k] = bank.pixelArt(Invaders::KindArt[k], {{'#', {255, 255, 255, 255}}, {'o', {16, 20, 38, 255}}});
    SDL_Texture *shipTex = bank.pixelArt(Invaders::ShipArt, {{'#', {226, 232, 240, 255}}, {'o', Art::Color::Accent}, {'e', Art::Color::Danger}});
    SDL_Texture *enemyShotTex = bank.pixelArt(Invaders::EnemyShotArt, {{'#', {255, 255, 255, 255}}});
    // Player bolt: a bright capsule with a soft cyan edge.
    SDL_Texture *boltTex = bank.paint(6, 24, true, [](int x, int y)
                                      {
        const float across = 1.0f - std::fabs((static_cast<float>(x) - 2.5f) / 3.0f);
        const float along = std::clamp(std::min(static_cast<float>(y), 23.0f - static_cast<float>(y)) / 4.0f, 0.0f, 1.0f);
        const float a = std::clamp(across * along, 0.0f, 1.0f);
        const SDL_Color c = Art::mix(Art::Color::Accent, SDL_Color{255, 255, 255, 255}, across);
        return SDL_Color{c.r, c.g, c.b, static_cast<Uint8>(255.0f * a)}; });
    // Sky: dark navy gradient, two faint nebulae, darker corners.
    SDL_Texture *skyTex = bank.paint(320, 180, true, [](int x, int y)
                                     {
        const float u = static_cast<float>(x) / 319.0f, v = static_cast<float>(y) / 179.0f;
        SDL_Color c = Art::mix(SDL_Color{6, 8, 18, 255}, SDL_Color{13, 19, 40, 255}, v);
        auto nebula = [&](float cx, float cy, float r, SDL_Color tint, float strength)
        {
            const float d = std::hypot((u - cx) * 1.6f, v - cy) / r;
            c = Art::mix(c, tint, strength * std::exp(-d * d * 2.5f));
        };
        nebula(0.22f, 0.30f, 0.45f, SDL_Color{58, 38, 104, 255}, 0.55f);
        nebula(0.80f, 0.62f, 0.40f, SDL_Color{16, 66, 86, 255}, 0.45f);
        const float vignette = std::clamp(std::hypot(u - 0.5f, v - 0.5f) * 1.25f, 0.0f, 1.0f);
        c = Art::mix(c, SDL_Color{2, 3, 8, 255}, vignette * vignette * 0.8f);
        return c; });

    GameplayEvents gameplay(events, objects, camera);
    State state;
    std::mt19937 rng(481581u);

    Arcade::Hud hud;

    // ------------------------------------------------------------------ level
    auto buildLevel = [&]()
    {
        // Restart path: clear() hands every object back to the pool; the block is kept.
        objects.clear();
        gameplay.resetTransientState();
        state = State{};

        Art::quad(objects, "sky", skyTex, 0.0f, 0.0f, Invaders::ViewWidth, Invaders::ViewHeight, SDL_Color{255, 255, 255, 255}, -20);

        // Stars drift down on the world timeline (they keep moving while the player is paused)
        // and wrap at the bottom. Two depths: small and slow, larger and faster.
        std::mt19937 starRng(7u); // same sky every run
        std::uniform_real_distribution<float> sx(0.0f, Invaders::ViewWidth), sy(0.0f, Invaders::ViewHeight), unit(0.0f, 1.0f);
        for (int i = 0; i < Invaders::StarCount; ++i)
        {
            const bool near = i % 4 == 0;
            const float size = near ? 3.0f : 2.0f;
            GameObject &star = Art::quad(objects, "star", solid, sx(starRng), sy(starRng), size, size, SDL_Color{200, 215, 255, 255}, -10);
            PhysicsBody &body = star.add<PhysicsBody>(Engine::WorldTime, false);
            body.velocityY = near ? 26.0f : 9.0f;
            star.add<Invaders::Star>(0.6f + unit(starRng) * 1.8f, unit(starRng) * 6.28f, static_cast<Uint8>(near ? 220.0f : 120.0f + unit(starRng) * 80.0f));
        }

        for (int row = 0; row < Invaders::Rows; ++row)
        {
            const int kind = Invaders::kindOfRow(row);
            for (int column = 0; column < Invaders::Columns; ++column)
            {
                GameObject &invader = objects.create("invader");
                invader.add<Transform>(
                    Invaders::FormationLeft + static_cast<float>(column) * (Invaders::InvaderWidth + Invaders::InvaderGapX),
                    Invaders::FormationTop + static_cast<float>(row) * (Invaders::InvaderHeight + Invaders::InvaderGapY),
                    Invaders::InvaderWidth, Invaders::InvaderHeight);
                Sprite &sprite = invader.add<Sprite>(kindTex[kind], 2);
                sprite.color = Invaders::KindColor[kind];
                sprite.layer = 1;
                invader.add<Collider>(0.0f, 0.0f, 0.0f, 0.0f, true);
                invader.add<PhysicsBody>(Engine::PlayerTime, false);
                invader.add<Invaders::Invader>(row, column, Invaders::pointsForRow(row));
            }
        }
        state.remaining = Invaders::Rows * Invaders::Columns;

        const float startX = (Invaders::ViewWidth - Invaders::PlayerWidth) * 0.5f;
        GameObject &spawn = objects.create("spawn-point");
        spawn.add<Transform>(startX, Invaders::PlayerY, 8.0f, 8.0f);
        spawn.add<SpawnPoint>("start");

        GameObject &player = Art::quad(objects, "ship", shipTex, startX, Invaders::PlayerY, Invaders::PlayerWidth,
                                       Invaders::PlayerHeight, SDL_Color{255, 255, 255, 255}, 2);
        player.add<Collider>(0.08f, 0.08f, 0.15f, 0.0f);
        player.add<PhysicsBody>(Engine::PlayerTime, false);
        player.add<PlayerInput>(Invaders::PlayerSpeed, 0.0f);
        player.add<PlayerIntent>(); // InputSystem raises Input events for objects with both
        state.playerId = player.getId();

        Art::quad(objects, "ground", solid, 0.0f, Invaders::GroundY, Invaders::ViewWidth, 2.0f, Art::withAlpha(Art::Color::Accent, 70), 0);

        Arcade::Hud::Setup setup;
        setup.viewWidth = Invaders::ViewWidth;
        setup.bottom = Invaders::HudBottom;
        setup.hintY = Invaders::GroundY + 14.0f;
        setup.lives = Invaders::StartingLives;
        setup.lifeIcon = shipTex;
        setup.hint = "A D MOVE   SPACE FIRE   A+D SPREAD";
        hud.build(objects, font, solid, setup);

        state.levelObjects = objects.size();
    };

    auto finish = [&](Phase phase)
    {
        if (state.phase != Phase::Playing)
            return;
        state.phase = phase;
        hud.showResult(objects, phase == Phase::Won, phase == Phase::Won ? "WAVE CLEARED" : "GAME OVER", state.score);
        // Freeze the play field (stars keep drifting on the world timeline).
        objects.forEach<PhysicsBody>([](GameObject &object, PhysicsBody &body)
                                     {
            if (!object.has<Invaders::Star>())
                body.velocityX = body.velocityY = 0.0f; });
    };

    // Bullets and particles are the objects created and destroyed during play. tryCreate()
    // returns nullptr when the pool is full: the shot or the particle is simply skipped.
    auto spawnBullet = [&](float centerX, float y, float velocityX, float velocityY, bool fromPlayer)
    {
        GameObject *bullet = objects.tryCreate(fromPlayer ? "player-bolt" : "enemy-shot");
        if (!bullet)
        {
            ++state.droppedSpawns;
            return false;
        }
        const float w = fromPlayer ? Invaders::BulletWidth : Invaders::EnemyBulletWidth;
        const float h = fromPlayer ? Invaders::BulletHeight : Invaders::EnemyBulletHeight;
        bullet->add<Transform>(centerX - w * 0.5f, y, w, h);
        Sprite &sprite = fromPlayer ? bullet->add<Sprite>(boltTex) : bullet->add<Sprite>(enemyShotTex, 2);
        sprite.color = fromPlayer ? SDL_Color{255, 255, 255, 255} : Art::Color::Danger;
        sprite.layer = 3;
        bullet->add<Collider>(0.0f, 0.0f, 0.0f, 0.0f, true);
        PhysicsBody &body = bullet->add<PhysicsBody>(Engine::PlayerTime, false);
        body.velocityX = velocityX;
        body.velocityY = velocityY;
        bullet->add<Invaders::Bullet>(fromPlayer);
        return true;
    };

    auto explode = [&](const Transform &at, SDL_Color color, int shards)
    {
        const float cx = at.x + at.width * 0.5f, cy = at.y + at.height * 0.5f;
        if (GameObject *flash = objects.tryCreate("flash"))
        {
            flash->add<Transform>(cx - 40.0f, cy - 40.0f, 80.0f, 80.0f);
            Sprite &s = flash->add<Sprite>(glow);
            s.color = Art::withAlpha(color, 200);
            s.layer = 4;
            flash->add<Art::Particle>(0.22f, 200);
        }
        std::uniform_real_distribution<float> angle(0.0f, 6.2832f), speed(90.0f, 260.0f);
        for (int i = 0; i < shards; ++i)
        {
            GameObject *shard = objects.tryCreate("shard");
            if (!shard)
            {
                ++state.droppedSpawns;
                return;
            }
            shard->add<Transform>(cx - 2.0f, cy - 2.0f, 4.0f, 4.0f);
            Sprite &s = shard->add<Sprite>(solid);
            s.color = color;
            s.layer = 4;
            PhysicsBody &body = shard->add<PhysicsBody>(Engine::PlayerTime, false);
            const float a = angle(rng), v = speed(rng);
            body.velocityX = std::cos(a) * v;
            body.velocityY = std::sin(a) * v;
            shard->add<Art::Particle>(0.55f, 255);
        }
    };

    // ------------------------------------------------------------------ event handlers
    // Chord action: the engine's chord system raises this Input event; the handler only records the wish.
    // A chord pressed while the player timeline is paused is dropped, so it cannot fire on resume.
    Arcade::registerMoveChord(Invaders::SpreadShotAction);
    events.subscribe(EventTypes::Input, [&](const Event &event)
                     {
        if (playerTime.isPaused())
            return;
        const auto *input = std::get_if<InputEvent>(&event.payload);
        if (input && input->value != 0.0f && Arcade::isMoveChord(input->action, Invaders::SpreadShotAction))
            state.spreadRequested = true; });

    events.subscribe(Invaders::InvaderHit, [&](const Event &event)
                     {
        GameObject *bullet = EventObjects::resolve(objects, event.source);
        GameObject *invader = EventObjects::resolve(objects, event.target);
        // Two bullets can hit one invader in the same frame; the second event finds it inactive.
        if (!bullet || !invader || !bullet->active || !invader->active)
            return;
        bullet->active = false;
        invader->active = false;
        objects.destroy(bullet->getId());
        objects.destroy(invader->getId());
        explode(*invader->get<Transform>(), invader->get<Sprite>()->color, Invaders::ShardsPerKill);
        state.score += invader->get<Invaders::Invader>()->points;
        if (--state.remaining == 0)
            finish(Phase::Won); });

    GameplayEvents::Rules rules;
    rules.onCollision = [&](GameObject &player, GameObject &other, const Event &)
    {
        if (state.phase != Phase::Playing)
            return;
        if (other.has<Invaders::Invader>())
        {
            finish(Phase::Lost); // an invader reached the ship
            return;
        }
        const Invaders::Bullet *bullet = other.get<Invaders::Bullet>();
        if (!bullet || bullet->fromPlayer || !other.active)
            return;
        other.active = false;
        objects.destroy(other.getId());
        if (state.shield <= 0.0f)
        {
            explode(*player.get<Transform>(), Art::Color::Danger, 12);
            gameplay.raiseDeath(player, &other, "shot");
        }
    };
    rules.onDeath = [&](GameObject &, const Event &) -> std::optional<std::string>
    {
        if (--state.lives <= 0)
        {
            finish(Phase::Lost);
            return std::nullopt; // no respawn
        }
        return std::string("start"); // the engine moves the ship to this SpawnPoint
    };
    rules.onSpawned = [&](GameObject &, const Event &)
    { state.shield = Invaders::RespawnShield; };
    gameplay.setRules(std::move(rules));

    buildLevel();

    // ------------------------------------------------------------------ --verify support
    // A scripted player. It only decides Controls and raises the chord event; all rules run
    // through the same code as a human game.
    auto botControls = [&](bool aggressive)
    {
        Controls controls;
        GameObject *player = objects.find(state.playerId);
        if (!player || !aggressive)
            return controls;
        const Transform &pt = *player->get<Transform>();
        const float center = pt.x + pt.width * 0.5f;

        float dodge = 0.0f;
        objects.forEach<Transform, Invaders::Bullet>([&](GameObject &, Transform &t, Invaders::Bullet &b)
                                                     {
            if (b.fromPlayer || t.y > pt.y || pt.y - t.y > 190.0f)
                return;
            const float bx = t.x + t.width * 0.5f;
            if (std::fabs(bx - center) < pt.width * 0.5f + 18.0f)
                dodge = bx < center ? 1.0f : -1.0f; });

        float bestY = -1.0f, target = center;
        objects.forEach<Transform, Invaders::Invader, PhysicsBody>(
            [&](GameObject &, Transform &t, Invaders::Invader &, PhysicsBody &body)
            {
                const float lead = body.velocityX * ((pt.y - t.y) / Invaders::PlayerBulletSpeed);
                const float x = t.x + t.width * 0.5f + lead;
                const float rank = t.y * 4.0f - std::fabs(x - center);
                if (rank > bestY)
                {
                    bestY = rank;
                    target = x;
                }
            });
        if (dodge != 0.0f)
            controls.axis = dodge;
        else if (std::fabs(target - center) > 6.0f)
            controls.axis = target < center ? -1.0f : 1.0f;
        controls.fire = true;
        if (state.spreadCooldown <= 0.0f)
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
    int firstSpreads = 0;
    std::size_t firstPeak = 0;
    // Pause check (stage 0, first frames): while paused the bot keeps pressing Space and A + D;
    // nothing may fire, and no request may be left over for after the resume.
    constexpr int PauseCheckFrames = 30;
    int pauseCheckFrame = 0;      // 0 = not started, 1..PauseCheckFrames = paused, -1 = done
    int pausedSpreads = 0;
    std::size_t pausedBolts = 0;
    auto countPlayerBolts = [&]
    {
        std::size_t n = 0;
        objects.forEach<Invaders::Bullet>([&](GameObject &, Invaders::Bullet &b)
                                          { n += b.fromPlayer ? 1 : 0; });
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
            const float dt = engine.getFrameDelta(Engine::PlayerTime);  // 0 while paused
            const float worldDt = engine.getFrameDelta(Engine::WorldTime);

            if (verify)
            {
                ++verifyFrames;
                verifyClock += dt;
                if (!objects.usesPool() || objects.poolInUse() != objects.size() ||
                    objects.poolInUse() > Invaders::PoolCapacity)
                    verifyFail("pool and manager disagree about live objects");
                if (verifyClock > 400.0f)
                    verifyFail("stage " + std::to_string(verifyStage) + " did not finish in time");

                if (verifyStage == 0 && pauseCheckFrame == 0 && state.phase == Phase::Playing)
                {
                    pausedSpreads = state.spreadsFired;
                    pausedBolts = countPlayerBolts();
                    playerTime.pause();
                    pauseCheckFrame = 1;
                }
                else if (pauseCheckFrame > 0)
                {
                    if (state.spreadsFired != pausedSpreads || countPlayerBolts() > pausedBolts)
                        verifyFail("the ship fired while the game was paused");
                    if (state.spreadRequested)
                        verifyFail("a chord pressed while paused was kept for after the resume");
                    if (++pauseCheckFrame > PauseCheckFrames)
                    {
                        playerTime.unpause();
                        pauseCheckFrame = -1;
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
                    firstSpreads = state.spreadsFired;
                    firstPeak = objects.poolPeakUsage();
                    if (state.score <= 0)
                        verifyFail("the scripted player scored nothing");
                    if (pauseCheckFrame != -1)
                        verifyFail("the pause check did not finish");
                    if (state.spreadsFired == 0)
                        verifyFail("the spread-shot chord never fired");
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
                    if (objects.size() != state.levelObjects || objects.poolInUse() != state.levelObjects ||
                        state.score != 0 || state.lives != Invaders::StartingLives)
                        verifyFail("restart did not return the game to its starting state");
                    if (++verifyStage == 2)
                    {
                        std::cout << "invaders verify: first run " << (firstResult == Phase::Won ? "WON" : "LOST")
                                  << " with score " << firstScore << " and " << firstSpreads << " spread shots, pause check OK, idle run LOST, level objects "
                                  << state.levelObjects << ", pool peak " << firstPeak << "/"
                                  << objects.poolCapacity() << ", spawns refused " << state.droppedSpawns
                                  << ", frames " << verifyFrames << '\n';
                        Arcade::requestQuit();
                    }
                }
                return;
            }

            state.clock += dt;

            // ---- background: stars twinkle and wrap (world timeline, runs while paused) ----
            objects.forEach<Transform, Sprite, Invaders::Star>([&](GameObject &, Transform &t, Sprite &s, Invaders::Star &star)
                                                               {
                star.phase += star.twinkleRate * worldDt;
                const float k = 0.55f + 0.45f * std::sin(star.phase);
                s.color.a = static_cast<Uint8>(static_cast<float>(star.brightness) * k);
                if (t.y > Invaders::ViewHeight)
                    t.y -= Invaders::ViewHeight + 4.0f; });

            const bool paused = playerTime.isPaused();
            GameObject *player = objects.find(state.playerId);
            if (state.phase == Phase::Playing && player)
            {
                Transform &pt = *player->get<Transform>();
                PhysicsBody &body = *player->get<PhysicsBody>();
                const PlayerInput &input = *player->get<PlayerInput>();

                // ---- input: event-driven intent, or the script in --verify ----
                Controls controls;
                if (verify)
                    controls = botControls(verifyStage == 0);
                else
                {
                    // Left and Right together give axis 0, so the chord also holds the ship still.
                    controls.axis = input.horizontalAxis();
                    controls.fire = input.jumpPressed();
                }

                body.velocityX = controls.axis * input.moveSpeed;
                pt.x = std::clamp(pt.x, Invaders::SideMargin, Invaders::ViewWidth - Invaders::SideMargin - pt.width);

                state.fireCooldown -= dt;
                state.spreadCooldown -= dt;
                state.shield -= dt;
                player->get<Sprite>()->visible = state.shield <= 0.0f || (frame / 5) % 2 == 0;

                const float muzzleX = pt.x + pt.width * 0.5f;
                const float muzzleY = pt.y - Invaders::BulletHeight;
                // No actions while paused; a request left from the pause is discarded below.
                if (!paused && state.spreadRequested && state.spreadCooldown <= 0.0f)
                {
                    // Chord action: a fan of bolts, on its own cooldown.
                    for (int i = 0; i < Invaders::SpreadBullets; ++i)
                    {
                        const float angle = static_cast<float>(i - Invaders::SpreadBullets / 2) * Invaders::SpreadAngleStep;
                        spawnBullet(muzzleX, muzzleY, std::sin(angle) * Invaders::PlayerBulletSpeed,
                                    -std::cos(angle) * Invaders::PlayerBulletSpeed, true);
                    }
                    state.spreadCooldown = Invaders::SpreadCooldown;
                    state.fireCooldown = Invaders::FireCooldown;
                    ++state.spreadsFired;
                }
                else if (!paused && controls.fire && state.fireCooldown <= 0.0f)
                {
                    spawnBullet(muzzleX, muzzleY, 0.0f, -Invaders::PlayerBulletSpeed, true);
                    state.fireCooldown = Invaders::FireCooldown;
                }
                state.spreadRequested = false;

                // ---- formation: march, turn at the walls, step down, animate ----
                float minX = Invaders::ViewWidth, maxX = 0.0f, maxY = 0.0f;
                objects.forEach<Transform, Invaders::Invader>([&](GameObject &, Transform &t, Invaders::Invader &)
                                                              {
                    minX = std::min(minX, t.x);
                    maxX = std::max(maxX, t.x + t.width);
                    maxY = std::max(maxY, t.y + t.height); });
                const bool turn = (state.direction > 0 && maxX >= Invaders::ViewWidth - Invaders::SideMargin) ||
                                  (state.direction < 0 && minX <= Invaders::SideMargin);
                if (turn)
                    state.direction = -state.direction;
                const int killed = Invaders::Rows * Invaders::Columns - state.remaining;
                const float speed = Invaders::MarchSpeed + Invaders::MarchSpeedPerKill * static_cast<float>(killed);
                const int animFrame = static_cast<int>(state.clock * speed / 40.0f) % 2; // faster march, faster legs
                objects.forEach<Transform, PhysicsBody, Sprite, Invaders::Invader>(
                    [&](GameObject &, Transform &t, PhysicsBody &b, Sprite &s, Invaders::Invader &)
                    {
                        b.velocityX = static_cast<float>(state.direction) * speed;
                        if (turn)
                            t.y += Invaders::DropStep;
                        s.frame = animFrame;
                    });
                if (maxY + (turn ? Invaders::DropStep : 0.0f) >= Invaders::LoseLineY)
                    finish(Phase::Lost);

                // ---- enemy fire: the lowest invader of a random column shoots ----
                state.enemyFireTimer -= dt;
                if (state.enemyFireTimer <= 0.0f && state.remaining > 0)
                {
                    Transform *lowest[Invaders::Columns] = {};
                    int columns[Invaders::Columns], count = 0;
                    objects.forEach<Transform, Invaders::Invader>([&](GameObject &, Transform &t, Invaders::Invader &inv)
                                                                  {
                        if (!lowest[inv.column] || t.y > lowest[inv.column]->y)
                            lowest[inv.column] = &t; });
                    for (int c = 0; c < Invaders::Columns; ++c)
                        if (lowest[c])
                            columns[count++] = c;
                    const Transform &shooter = *lowest[columns[std::uniform_int_distribution<int>(0, count - 1)(rng)]];
                    spawnBullet(shooter.x + shooter.width * 0.5f, shooter.y + shooter.height + 2.0f,
                                0.0f, Invaders::EnemyBulletSpeed, false);
                    const float left = static_cast<float>(state.remaining) / static_cast<float>(Invaders::Rows * Invaders::Columns);
                    state.enemyFireTimer = Invaders::EnemyFireFast + (Invaders::EnemyFireSlow - Invaders::EnemyFireFast) * left;
                }

                // ---- bullets: leave the screen, or hit an invader ----
                const int shotFrame = static_cast<int>(state.clock * 10.0f) % 2;
                objects.forEach<Transform, Sprite, Invaders::Bullet>([&](GameObject &bullet, Transform &t, Sprite &s, Invaders::Bullet &b)
                                                                     {
                    if (t.y + t.height < Invaders::HudBottom || t.y > Invaders::GroundY || t.x < -20.0f || t.x > Invaders::ViewWidth + 20.0f)
                    {
                        bullet.active = false;
                        objects.destroy(bullet.getId());
                        return;
                    }
                    if (!b.fromPlayer)
                    {
                        s.frame = shotFrame;
                        return;
                    }
                    objects.forEach<Invaders::Invader>([&](GameObject &invader, Invaders::Invader &)
                                                       {
                        if (!Collision::checkCollision(bullet, invader))
                            return;
                        Event hit;
                        hit.type = Invaders::InvaderHit;
                        hit.source = EventObjects::of(bullet);
                        hit.target = EventObjects::of(invader);
                        events.raise(std::move(hit)); }); });

                // ---- ship contacts (enemy shots, invaders) become Collision events ----
                gameplay.produceCollisions(state.playerId);
            }

            Art::updateParticles(objects, dt, Invaders::ViewHeight);

            // ---- HUD ----
            hud.update(objects, state.score, state.lives, "SPREAD", state.spreadCooldown <= 0.0f,
                       1.0f - state.spreadCooldown / Invaders::SpreadCooldown,
                       playerTime.isPaused() && state.phase == Phase::Playing, state.clock);

            if (verify && !shotPrefix.empty() && !midShotTaken && verifyStage == 0 && verifyClock > 9.0f)
            {
                midShotTaken = true;
                Arcade::saveScreenshot(engine.getRenderer().getHandle(), shotPrefix + "_play.bmp");
            }

            if (frame % 15 == 0)
            {
                char title[200];
                std::snprintf(title, sizeof(title), "Space Invaders | score %d | pool %zu/%zu (peak %zu)%s",
                              state.score, objects.poolInUse(), objects.poolCapacity(), objects.poolPeakUsage(),
                              playerTime.isPaused() ? " | PAUSED" : "");
                SDL_SetWindowTitle(engine.getWindow().getHandle(), title);
            }
        });

    if (!verifyError.empty())
    {
        std::cerr << "invaders verify FAILED: " << verifyError << '\n';
        return 1;
    }
    return 0;
}
