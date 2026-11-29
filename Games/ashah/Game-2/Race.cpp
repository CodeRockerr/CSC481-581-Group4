#include "Race.h"

#include "Collision.h"
#include "InputSystem.h"
#include "SpawnPoint.h"

#include <cmath>

namespace midnight
{
namespace
{
constexpr int DriveTimeline = -1;
constexpr float Pi = 3.14159265f;
constexpr float BoostDuration = 0.85f;
constexpr float BoostCooldown = 4.0f;
constexpr float WreckPenalty = 2.5f;
constexpr float HeavyImpact = 182.0f;

float decay(float value, float dt)
{
    return std::max(0.0f, value - dt);
}
}

Race::Race(GameObjectManager &objects, EventManager &events, Camera &camera)
    : objects(objects), events(events), gameplay(events, objects, camera),
      racer(objects.create("teal racer")), rail(objects.create("guardrail contact")),
      recovery(objects.create("last legal gate")),
      transform(racer.add<Transform>(0, 0, CarSize, CarSize)),
      body(racer.add<PhysicsBody>(DriveTimeline, false)), carSprite(racer.add<Sprite>()),
      inputSubscription(events.subscribe(EventTypes::Input, [this](const Event &event)
                                         { onInput(event); }))
{
    carSprite.layer = 3;
    racer.add<Collider>(0.34f, 0.34f, 0.34f, 0.34f);
    auto &input = racer.add<PlayerInput>();
    input.jump[0] = SDL_SCANCODE_SPACE;
    input.jump[1] = SDL_SCANCODE_UNKNOWN;
    input.jump[2] = SDL_SCANCODE_UNKNOWN;
    racer.add<PlayerIntent>();
    rail.add<Transform>(0, 0, 12, 12);
    rail.add<Collider>();
    recovery.add<Transform>(0, 0, 0, 0);
    recovery.add<SpawnPoint>("checkpoint");
    marks.reserve(MaxMarks);

    gameplay.setRules({
        [this](GameObject &victim, const Event &) -> std::optional<std::string>
        {
            if (&victim != &racer || progress.stage != Stage::Running)
                return std::nullopt;
            progress.elapsed += WreckPenalty;
            ++progress.wrecks;
            return "checkpoint";
        },
        [this](GameObject &subject, const Event &)
        {
            if (&subject != &racer)
                return;
            progress.angle = progress.recoveryAngle;
            progress.waitingForSpawn = false;
            progress.recoveryTime = 0.9f;
            progress.boostTime = 0;
            updateCarFrame();
        },
        [this](GameObject &player, GameObject &other, const Event &)
        {
            if (&player != &racer || &other != &rail || lastImpact < HeavyImpact ||
                progress.waitingForSpawn || progress.recoveryTime > 0)
                return;

            progress.waitingForSpawn = true;
            gameplay.raiseDeath(racer, &rail, "guardrail impact");
        }});

    reset(Stage::Ready);
}

Race::~Race()
{
    events.unsubscribe(inputSubscription);
}

Point Race::position() const
{
    return {transform.x + CarSize * 0.5f, transform.y + CarSize * 0.5f};
}

float Race::speed() const
{
    return length({body.velocityX, body.velocityY});
}

Race::Snapshot Race::capture() const
{
    return {progress, position(), {body.velocityX, body.velocityY}};
}

void Race::restore(const Snapshot &snapshot)
{
    clearMarks();
    progress = snapshot.state;
    moveTo(snapshot.position);
    body.velocityX = snapshot.velocity.x;
    body.velocityY = snapshot.velocity.y;
    auto &spawn = *recovery.get<Transform>();
    spawn.x = progress.recoveryPosition.x - CarSize * 0.5f;
    spawn.y = progress.recoveryPosition.y - CarSize * 0.5f;
    racer.get<PlayerIntent>()->reset();
    InputSystem::resetChords();
    updateCarFrame();
}

void Race::reset(Stage stage)
{
    clearMarks();
    progress = {};
    progress.stage = stage;
    moveTo(Track::Grid);
    body.velocityX = 0;
    body.velocityY = 0;
    auto &spawn = *recovery.get<Transform>();
    spawn.x = transform.x;
    spawn.y = transform.y;
    updateCarFrame();
}

void Race::input(const char *action, float value)
{
    Event event;
    event.type = EventTypes::Input;
    event.target = EventObjects::of(racer);
    event.payload = InputEvent{action, value};
    events.raise(std::move(event));
}

void Race::onInput(const Event &event)
{
    const auto *input = std::get_if<InputEvent>(&event.payload);
    if (!input || !(event.target == EventObjects::of(racer)))
        return;

    if (input->action == StartAction && progress.stage == Stage::Ready)
        reset(Stage::Countdown);
    else if (input->action == RestartAction)
        reset(Stage::Countdown);
    else if (input->action == ThrottleAction)
        progress.throttle = input->value > 0;
    else if (input->action == BoostAction && progress.stage == Stage::Running && progress.cooldown == 0)
        progress.boostPressed = true;
}

void Race::advance(float delta)
{
    if (delta <= 0)
    {
        progress.boostPressed = false;
        return;
    }

    if (progress.stage == Stage::Countdown)
    {
        progress.countdown = decay(progress.countdown, delta);
        if (progress.countdown == 0)
            progress.stage = Stage::Running;
        return;
    }

    if (progress.stage != Stage::Running || progress.waitingForSpawn)
        return;

    if (progress.boostPressed)
    {
        progress.boostTime = BoostDuration;
        progress.cooldown = BoostCooldown;
        progress.boostPressed = false;
    }

    lastImpact = 0;
    const auto &input = *racer.get<PlayerInput>();
    const float dt = std::min(delta, 0.1f);
    const int steps = static_cast<int>(std::ceil(dt / (1.0f / 120.0f)));
    const float slice = dt / steps;
    for (int i = 0; i < steps && progress.stage == Stage::Running && lastImpact < HeavyImpact; ++i)
        step(slice, input.horizontalAxis(), input.jumpPressed(), input.downPressed());

    updateCarFrame();
}

void Race::step(float dt, float steering, bool brake, bool reverse)
{
    const Point before = position();
    Point velocity{body.velocityX, body.velocityY};
    const Point previousForward = direction(progress.angle);
    const float longitudinal = dot(velocity, previousForward);
    const float speedFactor = std::clamp(std::abs(longitudinal) / 105.0f, 0.14f, 1.0f);
    const float turn = steering * speedFactor * (longitudinal < -3.0f ? -1.0f : 1.0f);
    progress.angle = std::remainder(progress.angle + turn * 2.55f * dt, 2.0f * Pi);

    const Point forward = direction(progress.angle);
    const Point across = perpendicular(forward);
    const bool boosting = progress.boostTime > 0;
    const float lateralGrip = brake && !boosting ? 3.4f : 6.7f;
    velocity = velocity - across * (dot(velocity, across) * lateralGrip * dt);

    if (boosting)
        velocity = velocity + forward * (550.0f * dt);
    else if (brake || (reverse && longitudinal > 8.0f))
        velocity = velocity * std::max(0.0f, 1.0f - 5.7f * dt);
    else if (reverse)
        velocity = velocity - forward * (130.0f * dt);
    else if (progress.throttle)
        velocity = velocity + forward * (280.0f * dt);

    velocity = velocity * (1.0f - dt * (progress.throttle || boosting || reverse ? 0.63f : 1.28f));
    const float cap = boosting ? 425.0f : reverse ? 96.0f : 290.0f;
    const float magnitude = length(velocity);
    if (magnitude > cap)
        velocity = velocity * (cap / magnitude);

    body.velocityX = velocity.x;
    body.velocityY = velocity.y;
    objects.updateTimeline(DriveTimeline, dt);

    progress.elapsed += dt;
    const Point after = position();
    const Point road = Track::nearest(after);
    const Point offset = after - road;
    const float distance = length(offset);
    if (distance > Track::CarLimit)
    {
        const Point outward = offset * (1.0f / distance);
        const float impact = std::max(0.0f, dot(velocity, outward));
        hitRail(outward, impact);
        moveTo(road + outward * (Track::CarLimit - 1.0f));
        velocity = (velocity - outward * impact) * 0.68f;
        body.velocityX = velocity.x;
        body.velocityY = velocity.y;
    }
    else
    {
        passGate(before, after);
    }

    progress.boostTime = decay(progress.boostTime, dt);
    progress.cooldown = decay(progress.cooldown, dt);
    progress.recoveryTime = decay(progress.recoveryTime, dt);
    progress.markDelay = decay(progress.markDelay, dt);
    updateMarks(dt);
    if (progress.markDelay == 0 && magnitude > 115.0f &&
        (boosting || brake || std::abs(dot(velocity, across)) > 35.0f))
    {
        makeMark(before - forward * 18.0f);
        progress.markDelay = 0.05f;
    }
}

void Race::passGate(Point before, Point after)
{
    const Gate gate = Track::gate(progress.nextGate);
    if (!gate.crossed(before, after))
        return;

    progress.recoveryPosition = gate.center + gate.forward * 12.0f;
    progress.recoveryAngle = heading(gate.forward);
    auto &spawn = *recovery.get<Transform>();
    spawn.x = progress.recoveryPosition.x - CarSize * 0.5f;
    spawn.y = progress.recoveryPosition.y - CarSize * 0.5f;

    ++progress.nextGate;
    if (progress.nextGate == Track::GateCount)
    {
        progress.nextGate = 0;
        progress.splits[progress.laps] = progress.elapsed - progress.lapStart;
        progress.lapStart = progress.elapsed;
        ++progress.laps;
        if (progress.laps == static_cast<int>(progress.splits.size()))
        {
            progress.stage = Stage::Finished;
            body.velocityX = 0;
            body.velocityY = 0;
        }
    }
}

void Race::moveTo(Point pos)
{
    transform.x = pos.x - CarSize * 0.5f;
    transform.y = pos.y - CarSize * 0.5f;
}

void Race::hitRail(Point normal, float impact)
{
    if (impact <= lastImpact || progress.recoveryTime > 0)
        return;

    const Point contact = Track::nearest(position()) + normal * (Track::CarLimit + 8.0f);
    auto &probe = *rail.get<Transform>();
    probe.x = contact.x - probe.width * 0.5f;
    probe.y = contact.y - probe.height * 0.5f;
    if (!Collision::checkCollision(racer, rail))
        return;

    lastImpact = impact;
    Event event;
    event.type = EventTypes::Collision;
    event.source = EventObjects::of(racer);
    event.target = EventObjects::of(rail);
    event.payload = CollisionEvent{-normal.x, -normal.y, false};
    events.raise(std::move(event));
}

void Race::updateMarks(float dt)
{
    for (auto &mark : marks)
    {
        mark.time -= dt;
        if (mark.time <= 0)
            objects.destroy(mark.id);
        else if (GameObject *object = objects.find(mark.id))
            object->get<Sprite>()->color.a = static_cast<Uint8>(120 * mark.time);
    }
    marks.erase(std::remove_if(marks.begin(), marks.end(),
                              [](const Mark &mark) { return mark.time <= 0; }), marks.end());
}

void Race::clearMarks()
{
    for (const auto &mark : marks)
        objects.destroy(mark.id);
    marks.clear();
}

void Race::makeMark(Point pos)
{
    if (marks.size() >= MaxMarks)
        return;
    if (auto *mark = objects.tryCreate("tire spray"))
    {
        mark->add<Transform>(pos.x - 3, pos.y - 3, 6, 6);
        mark->add<Sprite>(SDL_Color{99, 223, 255, 95}).layer = 1;
        marks.push_back({mark->getId(), 1.1f});
    }
}

void Race::updateCarFrame()
{
    const float turns = (progress.angle + Pi * 0.5f) / (2.0f * Pi);
    const int frame = static_cast<int>(std::lround(turns * CarFrames));
    carSprite.frame = (frame + CarFrames) % CarFrames;
    carSprite.color.a = progress.recoveryTime > 0 && std::sin(progress.recoveryTime * 38) > 0 ? 145 : 255;
}
}
