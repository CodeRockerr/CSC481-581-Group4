#include "Race.h"

#include "Collision.h"
#include "DeathZone.h"
#include "InputSystem.h"
#include "GamePlaySystems.h"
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
constexpr std::array<const char *, Track::GateCount + 1> SpawnNames{
    "grid", "west bend", "tunnel", "hairpin", "finish line"};

struct TrafficRoute
{
    const char *name;
    Point corner;
    Point size;
    MovementPathType path;
    float speed;
    float distance;
};

constexpr std::array<TrafficRoute, 2> Traffic{{
    {"maintenance sweeper", {603, 234}, {52, 26}, MovementPathType::Vertical, 1.7f, 5},
    {"service van", {1032, 731}, {36, 22}, MovementPathType::Horizontal, 1.0f, 82}
}};

GameObject &createHazard(GameObjectManager &objects, const char *name, Point corner, Point size)
{
    auto &hazard = objects.create(name);
    hazard.add<Transform>(corner.x, corner.y, size.x, size.y);
    hazard.add<Collider>(0.05f, 0.05f, 0.10f, 0.10f, true);
    hazard.add<Sprite>().layer = 2;
    hazard.add<DeathZone>(SpawnNames[0]);
    return hazard;
}

GameObject &createTraffic(GameObjectManager &objects, const TrafficRoute &route)
{
    auto &vehicle = createHazard(objects, route.name, route.corner, route.size);
    vehicle.add<MovementPath>(route.path, route.speed, route.distance);
    return vehicle;
}

Point checkpointPosition(int gateIndex)
{
    if (gateIndex < 0)
        return Track::Grid;
    const Gate gate = Track::gate(gateIndex);
    return gate.center + gate.forward * 12.0f;
}

float decay(float value, float dt)
{
    return std::max(0.0f, value - dt);
}
}

Race::Race(GameObjectManager &objects, EventManager &events, Camera &camera)
    : objects(objects), events(events), gameplay(events, objects, camera),
      racer(objects.create("teal racer")), rail(objects.create("guardrail contact")),
      traffic{&createTraffic(objects, Traffic[0]), &createTraffic(objects, Traffic[1])},
      barrier(createHazard(objects, "roadworks barricade", {590, 728}, {38, 16})),
      transform(racer.add<Transform>(0, 0, CarSize, CarSize)),
      body(racer.add<PhysicsBody>(DriveTimeline, false)), carSprite(racer.add<Sprite>()),
      inputSubscription(events.subscribe(EventTypes::Input, [this](const Event &event)
                                         { onInput(event); }))
{
    carSprite.layer = CarLayer;
    racer.add<Collider>(0.34f, 0.34f, 0.34f, 0.34f);
    auto &input = racer.add<PlayerInput>();
    input.jump[0] = SDL_SCANCODE_SPACE;
    input.jump[1] = SDL_SCANCODE_UNKNOWN;
    input.jump[2] = SDL_SCANCODE_UNKNOWN;
    input.down[0] = SDL_SCANCODE_W;
    input.down[1] = SDL_SCANCODE_UP;
    racer.add<PlayerIntent>();
    rail.add<Transform>(0, 0, 12, 12);
    rail.add<Collider>();
    rail.active = false;
    for (int gate = -1; gate < Track::GateCount; ++gate)
    {
        const Point pos = checkpointPosition(gate);
        auto &spawn = objects.create(SpawnNames[gate + 1]);
        spawn.add<Transform>(pos.x - CarSize * 0.5f, pos.y - CarSize * 0.5f, 0, 0);
        spawn.add<SpawnPoint>(SpawnNames[gate + 1]);
    }
    marks.reserve(MaxMarks);

    gameplay.setRules({
        [this](GameObject &victim, const Event &event) -> std::optional<std::string>
        {
            if (&victim != &racer || progress.stage != Stage::Running ||
                progress.waitingForSpawn || progress.recoveryTime > 0)
                return std::nullopt;
            const auto *source = EventObjects::resolve(this->objects, event.source);
            progress.recoveryCause = source == traffic[0] ? Recovery::Sweeper :
                                     source == traffic[1] ? Recovery::ServiceVan :
                                     source == &barrier ? Recovery::Barricade : Recovery::Guardrail;
            progress.waitingForSpawn = true;
            progress.elapsed += WreckPenalty;
            ++progress.wrecks;
            return SpawnNames[progress.lastGate + 1];
        },
        [this](GameObject &subject, const Event &)
        {
            if (&subject != &racer)
                return;
            progress.angle = progress.lastGate < 0 ? Track::GridHeading
                : heading(Track::gate(progress.lastGate).forward);
            progress.waitingForSpawn = false;
            progress.recoveryTime = 0.9f;
            progress.boostTime = 0;
            gameplay.resetTransientState();
            updateCarFrame();
        },
        [this](GameObject &player, GameObject &other, const Event &)
        {
            if (&player == &racer && &other == &rail && lastImpact >= HeavyImpact)
                gameplay.raiseDeath(racer, &other, "guardrail impact");
        }});

    reset(Stage::Ready);
}

Race::~Race()
{
    events.unsubscribe(inputSubscription);
}

void Race::bindInput()
{
    InputSystem::registerChord(BoostAction, {SDL_SCANCODE_W, SDL_SCANCODE_SPACE});
    InputSystem::registerChord(ArrowBoostAction, {SDL_SCANCODE_UP, SDL_SCANCODE_SPACE});
}

Point Race::position() const
{
    return {transform.x + CarSize * 0.5f, transform.y + CarSize * 0.5f};
}

