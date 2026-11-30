// Space Invaders - Milestone 5 (CSC 481), Yeva
//
// What this game shows off from the shared engine:
//   * Pool allocator: every GameObject lives in one fixed pool (objects.usePool). Bullets and bombs
//     are created with tryCreate(), so a full pool just means "no shot", and the pool meter at the
//     bottom right shows how full it is (see the window title too).
//   * Input chord: A + Space (or Left Arrow + Space) raises a "spread_shot" Input event. Both keys already
//     do something alone: A / Left moves, Space fires a normal shot. The chord keeps those actions
//     (preserve, not consume); the handler below upgrades that frame's shot to a three bullet spread.
//   * Events: gameUpdate only raises events (fire, invader hit, player hit, game over). The subscribed
//     handlers are where the game rules actually happen.
//
// Controls: A/D or Left/Right move, Space (or W/Up) fire, A+Space spread shot, R restart,
// P pause, 1/2/3 slow/normal/fast time (engine keys).

#include "InvadersLevel.h"

#include "Components.h"
#include "Engine.h"
#include "EventObjects.h"
#include "GamePlayEvents.h"
#include "InputSystem.h"
#include "PlayerIntent.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <map>
#include <random>
#include <string>
#include <utility>
#include <variant>
#include <vector>

using namespace Invaders;

namespace
{
    enum class State
    {
        Playing,
        Won,
        Lost
    };

    constexpr float BarX = ViewWidth - 270.0f;
    constexpr float BarY = ViewHeight - 24.0f;
    constexpr float BarW = 240.0f;
    constexpr float BarH = 10.0f;
}

