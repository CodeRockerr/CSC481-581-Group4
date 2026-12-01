#include "Match.h"

#include "Collision.h"
#include "EventObjects.h"
#include "NetworkIdentity.h"
#include "SpawnPoint.h"

#include <algorithm>
#include <cmath>

namespace cape
{
namespace
{
constexpr int SimTime = -1, ShotTime = -2;
constexpr std::array<float, 2> Speed{245, 185};
constexpr float RoundDelay = 1.25f;
constexpr std::array<float, 2> SpawnX{300, 980};
constexpr std::array<float, 2> TopSpeed{460, 425};
constexpr float ShotLife = 5, ResultSeconds = .8f;
constexpr float Degrees = 0.0174532925f;
constexpr std::array<std::array<float, 2>, 2> ShotSize{{{42, 24}, {76, 38}}};
constexpr SDL_FRect Barrier{595, 554, 90, 32};
constexpr SDL_FRect Drone{598, 386, 84, 28};

float droneX(float time) { return Drone.x + 162 * std::sin(1.35f * time); }

int shotFrame(int hero, bool super, float life)
{
    const int frames = super ? SuperFrames[hero] : 4;
    return static_cast<int>((ShotLife - life) * 15) % frames;
}
constexpr std::array<const char *, 2> SpawnName{"volt start", "frost start"};

float decay(float t, float dt) { return std::max(0.0f, t - dt); }
bool onRoof(float x) { return x >= LeftEdge && x <= RightEdge; }
}

SDL_FPoint muzzle(const Transform &fighter, int facing)
{
    return {fighter.x + fighter.width / 2 + facing * 35, fighter.y + 55};
}

SDL_FPoint shotVelocity(int hero, int facing, float angle, float charge)
{
    const float speed = 195 + (TopSpeed[hero] - 195) * std::clamp(charge, 0.0f, 1.0f);
    return {facing * speed * std::cos(angle * Degrees), -speed * std::sin(angle * Degrees)};
}

SDL_FPoint shotPosition(SDL_FPoint from, SDL_FPoint velocity, float time)
{
    return {from.x + velocity.x * time, from.y + velocity.y * time + ShotGravity * time * time / 2};
}

Match::Match(GameObjectManager &objects, EventManager &events, Camera &camera, bool networked)
    : objects(objects), events(events), gameplay(events, objects, camera), networked(networked)
{
    for (int i = 0; i < 2; ++i)
    {
        auto &spawn = objects.create(SpawnName[i]);
        spawn.add<Transform>(SpawnX[i] - FighterWidth / 2, Roof - FighterHeight, 0, 0);
        spawn.add<SpawnPoint>(SpawnName[i]);
        auto &hero = objects.create(i ? "Frost" : "Volt");
        hero.add<Transform>(0, 0, FighterWidth, FighterHeight);
        hero.add<PhysicsBody>(SimTime, true);
        hero.add<Collider>(0.33f, 0.33f, 0.12f, 0.04f);
        hero.add<Sprite>().layer = 4;
        if (networked)
            hero.add<NetworkIdentity>(0, FighterKind + i, i + 1);
        fighters[i] = &hero;
    }

    auto addObstacle = [&](const char *name, const SDL_FRect &bounds, uint16_t kind, uint32_t id)
    {
        auto &object = objects.create(name);
        object.add<Transform>(bounds.x, bounds.y, bounds.w, bounds.h);
        object.add<Collider>();
        object.add<Sprite>().layer = 3;
        if (networked)
            object.add<NetworkIdentity>(0, kind, id);
        return &object;
    };
    barrier = addObstacle("roof barrier", Barrier, BarrierKind, 3);
    drone = addObstacle("patrol drone", Drone, DroneKind, 4);

    gameplay.setRules({
        [this](GameObject &victim, const Event &) -> std::optional<std::string>
        {
            if (state.phase != Phase::Fighting || (&victim != fighters[0] && &victim != fighters[1]))
                return std::nullopt;
            const int loser = &victim == fighters[0] ? 0 : 1;
            state.winner = 1 - loser;
            ++state.fighters[state.winner].wins;
            state.fighters[loser].hp = 0;
            state.phase = Phase::Knockout;
            state.time = 0;
            for (auto *fighter : fighters)
                fighter->get<PhysicsBody>()->velocityX = 0;
            auto &body = *victim.get<PhysicsBody>();
            body.velocityY = std::max(0.0f, body.velocityY);
            clearShots();
            updatePoses();
            return std::nullopt;
        }, {},
        [this](GameObject &target, GameObject &shot, const Event &)
        {
            if (!shot.has<Shot>() || state.phase != Phase::Fighting || deathPending)
                return;
            if (&target == barrier || &target == drone)
            {
                endShot(&target == barrier ? HitSpot::Barrier : HitSpot::Drone);
                emitImpact(shot);
            }
            else
                hit(target, shot);
        }});
    startInput = events.subscribe(EventTypes::Input, [this](const Event &event)
    {
        const auto *input = std::get_if<InputEvent>(&event.payload);
        if (this->networked || !input || (state.phase != Phase::Ready && state.phase != Phase::Finished))
            return;
        if (input->action == SelectAction && (input->value == 0 || input->value == 1))
            state.soloHero = static_cast<int>(input->value);
        if (input->action == StartAction)
            start();
    });
    reset(networked ? Phase::Waiting : Phase::Ready, false);
}

Match::~Match() { events.unsubscribe(startInput); }
void Match::start() { reset(Phase::Fighting, false); }
void Match::wait() { if (state.phase != Phase::Waiting) reset(Phase::Waiting, false); }

void Match::reset(Phase phase, bool preserveScore)
{
    clearShots();
    auto previous = std::move(state);
    state = {};
    state.phase = phase;
    state.soloHero = previous.soloHero;
    state.id = previous.id + 1;
    if (preserveScore)
    {
        state.turn.hero = (previous.fighters[0].wins + previous.fighters[1].wins) % 2;
        state.history = std::move(previous.history);
    }
    deathPending = false;
    for (int i = 0; i < 2; ++i)
    {
        if (preserveScore)
        {
            auto &fighter = state.fighters[i];
            const auto &last = previous.fighters[i];
            fighter.wins = last.wins;
            fighter.superReady = last.superReady;
            fighter.shields = last.shields;
            fighter.shots = last.shots;
            fighter.hits = last.hits;
            fighter.damageDealt = last.damageDealt;
        }
        state.fighters[i].facing = i == 0 ? 1 : -1;
        auto &hero = *fighters[i];
        auto &t = *hero.get<Transform>();
        t.x = SpawnX[i] - FighterWidth / 2;
        t.y = Roof - FighterHeight;
        auto &body = *hero.get<PhysicsBody>();
        body.velocityX = body.velocityY = 0;
        if (phase == Phase::Fighting)
            gameplay.raiseSpawn(hero, SpawnName[i]);
    }
    updateDrone();
    updatePoses();
}

void Match::clearShots()
{
    objects.forEach<Shot>([&](GameObject &shot, Shot &)
    {
        shot.active = false;
        objects.destroy(shot.getId());
    });
}

Match::Snapshot Match::capture() const
{
    Snapshot snapshot{state, {}, {}};
    for (int i = 0; i < 2; ++i)
    {
        const auto &t = *fighters[i]->get<Transform>();
        snapshot.poses[i] = {t.x, t.y, fighters[i]->get<PhysicsBody>()->velocityY};
    }
    objects.forEach<Transform, PhysicsBody, Shot>([&](const GameObject &o, const Transform &t, const PhysicsBody &b, const Shot &shot)
    {
        snapshot.shots.push_back({o.getId(), shot.shooter, t.x, t.y, b.velocityX, b.velocityY, shot.life, shot.super});
    });
    return snapshot;
}

void Match::restore(const Snapshot &snapshot)
{
    clearShots();
    objects.flushDestroyed();
    state = snapshot.round;
    deathPending = false;
    for (int i = 0; i < 2; ++i)
    {
        auto &t = *fighters[i]->get<Transform>();
        auto &b = *fighters[i]->get<PhysicsBody>();
        t.x = snapshot.poses[i][0];
        t.y = snapshot.poses[i][1];
        b.velocityX = 0;
        b.velocityY = snapshot.poses[i][2];
    }
    for (const auto &shot : snapshot.shots)
        spawnShot(shot);
    updateDrone();
    updatePoses();
}

bool Match::spawnShot(ShotState shot)
{
    const char *name = shot.super ? (shot.owner ? "frost super shot" : "volt super shot")
                                  : (shot.owner ? "ice blast" : "volt bolt");
    auto *object = shot.id ? &objects.createWithId(shot.id, name) : objects.tryCreate(name);
    if (!object)
        return false;
    const auto &size = ShotSize[shot.super];
    object->add<Transform>(shot.x, shot.y, size[0], size[1]);
    object->add<Collider>(.33f, .33f, .30f, .30f, true);
    auto &body = object->add<PhysicsBody>(ShotTime, true);
    body.velocityX = shot.vx;
    body.velocityY = shot.vy;
    object->add<Shot>(shot.owner, shot.life, shot.super);
    auto &sprite = object->add<Sprite>();
    sprite.frame = shotFrame(shot.owner, shot.super, shot.life);
    sprite.flipHorizontal = shot.vx < 0;
    sprite.layer = 5;
    if (networked)
        object->add<NetworkIdentity>(0, (shot.super ? SuperKind : ShotKind) + shot.owner, object->getId());
    return true;
}

void Match::fire()
{
    auto &turn = state.turn;
    auto &fighter = state.fighters[turn.hero];
    const bool super = turn.super && fighter.superReady;
    const auto &size = ShotSize[super];
    const auto from = muzzle(*fighters[turn.hero]->get<Transform>(), fighter.facing);
    const auto velocity = shotVelocity(turn.hero, fighter.facing, fighter.aim, turn.charge);
    if (!spawnShot({0, turn.hero, from.x - size[0] / 2, from.y - size[1] / 2,
                    velocity.x, velocity.y, ShotLife, super}))
    {
        endShot(HitSpot::Miss);
        return;
    }
    turn.phase = ShotPhase::Flight;
    turn.charging = false;
    turn.time = 0;
    ++fighter.shots;
    fighter.attack = .23f;
    if (super)
        fighter.superReady = false;
}

void Match::endShot(HitSpot spot, int damage)
{
    recordShot(spot, damage, state.turn.hero);
    state.turn.phase = ShotPhase::Result;
    state.turn.spot = spot;
    state.turn.damage = damage;
    state.turn.time = state.turn.guardHit ? 1.2f : ResultSeconds;
    state.turn.guarding = false;
}

void Match::recordShot(HitSpot spot, int damage, int hero)
{
    const int round = state.fighters[0].wins + state.fighters[1].wins + 1;
    if (state.history.size() == HistoryLimit)
        state.history.erase(state.history.begin());
    const bool shot = spot != HitSpot::Ringout && spot != HitSpot::Timeout;
    state.history.push_back({round, state.turn.index + 1, hero, damage, spot,
                             shot && state.turn.guardHit, shot && state.turn.super});
}

void Match::startNextTurn()
{
    const auto previous = state.turn;
    state.turn = {};
    state.turn.hero = 1 - previous.hero;
    state.turn.index = previous.index + 1;
    state.fighters[state.turn.hero].aim = 20;
}

void Match::advance(float dt, std::array<Control, 2> controls)
{
    if (dt <= 0)
        return;
    dt = std::min(dt, .12f);
    const int slices = static_cast<int>(std::ceil(dt * 120));
    const float stepTime = dt / slices;
    if (state.phase == Phase::Knockout)
    {
        for (int i = 0; i < slices; ++i)
            stepKnockout(stepTime);
        if (state.time >= RoundDelay)
        {
            if (state.fighters[state.winner].wins >= WinsNeeded)
                state.phase = Phase::Finished;
            else
            {
                reset(Phase::Fighting, true);
                return;
            }
        }
    }
    else if (state.phase == Phase::Fighting)
    {
        const int turnIndex = state.turn.index;
        for (int i = 0; i < slices && !deathPending && state.turn.index == turnIndex; ++i)
            step(stepTime, controls);
    }
    updatePoses();
}

void Match::stepKnockout(float dt)
{
    stepPhysics(dt);
    for (auto *fighter : fighters)
    {
        auto &t = *fighter->get<Transform>();
        if (t.y >= Height)
        {
            t.y = Height;
            fighter->get<PhysicsBody>()->velocityY = 0;
        }
    }

    const int loser = 1 - state.winner;
    if (state.fighters[loser].grounded || fighters[loser]->get<Transform>()->y >= Height)
        state.time += dt;
}

void Match::updateDrone()
{
    drone->get<Transform>()->x = droneX(state.arenaTime);
}

void Match::stepPhysics(float dt)
{
    physics.updateTimeline(objects, SimTime, dt);
    objects.updateTimeline(SimTime, dt);
    if (state.turn.phase == ShotPhase::Flight && state.phase == Phase::Fighting)
    {
        shotPhysics.updateTimeline(objects, ShotTime, dt);
        objects.updateTimeline(ShotTime, dt);
    }
    for (int i = 0; i < 2; ++i)
    {
        auto &t = *fighters[i]->get<Transform>();
        auto &b = *fighters[i]->get<PhysicsBody>();
        auto &f = state.fighters[i];
        f.grounded = onRoof(t.x + FighterWidth / 2) && t.y >= Roof - FighterHeight &&
                     t.y <= Roof - FighterHeight + 22 && b.velocityY >= 0;
        if (f.grounded)
        {
            t.y = Roof - FighterHeight;
            b.velocityY = 0;
        }
        if (Collision::checkCollision(*fighters[i], *barrier))
        {
            const auto bounds = fighters[i]->get<Collider>()->boundsFor(t);
            const bool left = t.x + t.width / 2 < Barrier.x + Barrier.w / 2;
            t.x += left ? Barrier.x - (bounds.x + bounds.w) : Barrier.x + Barrier.w - bounds.x;
            b.velocityX = f.knockback = 0;
        }
    }
}

void Match::step(float dt, std::array<Control, 2> &controls)
{
    state.arenaTime += dt;
    updateDrone();
    auto &turn = state.turn;
    const auto phase = turn.phase;
    if (phase == ShotPhase::Result)
    {
        turn.time -= dt;
        if (turn.time <= 0)
            startNextTurn();
    }

    for (int i = 0; i < 2; ++i)
    {
        auto &f = state.fighters[i];
        auto &hero = *fighters[i];
        auto &b = *hero.get<PhysicsBody>();
        const auto &t = *hero.get<Transform>();
        auto &in = controls[i];
        f.attack = decay(f.attack, dt);
        f.recoil = decay(f.recoil, dt);
        float axis = 0;
        if (phase == ShotPhase::Aim && i == turn.hero)
        {
            const bool super = in.super && f.superReady;
            const float distance = fighters[1 - i]->get<Transform>()->x - t.x;
            if (!turn.locked)
                f.facing = distance < 0 ? -1 : 1;
            turn.locked |= in.lock || in.charge || in.tap || super;
            if (!turn.locked)
            {
                f.aim = std::clamp(f.aim + in.aim * 45 * dt, MinAim, MaxAim);
                axis = f.recoil > 0 ? 0.0f : static_cast<float>(in.axis);
                if (axis * f.facing > 0 && std::abs(distance) < 110)
                    axis = 0;
                if ((axis < 0 && t.x + FighterWidth / 2 < LeftEdge + 20) ||
                    (axis > 0 && t.x + FighterWidth / 2 > RightEdge - 20))
                    axis = 0;
            }

            turn.time -= dt;
            if (super)
            {
                turn.super = true;
                turn.charge = 1;
                fire();
            }
            else
            {
                if (in.charge || in.tap)
                {
                    turn.charging = true;
                    turn.charge = std::min(1.0f, turn.charge + dt / ChargeSeconds);
                }
                if (turn.charging && (!in.charge || turn.time <= 0))
                    fire();
                else if (turn.time <= 0)
                    endShot(HitSpot::Timeout);
            }
        }
        if (phase != ShotPhase::Result && turn.phase != ShotPhase::Result && i != turn.hero &&
            in.block && f.shields > 0 && !turn.guarding)
        {
            --f.shields;
            turn.guarding = true;
        }
        in.block = in.super = in.tap = in.lock = false;
        f.knockback *= std::max(0.0f, 1 - dt * (f.grounded ? 6 : 4));
        b.velocityX = axis * Speed[i] + f.knockback;
        f.walk += std::abs(axis) * dt * Speed[i] / Speed[0];
    }

    stepPhysics(dt);
    for (int i = 0; i < 2; ++i)
    {
        if (fighters[i]->get<Transform>()->y > Height - 45)
        {
            knockOut(i, Cause::Ringout);
            return;
        }
    }
    objects.forEach<Transform, Sprite, Shot>([&](GameObject &obj, Transform &t, Sprite &sprite, Shot &shot)
    {
        shot.life -= dt;
        sprite.frame = shotFrame(shot.shooter, shot.super, shot.life);
        const float x = t.x + t.width / 2, y = t.y + t.height / 2;
        auto *enemy = fighters[1 - shot.shooter];
        GameObject *contact = nullptr;
        for (auto *target : {barrier, drone, enemy})
        {
            if (Collision::checkCollision(obj, *target))
            {
                contact = target;
                break;
            }
        }
        const bool missed = x < -40 || x > Width + 40 || y > Height ||
                            (y >= Roof && onRoof(x)) || shot.life <= 0;
        if (contact)
        {
            Event event;
            event.type = EventTypes::Collision;
            event.source = EventObjects::of(*contact);
            event.target = {EventObjects::OfflineOwner, obj.getId()};
            event.payload = CollisionEvent{0, 0, true};
            events.raise(std::move(event));
        }
        else if (missed)
            endShot(HitSpot::Miss);

        if (contact || missed)
        {
            obj.active = false;
            objects.destroy(obj.getId());
        }
    });
}

void Match::hit(GameObject &hero, GameObject &projectile)
{
    if (state.phase != Phase::Fighting || deathPending)
        return;
    const auto &shot = *projectile.get<Shot>();
    const int loser = 1 - shot.shooter;
    auto &f = state.fighters[loser];
    const auto &t = *hero.get<Transform>();
    const auto &p = *projectile.get<Transform>();
    const auto &body = *projectile.get<PhysicsBody>();
    const float impactY = p.y + p.height / 2;
    const float height = (impactY - t.y) / t.height;
    const auto spot = height < .37f ? HitSpot::Head : height < .72f ? HitSpot::Body : HitSpot::Legs;
    const float location = spot == HitSpot::Head ? 1.45f : spot == HitSpot::Body ? 1.0f : .72f;
    const float force = std::clamp(std::hypot(body.velocityX, body.velocityY), 180.0f, 520.0f);
    const float strength = 9 + (force - 180) * .065f;
    const bool braced = state.turn.guarding;
    state.turn.guardHit = braced;
    const int damage = static_cast<int>(std::lround(strength * location * (shot.shooter ? 1.12f : 1.0f) *
                        (shot.super ? 1.65f : 1.0f) * (braced ? .5f : 1.0f)));
    const int lost = std::min(f.hp, damage);
    auto &shooter = state.fighters[shot.shooter];
    ++shooter.hits;
    shooter.damageDealt += lost;
    f.hp -= lost;
    f.knockback = std::copysign((70 + damage * 3) * (braced ? .55f : 1.0f), body.velocityX);
    f.recoil = braced ? .08f : .19f;
    endShot(spot, lost);

    emitImpact(projectile);
    if (f.hp == 0)
        knockOut(loser, Cause::Hit);
}

void Match::emitImpact(const GameObject &projectile)
{
    const auto &shot = *projectile.get<Shot>();
    const auto &p = *projectile.get<Transform>();
    Event impact;
    impact.type = Impact;
    impact.payload = EventFields{{"hero", int64_t{shot.shooter}}, {"x", double{p.x + p.width / 2}},
                                 {"y", double{p.y + p.height / 2}}, {"round", int64_t{state.id}},
                                 {"super", int64_t{shot.super}}};
    events.raise(std::move(impact));
}

void Match::knockOut(int loser, Cause cause)
{
    if (cause == Cause::Ringout)
        recordShot(HitSpot::Ringout, 0, loser);
    state.cause = cause;
    deathPending = true;
    gameplay.raiseDeath(*fighters[loser], nullptr, cause == Cause::Hit ? "knockout" : "ring-out");
}

void Match::updatePoses()
{
    for (int i = 0; i < 2; ++i)
    {
        auto &sprite = *fighters[i]->get<Sprite>();
        const auto &f = state.fighters[i];
        sprite.flipHorizontal = f.facing < 0;
        sprite.visible = state.phase != Phase::Waiting;
        sprite.frame = 0;
        if (f.hp == 0)
            sprite.frame = f.grounded ? 11 + std::min(4, static_cast<int>(state.time * 9)) : 10;
        else if (f.recoil > 0)
            sprite.frame = 9 + (f.recoil < .10f);
        else if (f.attack > 0)
            sprite.frame = 5 + std::clamp(static_cast<int>((.23f - f.attack) * 18), 0, 3);
        else if (state.phase == Phase::Fighting && std::abs(fighters[i]->get<PhysicsBody>()->velocityX) > 30)
            sprite.frame = 1 + static_cast<int>(f.walk * 10) % 4;
    }
}

Control Match::rival(int hero) const
{
    const auto &turn = state.turn;
    if (state.phase != Phase::Fighting)
        return {};
    const auto &bot = *fighters[hero]->get<Transform>();
    const auto &fighter = state.fighters[hero];
    if (turn.phase == ShotPhase::Flight && turn.hero != hero && fighter.shields > 0 &&
        !turn.guarding && (fighter.hp <= 65 || turn.super))
    {
        bool guard = false;
        objects.forEach<Shot, Transform, PhysicsBody>([&](const GameObject &, const Shot &, const Transform &t, const PhysicsBody &v)
        {
            const SDL_FPoint from{t.x + t.width / 2, t.y + t.height / 2};
            const float time = (bot.x + bot.width / 2 - from.x) / v.velocityX;
            const float y = shotPosition(from, {v.velocityX, v.velocityY}, time).y;
            guard |= time > 0 && time < .3f && y > bot.y && y < bot.y + bot.height;
        });
        return {0, 0, false, guard};
    }
    if (turn.phase != ShotPhase::Aim || turn.hero != hero ||
        turn.time > AimSeconds - .6f)
        return {};

    const auto &target = *fighters[1 - hero]->get<Transform>();
    const int facing = target.x < bot.x ? -1 : 1;
    const auto from = muzzle(bot, facing);
    const float distance = std::abs(target.x + FighterWidth / 2 - from.x);
    if (distance > 735 && !turn.charging)
        return {facing};

    const bool super = fighter.superReady && turn.index >= 3;
    const float power = super ? 1.0f : std::clamp(distance / 620, .40f, 1.0f);
    const float targetY = target.y + target.height * (.49f + .06f * (turn.index % 4));
    float angle = MinAim, error = 10000;
    for (float candidate = MinAim; candidate <= MaxAim; candidate += 1)
    {
        const auto v = shotVelocity(hero, facing, candidate, power);
        const float flight = distance / std::abs(v.x);
        float miss = std::abs(shotPosition(from, v, flight).y - targetY);
        for (float time = .07f; time < flight; time += .07f)
        {
            const auto point = shotPosition(from, v, time);
            const float patrol = droneX(state.arenaTime + time + (super ? 0 : power * ChargeSeconds));
            if (point.y > Barrier.y - 8 && point.x > Barrier.x - 8 && point.x < Barrier.x + Barrier.w + 8)
                miss += 250;
            if (point.y > Drone.y - 8 && point.y < Drone.y + Drone.h + 8 &&
                point.x > patrol - 8 && point.x < patrol + Drone.w + 8)
                miss += 110;
        }
        if (miss < error)
        {
            error = miss;
            angle = candidate;
        }
    }
    const float delta = angle - fighter.aim;
    const int aim = std::abs(delta) < .65f ? 0 : delta > 0 ? 1 : -1;
    const bool charging = turn.charging ? turn.charge < power : aim == 0 && !super;
    return {0, aim, charging, false, super && aim == 0};
}
}