float Race::speed() const
{
    return length({body.velocityX, body.velocityY});
}

Point Race::recoveryPosition() const
{
    return checkpointPosition(progress.lastGate);
}

Race::Snapshot Race::capture() const
{
    return {progress, position(), {body.velocityX, body.velocityY}, traffic[0]->get<MovementPath>()->elapsedTime,
            gameplay.captureTransientState()};
}

void Race::restore(const Snapshot &snapshot)
{
    clearMarks();
    progress = snapshot.state;
    moveTo(snapshot.position);
    body.velocityX = snapshot.velocity.x;
    body.velocityY = snapshot.velocity.y;
    resetTraffic(snapshot.trafficTime);
    gameplay.restoreTransientState(snapshot.contacts);
    racer.get<PlayerIntent>()->reset();
    InputSystem::resetChords();
    updateCarFrame();
}

void Race::reset(Stage stage)
{
    clearMarks();
    resetTraffic(0);
    gameplay.resetTransientState();
    progress = {};
    progress.stage = stage;
    moveTo(Track::Grid);
    body.velocityX = 0;
    body.velocityY = 0;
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
    else if (input->action == ReverseAction)
        progress.reverse = input->value > 0;
    else if ((input->action == BoostAction || input->action == ArrowBoostAction) &&
             progress.stage == Stage::Running && progress.cooldown == 0)
        progress.boostPressed = true;
}

void Race::advance(float delta, double scale)
{
    if ((progress.stage == Stage::Running || progress.stage == Stage::Countdown) && scale != 1.0)
        progress.practice = true;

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
        if (step(slice, input.horizontalAxis(), input.downPressed(), input.jumpPressed()))
            break;

    if (progress.recoveryTime == 0)
        gameplay.produceCollisions(racer.getId());

    updateCarFrame();
}

bool Race::step(float dt, float steering, bool throttle, bool brake)
{
    GameplaySystems::updateMovementPaths(objects, dt);
    const Point before = position();
    Point velocity{body.velocityX, body.velocityY};
    const Point previousForward = direction(progress.angle);
    const float longitudinal = dot(velocity, previousForward);
    const float speedFactor = std::clamp(std::abs(longitudinal) / 105.0f, 0.14f, 1.0f);
    const float turn = steering * speedFactor * (longitudinal < -3.0f ? -1.0f : 1.0f);
    progress.angle = std::remainder(progress.angle + turn * 2.55f * dt, 2.0f * Pi);

    const Point forward = direction(progress.angle);
    const Point across = perpendicular(forward);
    brake = brake && !throttle;
    if (brake)
        progress.boostTime = 0;
    const bool boosting = progress.boostTime > 0;
    const bool reverse = progress.reverse && !throttle;
    const float lateralGrip = brake ? 3.4f : 6.7f;
    velocity = velocity - across * (dot(velocity, across) * lateralGrip * dt);

    if (boosting)
        velocity = velocity + forward * (550.0f * dt);
    else if (brake || (reverse && longitudinal > 8.0f))
        velocity = velocity * std::max(0.0f, 1.0f - 5.7f * dt);
    else if (reverse)
        velocity = velocity - forward * (130.0f * dt);
    else if (throttle)
        velocity = velocity + forward * (280.0f * dt);

    velocity = velocity * (1.0f - dt * (throttle || boosting || reverse ? 0.63f : 1.28f));
    const float cap = boosting ? 425.0f : reverse ? 96.0f :
        std::max(290.0f, speed() - 185.0f * dt);
    const float magnitude = length(velocity);
    if (magnitude > cap)
        velocity = velocity * (cap / magnitude);

    body.velocityX = velocity.x;
    body.velocityY = velocity.y;
    objects.updateTimeline(DriveTimeline, dt);

    progress.elapsed += dt;
    const Point after = position();
    const bool hazardHit = progress.recoveryTime == 0 &&
        (Collision::checkCollision(racer, *traffic[0]) || Collision::checkCollision(racer, *traffic[1]) ||
         Collision::checkCollision(racer, barrier));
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
    else if (!hazardHit)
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
    return hazardHit;
}

void Race::passGate(Point before, Point after)
{
    const Gate gate = Track::gate(progress.nextGate);
    if (!gate.crossed(before, after))
        return;

    progress.lastGate = progress.nextGate;

    const bool finish = progress.nextGate == Track::GateCount - 1;
    Event event;
    event.type = CheckpointEvent;
    event.source = EventObjects::of(racer);
    event.shareable = !EventObjects::isOffline(event.source);
    event.payload = EventFields{{"lap", static_cast<int64_t>(progress.laps + 1)},
                                {"gate", static_cast<int64_t>(progress.nextGate + 1)}};
    events.raise(std::move(event));

    ++progress.nextGate;
    if (finish)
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
    rail.active = true;
    const bool touched = Collision::checkCollision(racer, rail);
    rail.active = false;
    if (!touched)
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

void Race::resetTraffic(float elapsed)
{
    for (std::size_t i = 0; i < traffic.size(); ++i)
    {
        auto &t = *traffic[i]->get<Transform>();
        auto &path = *traffic[i]->get<MovementPath>();
        const auto &route = Traffic[i];
        path.startX = route.corner.x;
        path.startY = route.corner.y;
        path.elapsedTime = elapsed;
        path.initialized = true;
        const float offset = std::sin(elapsed * path.speed) * path.distance;
        t.x = route.corner.x + (path.type == MovementPathType::Horizontal ? offset : 0);
        t.y = route.corner.y + (path.type == MovementPathType::Vertical ? offset : 0);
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