int main(int, char *[])
{
    Engine engine("Space Invaders", static_cast<int>(ViewWidth), static_cast<int>(ViewHeight));
    GameObjectManager &objects = engine.getObjects();
    Camera &camera = engine.getCamera();
    EventManager &events = engine.getEvents();
    Timeline &playerTime = engine.getTimeline(Engine::PlayerTime);

    // Pool first, while the manager is still empty: from here on every object is pooled.
    objects.usePool(PoolCapacity);
    objects.setReferenceResolution(static_cast<int>(ViewWidth), static_cast<int>(ViewHeight));
    objects.setScaleMode(ScaleMode::Percentage);
    camera.setViewport(ViewWidth, ViewHeight);
    camera.setBounds(0.0f, 0.0f, ViewWidth, ViewHeight);

    // Chord: both keys already act on their own (A moves, Space fires). Arrow keys work the same way.
    InputSystem::clearChords();
    InputSystem::registerChord(ChordSpread, {SDL_SCANCODE_A, SDL_SCANCODE_SPACE});
    InputSystem::registerChord(ChordSpreadArrow, {SDL_SCANCODE_LEFT, SDL_SCANCODE_SPACE});

    // ---------------------------------------------------------------- game state
    State state = State::Playing;
    int score = 0;
    int lives = MaxLives;
    int aliveInvaders = 0;
    int totalInvaders = 0;
    int droppedShots = 0; // shots that could not be fired because the pool was full
    float invulnerable = 0.0f;
    float fireCooldown = 0.0f;
    float enemyTimer = 1.2f;
    float direction = 1.0f;
    bool wantNormal = false; // set by the Input handler, used by gameUpdate
    bool wantSpread = false;
    std::string message = "A/D move | Space fire | A+Space spread shot | R restart";
    std::mt19937 rng(20241129u);

    std::uint32_t playerId = 0;
    std::uint32_t fillId = 0;
    std::uint32_t peakId = 0;
    std::vector<std::uint32_t> lifeIds;

    // ---------------------------------------------------------------- helpers
    const auto raise = [&](EventType type, const GameObject *source, const GameObject *target,
                           EventPayload payload = {})
    {
        Event event;
        event.type = type;
        if (source)
            event.source = EventObjects::of(*source);
        if (target)
            event.target = EventObjects::of(*target);
        event.payload = std::move(payload);
        events.raise(std::move(event));
    };

    const auto kill = [&](GameObject &object)
    {
        object.active = false; // stops it counting for anything else this frame
        objects.destroy(object.getId());
    };

    // Returns false when the pool is full. A bullet is a luxury, so the game just goes on without it.
    const auto spawnBullet = [&](float x, float y, float vx, float vy, bool fromPlayer) -> bool
    {
        GameObject *bullet = objects.tryCreate(fromPlayer ? "shot" : "bomb");
        if (!bullet)
        {
            if (fromPlayer)
                ++droppedShots;
            return false;
        }
        bullet->add<Transform>(x, y, BulletW, BulletH);
        Sprite &sprite = bullet->add<Sprite>(fromPlayer ? SDL_Color{255, 240, 120, 255} : SDL_Color{255, 90, 90, 255});
        sprite.layer = 3;
        PhysicsBody &body = bullet->add<PhysicsBody>(Engine::PlayerTime, false);
        body.velocityX = vx;
        body.velocityY = vy;
        bullet->add<Bullet>(fromPlayer);
        return true;
    };

    const auto buildLevel = [&]()
    {
        GameObject &background = objects.create("background");
        background.add<Transform>(0.0f, 0.0f, ViewWidth, ViewHeight);
        background.add<Sprite>(SDL_Color{8, 8, 28, 255}).layer = 0;

        const float formationWidth = Cols * InvaderW + (Cols - 1) * InvaderGapX;
        const float startX = (ViewWidth - formationWidth) * 0.5f;
        const SDL_Color rowColors[Rows] = {
            {255, 120, 200, 255}, {190, 130, 255, 255}, {110, 200, 255, 255}, {120, 255, 170, 255}};
        totalInvaders = 0;
        for (int row = 0; row < Rows; ++row)
        {
            for (int col = 0; col < Cols; ++col)
            {
                GameObject *invader = objects.tryCreate("invader");
                if (!invader)
                    continue;
                invader->add<Transform>(startX + col * (InvaderW + InvaderGapX),
                                        FormationTop + row * (InvaderH + InvaderGapY), InvaderW, InvaderH);
                invader->add<Sprite>(rowColors[row]).layer = 2;
                invader->add<Invader>(row, col, pointsForRow(row));
                ++totalInvaders;
            }
        }
        aliveInvaders = totalInvaders;

        GameObject &player = objects.create("player");
        player.add<Transform>((ViewWidth - PlayerW) * 0.5f, PlayerY, PlayerW, PlayerH);
        player.add<Sprite>(SDL_Color{255, 255, 255, 255}).layer = 4;
        player.add<PhysicsBody>(Engine::PlayerTime, false);
        player.add<PlayerInput>(PlayerSpeed, 0.0f);
        player.add<PlayerIntent>(); // movement comes from Input events
        playerId = player.getId();

        lifeIds.clear();
        for (int i = 0; i < MaxLives; ++i)
        {
            GameObject &icon = objects.create("life");
            icon.add<Transform>(20.0f + i * 32.0f, 20.0f, 22.0f, 22.0f);
            icon.add<Sprite>(SDL_Color{255, 120, 170, 255}).layer = 10;
            icon.add<LifeIcon>(i);
            lifeIds.push_back(icon.getId());
        }

        // Pool meter: dark bar, coloured fill (slots in use) and a thin mark at the peak.
        GameObject &barBack = objects.create("pool-bar");
        barBack.add<Transform>(BarX, BarY, BarW, BarH);
        barBack.add<Sprite>(SDL_Color{60, 60, 80, 255}).layer = 10;
        GameObject &fill = objects.create("pool-fill");
        fill.add<Transform>(BarX, BarY, 0.0f, BarH);
        fill.add<Sprite>(SDL_Color{90, 220, 120, 255}).layer = 11;
        fill.add<PoolMeter>(PoolMeter::Fill);
        fillId = fill.getId();
        GameObject &peak = objects.create("pool-peak");
        peak.add<Transform>(BarX, BarY - 3.0f, 3.0f, BarH + 6.0f);
        peak.add<Sprite>(SDL_Color{255, 255, 255, 255}).layer = 12;
        peak.add<PoolMeter>(PoolMeter::PeakMark);
        peakId = peak.getId();
    };

    const auto restart = [&]()
    {
        objects.clear(); // every object goes back to the pool; the reserved block is kept
        InputSystem::resetChords();
        score = 0;
        lives = MaxLives;
        state = State::Playing;
        invulnerable = 0.0f;
        fireCooldown = 0.0f;
        enemyTimer = 1.2f;
        direction = 1.0f;
        wantNormal = wantSpread = false;
        message = "A/D move | Space fire | A+Space spread shot | R restart";
        buildLevel();
    };

    buildLevel();

    // The shared GameplayEvents turns move_x Input events into PlayerIntent (and handles nothing else here).
    GameplayEvents gameplay(events, objects, camera);

    // ---------------------------------------------------------------- event handlers (the game rules)

    // Input: remember what was pressed. A chord arrives after that frame's normal events, so if both a
    // plain fire press and the chord show up together, gameUpdate fires ONE spread shot, not two shots.
    events.subscribe(EventTypes::Input, [&](const Event &event)
                     {
        const auto *input = std::get_if<InputEvent>(&event.payload);
        if (!input || state != State::Playing || playerTime.isPaused())
            return; // no shots while paused
        if (input->action == InputActions::JumpPressed && input->value != 0.0f)
            wantNormal = true;
        else if (input->action == ChordSpread || input->action == ChordSpreadArrow)
            wantSpread = true; });

    events.subscribe(EventFire, [&](const Event &event)
                     {
        GameObject *player = objects.find(playerId);
        if (!player || state != State::Playing)
            return;
        bool spread = false;
        if (const auto *fields = std::get_if<EventFields>(&event.payload))
        {
            const auto it = fields->find("spread");
            if (it != fields->end())
                if (const bool *value = std::get_if<bool>(&it->second))
                    spread = *value;
        }
        const Transform *t = player->get<Transform>();
        ShotVelocity pattern[3];
        const int count = shotPattern(spread, pattern);
        for (int i = 0; i < count; ++i)
            spawnBullet(t->x + PlayerW * 0.5f - BulletW * 0.5f, t->y - BulletH, pattern[i].vx, pattern[i].vy, true); });

    events.subscribe(EventInvaderHit, [&](const Event &event)
                     {
        GameObject *bullet = EventObjects::resolve(objects, event.source);
        GameObject *invader = EventObjects::resolve(objects, event.target);
        if (!bullet || !invader || !bullet->active || !invader->active)
            return; // already used up by another hit this frame
        if (const Invader *info = invader->get<Invader>())
            score += info->points;
        kill(*bullet);
        kill(*invader);
        --aliveInvaders;
        if (aliveInvaders <= 0 && state == State::Playing)
        {
            state = State::Won;
            message = "YOU WIN! Press R to play again";
        } });

    events.subscribe(EventPlayerHit, [&](const Event &event)
                     {
        GameObject *bomb = EventObjects::resolve(objects, event.source);
        if (!bomb || !bomb->active || state != State::Playing)
            return;
        kill(*bomb);
        if (invulnerable > 0.0f)
            return;
        --lives;
        invulnerable = InvulnerableTime;
        if (lives <= 0)
        {
            lives = 0;
            state = State::Lost;
            message = "GAME OVER! Press R to try again";
        } });

    events.subscribe(EventGameOver, [&](const Event &)
                     {
        if (state == State::Playing)
        {
            state = State::Lost;
            message = "They landed! Press R to try again";
        } });

    // ---------------------------------------------------------------- main loop
    std::string lastTitle;

    engine.run(
        [&](float)
        {
            float dt = static_cast<float>(playerTime.getLastDelta()); // 0 while paused
            if (dt > 0.1f)
                dt = 0.0f; // a window drag is not game time
            camera.setViewport(ViewWidth, ViewHeight);

            if (Input::isKeyJustPressed(SDL_SCANCODE_R))
                restart();

            GameObject *player = objects.find(playerId);

            if (player)
            {
                Transform *pt = player->get<Transform>();
                PhysicsBody *body = player->get<PhysicsBody>();
                PlayerInput *input = player->get<PlayerInput>();
                const PlayerIntent *intent = player->get<PlayerIntent>();
                input->enabled = state == State::Playing;
                body->velocityX = state == State::Playing ? intent->moveX * PlayerSpeed : 0.0f;
                pt->x = std::clamp(pt->x, 0.0f, ViewWidth - PlayerW);
                invulnerable = std::max(0.0f, invulnerable - dt);
                player->get<Sprite>()->color = (invulnerable > 0.0f && static_cast<int>(invulnerable * 10.0f) % 2 == 0)
                                                   ? SDL_Color{255, 90, 90, 255}
                                                   : SDL_Color{255, 255, 255, 255};
            }

            if (state == State::Playing && player)
            {
                // Fire: the handler only noted what was pressed; here we raise the Fire event.
                fireCooldown = std::max(0.0f, fireCooldown - dt);
                if ((wantNormal || wantSpread) && fireCooldown <= 0.0f)
                {
                    EventFields fields;
                    fields["spread"] = wantSpread;
                    raise(EventFire, player, player, fields);
                    fireCooldown = FireCooldown;
                }

                // Formation: slide sideways, drop and turn around at the edges.
                float minX = ViewWidth, maxX = 0.0f, lowest = 0.0f;
                objects.forEach<Invader, Transform>([&](GameObject &, Invader &, Transform &t)
                                                    {
                    minX = std::min(minX, t.x);
                    maxX = std::max(maxX, t.x + t.width);
                    lowest = std::max(lowest, t.y + t.height); });
                const float dx = direction * formationSpeed(aliveInvaders, totalInvaders) * dt;
                const bool hitEdge = (direction > 0.0f && maxX + dx > ViewWidth - SideMargin) ||
                                     (direction < 0.0f && minX + dx < SideMargin);
                if (hitEdge)
                {
                    direction = -direction;
                    objects.forEach<Invader, Transform>([&](GameObject &, Invader &, Transform &t)
                                                        { t.y += DropStep; });
                    lowest += DropStep;
                }
                else
                {
                    objects.forEach<Invader, Transform>([&](GameObject &, Invader &, Transform &t)
                                                        { t.x += dx; });
                }
                if (aliveInvaders > 0 && lowest >= PlayerY)
                    raise(EventGameOver, nullptr, nullptr);

                // Bombs: the lowest invader of a random column drops one now and then.
                enemyTimer -= dt;
                if (enemyTimer <= 0.0f && aliveInvaders > 0)
                {
                    int bombs = 0;
                    objects.forEach<Bullet>([&](GameObject &, Bullet &b)
                                            { bombs += b.fromPlayer ? 0 : 1; });
                    std::map<int, const Transform *> bottomOfColumn;
                    objects.forEach<Invader, Transform>([&](GameObject &, Invader &info, Transform &t)
                                                        {
                        auto it = bottomOfColumn.find(info.col);
                        if (it == bottomOfColumn.end() || it->second->y < t.y)
                            bottomOfColumn[info.col] = &t; });
                    if (bombs < MaxBombs && !bottomOfColumn.empty())
                    {
                        auto it = bottomOfColumn.begin();
                        std::advance(it, static_cast<long>(rng() % bottomOfColumn.size()));
                        const Transform *shooter = it->second;
                        spawnBullet(shooter->x + InvaderW * 0.5f - BulletW * 0.5f, shooter->y + InvaderH, 0.0f,
                                    BombSpeed, false);
                    }
                    enemyTimer = 0.6f + static_cast<float>(rng() % 900u) / 1000.0f;
                }
            }
            wantNormal = wantSpread = false;

            // Bullets: clean up the ones that left the screen, then look for hits (events, not direct changes).
            std::vector<GameObject *> shots;
            std::vector<GameObject *> bombs;
            objects.forEach<Bullet, Transform>([&](GameObject &object, Bullet &bullet, Transform &t)
                                               {
                if (t.y + t.height < -10.0f || t.y > ViewHeight + 10.0f || t.x < -20.0f || t.x > ViewWidth + 20.0f)
                {
                    kill(object);
                    return;
                }
                (bullet.fromPlayer ? shots : bombs).push_back(&object); });

            if (state == State::Playing)
            {
                std::vector<GameObject *> invaders;
                objects.forEach<Invader, Transform>([&](GameObject &object, Invader &, Transform &)
                                                    { invaders.push_back(&object); });
                for (GameObject *shot : shots)
                {
                    for (GameObject *invader : invaders)
                    {
                        if (!invader->active || !shot->active)
                            continue;
                        if (overlaps(shot->get<Transform>()->getBounds(), invader->get<Transform>()->getBounds()))
                        {
                            raise(EventInvaderHit, shot, invader);
                            break;
                        }
                    }
                }
                if (player)
                {
                    for (GameObject *bomb : bombs)
                        if (overlaps(bomb->get<Transform>()->getBounds(), player->get<Transform>()->getBounds()))
                            raise(EventPlayerHit, bomb, player);
                }
            }

            // HUD objects.
            for (std::size_t i = 0; i < lifeIds.size(); ++i)
                if (GameObject *icon = objects.find(lifeIds[i]))
                    icon->get<Sprite>()->visible = static_cast<int>(i) < lives;

            const float capacity = static_cast<float>(objects.poolCapacity());
            if (GameObject *fill = objects.find(fillId))
            {
                const float ratio = static_cast<float>(objects.poolInUse()) / capacity;
                fill->get<Transform>()->width = BarW * ratio;
                fill->get<Sprite>()->color = ratio > 0.9f ? SDL_Color{255, 90, 90, 255} : SDL_Color{90, 220, 120, 255};
            }
            if (GameObject *peak = objects.find(peakId))
                peak->get<Transform>()->x = BarX + BarW * (static_cast<float>(objects.poolPeakUsage()) / capacity) - 2.0f;

            char title[320];
            std::snprintf(title, sizeof(title),
                          "Space Invaders | score %d | lives %d | pool %zu/%zu (peak %zu) | dropped shots %d | %s",
                          score, lives, objects.poolInUse(), objects.poolCapacity(), objects.poolPeakUsage(),
                          droppedShots, message.c_str());
            if (lastTitle != title)
            {
                lastTitle = title;
                SDL_SetWindowTitle(engine.getWindow().getHandle(), title);
            }
        });

    return 0;
}
