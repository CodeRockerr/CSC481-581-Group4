#include "RaceView.h"
#include "InputSystem.h"

#include <iostream>
#include <stdexcept>

using namespace midnight;

namespace
{
void require(bool condition, const char *message)
{
    if (!condition)
        throw std::runtime_error(message);
}

struct Sim
{
    EventManager events{[] { return EventTime{0}; }};
    ReplayController replay{events};
    GameObjectManager objects;
    Camera camera;
    Race race;
    bool gas = false;
    bool brake = false;
    SDL_Scancode gasKey = SDL_SCANCODE_W;
    bool brakeWasDown = false;
    int steering = 0;
    int collisions = 0;
    int deaths = 0;
    int spawns = 0;

    Sim() : race(pooledObjects(), events, camera)
    {
        InputSystem::clearChords();
        Race::bindInput();
        replay.setStateCallbacks([&]() -> std::any { return race.capture(); },
                                 [&](const std::any &state) { race.restore(std::any_cast<const Race::Snapshot &>(state)); });
        events.subscribe(EventTypes::Collision, [&](const Event &) { ++collisions; });
        events.subscribe(EventTypes::Death, [&](const Event &) { ++deaths; });
        events.subscribe(EventTypes::Spawn, [&](const Event &) { ++spawns; });
    }

    GameObjectManager &pooledObjects()
    {
        objects.usePool(Race::PoolCapacity);
        return objects;
    }

    void frame(float dt = 1.0f / 60.0f, const char *action = nullptr, double scale = 1)
    {
        const InputSystem::KeySource keys{
            [&](SDL_Scancode key)
            {
                return (key == gasKey && gas) || (key == SDL_SCANCODE_SPACE && brake) ||
                       (key == SDL_SCANCODE_A && steering < 0) || (key == SDL_SCANCODE_D && steering > 0);
            },
            [&](SDL_Scancode key)
            {
                return key == SDL_SCANCODE_SPACE && brake && !brakeWasDown;
            }};
        replay.beginFrame({dt, {{dt, 1, false}, {dt * static_cast<float>(scale), scale, dt == 0}}});
        InputSystem::poll(events, objects, keys);
        replay.dispatch(ReplayPhase::Input);
        if (!replay.isPlaying() && action)
            race.input(action);
        const auto &timing = replay.getFrameTiming().timelines[1];
        race.advance(timing.delta, timing.scale);
        replay.dispatch(ReplayPhase::Update);
        replay.dispatch(ReplayPhase::Workers);
        replay.endFrame();
        objects.flushDestroyed();
        brakeWasDown = brake;
    }

    void start(bool practice = false)
    {
        frame(0, Race::StartAction);
        require(race.state().stage == Stage::Countdown, "Enter did not begin the countdown");
        if (practice)
        {
            frame(1, nullptr, 0.5);
            require(race.state().countdown == 2.5f, "Countdown ignored half speed");
            frame(1, nullptr, 2.0);
            require(race.state().countdown == 0.5f, "Countdown ignored double speed");
            frame(0.5f);
            require(race.state().practice, "Restoring normal speed hid the practice status");
        }
        else
        {
            frame(3);
        }
        require(race.state().stage == Stage::Running, "Countdown did not start the race");
    }

    void cross(int gateIndex, bool correctDirection)
    {
        const Gate gate = Track::gate(gateIndex);
        const Point forward = gate.forward * (correctDirection ? 1.0f : -1.0f);
        auto state = race.capture();
        state.position = gate.center - forward * 2.0f;
        state.velocity = forward * 210.0f;
        state.state.angle = heading(forward);
        race.restore(state);
        frame(1.0f / 30.0f);
    }
};

void testCrossings()
{
    Sim sim;
    sim.start(true);
    const Gate gate = Track::gate(0);
    const Point beyond = gate.center + perpendicular(gate.forward) * 60;
    require(!gate.crossed(beyond - gate.forward, beyond + gate.forward), "A crossing outside the road counted");
    require(!gate.crossed(gate.center, gate.center + gate.forward), "A sustained crossing counted");
    sim.cross(3, true);
    sim.cross(1, true);
    sim.cross(0, false);
    require(sim.race.state().nextGate == 0 && sim.race.state().laps == 0, "A shortcut or reverse counted");
    sim.cross(0, true);
    sim.cross(0, true);
    require(sim.race.state().nextGate == 1 && sim.race.state().laps == 0, "A repeated gate counted");
    sim.frame(0, Race::RestartAction);
    require(sim.race.state().stage == Stage::Countdown && sim.race.state().nextGate == 0 &&
            sim.race.state().elapsed == 0 && !sim.race.state().practice && length(sim.race.position() - Track::Grid) < 0.01f,
            "Restart did not clear the race");
}

void testFullRace()
{
    Sim sim;
    sim.start();
    int waypoint = 0;
    const int points = static_cast<int>(Track::Centerline.size());
    for (int frame = 0; frame < 60 * 135 && sim.race.state().stage == Stage::Running; ++frame)
    {
        const Point current = sim.race.position();
        const auto &state = sim.race.state();
        while (length(Track::Centerline[waypoint] - current) < 33.0f)
            waypoint = (waypoint + 1) % points;

        const Point target = Track::Centerline[waypoint];
        const float error = std::remainder(heading(target - current) - state.angle, 6.2831853f);
        sim.steering = error > 0.032f ? 1 : error < -0.032f ? -1 : 0;
        const Point afterTarget = Track::Centerline[(waypoint + 1) % points];
        const float turn = std::abs(std::remainder(heading(afterTarget - target) -
                                                   heading(target - current), 6.2831853f));
        const float desiredSpeed = std::abs(error) > .23f || turn > .43f ? 138.0f : 273.0f;
        const float speed = sim.race.speed();
        sim.gas = speed < desiredSpeed;
        sim.brake = speed > desiredSpeed + 31.0f;
        if (sim.brake)
            sim.gas = false;
        sim.frame();
    }

    const auto &result = sim.race.state();
    std::cout << "Full race: " << result.laps << " laps, " << result.elapsed << " s, "
              << result.wrecks << " recoveries\n";
    require(result.stage == Stage::Finished && result.laps == 3 && result.wrecks == 0,
            "Steering and throttle did not complete three clean laps");
    require(result.elapsed <= Race::QualifyingTime, "A clean race could not qualify");
    const float total = result.splits[0] + result.splits[1] + result.splits[2];
    require(result.splits[0] > 0 && result.splits[1] > 0 && result.splits[2] > 0 &&
            std::abs(result.elapsed - total) < 0.01f, "Lap splits do not match the result");
    const float elapsed = result.elapsed;
    const Point finish = sim.race.position();
    sim.frame();
    require(elapsed == result.elapsed && length(finish - sim.race.position()) < 0.01f,
            "The finished race was still running");
}

void testRecoveryAndPool()
{
    Sim sim;
    sim.start();
    sim.cross(0, true);
    const Point checkpoint = sim.race.recoveryPosition();
    auto state = sim.race.capture();
    state.position = {531, 707 + Track::CarLimit - 0.4f};
    state.velocity = {0, 275};
    state.state.angle = 1.5707963f;
    sim.race.restore(state);
    const float elapsed = sim.race.state().elapsed;
    sim.frame();
    require(sim.collisions == 1 && sim.deaths == 1 && sim.spawns == 1, "Guardrail recovery events were not dispatched");
    require(sim.race.state().elapsed >= elapsed + 2.5f && sim.race.state().nextGate == 1 &&
            sim.race.state().wrecks == 1 && length(sim.race.position() - checkpoint) < 0.01f,
            "Recovery did not return to the last gate with a penalty");

    state = sim.race.capture();
    state.position = {775, 707};
    state.velocity = {-200, 0};
    state.state.angle = Track::GridHeading;
    sim.race.restore(state);
    const std::size_t initial = sim.objects.poolInUse();
    sim.gas = sim.brake = true;
    sim.frame();
    require(sim.race.state().boostTime > 0 && sim.race.state().cooldown > 3.9f &&
            sim.objects.poolInUse() > initial, "Nitro chord did not make pooled spray");
    sim.frame(0);
    auto paused = sim.race.capture();
    sim.frame(0);
    require(sim.race.state().elapsed == paused.state.elapsed &&
            sim.race.state().cooldown == paused.state.cooldown &&
            length(sim.race.position() - paused.position) < 0.01f, "Pause advanced race state");

    sim.gas = sim.brake = false;
    for (int i = 0; i < 68; ++i)
        sim.frame();
    state = sim.race.capture();
    state.position = {775, 707};
    state.velocity = {-180, 0};
    state.state.angle = Track::GridHeading;
    sim.race.restore(state);
    sim.gas = sim.brake = true;
    const float speedBefore = sim.race.speed();
    sim.frame();
    require(sim.race.speed() >= speedBefore, "Throttle plus Space braked during cooldown");
    require(sim.race.state().boostTime == 0 && sim.race.state().cooldown > 0,
            "Repressing the chord skipped the cooldown");
    sim.gas = sim.brake = false;
    for (int i = 0; i < 245; ++i)
        sim.frame();
    require(sim.objects.poolInUse() == initial && sim.race.state().cooldown == 0,
            "Expired spray did not release pooled slots");

    while (sim.objects.poolAvailable() > 0)
        sim.objects.create("test filler");
    state = sim.race.capture();
    state.position = {775, 707};
    state.velocity = {-210, 0};
    state.state.angle = Track::GridHeading;
    sim.race.restore(state);
    sim.gas = sim.brake = true;
    sim.frame();
    require(sim.race.state().boostTime > 0 && sim.objects.poolAvailable() == 0,
            "Pool exhaustion blocked essential boost gameplay");
}

void testNitroAliases()
{
    for (auto key : {SDL_SCANCODE_W, SDL_SCANCODE_UP})
    {
        Sim sim;
        sim.gasKey = key;
        sim.start();
        auto state = sim.race.capture();
        state.velocity = {-180, 0};
        sim.race.restore(state);
        sim.brake = true;
        sim.frame();
        require(sim.race.speed() < 180.0f && sim.race.state().boostTime == 0,
                "Space alone did not brake");
        sim.gas = true;
        const float before = sim.race.speed();
        sim.frame();
        require(sim.race.speed() > before && sim.race.state().boostTime > 0,
                "Adding the accelerator to Space did not trigger nitro");
        for (int i = 0; i < 260; ++i)
            sim.frame();

        require(sim.race.state().cooldown == 0 && sim.race.state().boostTime == 0,
                "Holding the chord retriggered nitro");

        state = sim.race.capture();
        state.position = Track::Grid;
        state.velocity = {-180, 0};
        state.state.angle = Track::GridHeading;
        sim.race.restore(state);
        sim.brake = false;
        sim.frame();
        sim.brake = true;
        sim.frame();
        require(sim.race.state().boostTime > 0, "Releasing Space did not rearm the chord");
        sim.gas = false;
        sim.frame();
        require(sim.race.state().boostTime == 0, "Braking did not cancel active nitro");
    }
}

void testSweeper()
{
    Sim sim;
    sim.start();
    const auto &truck = *sim.race.sweeper().get<Transform>();
    const auto &van = *sim.race.serviceVan().get<Transform>();
    require(truck.x >= 580 && truck.x + truck.width < 688,
            "Sweeper was placed outside the open tunnel approach");
    const float first = truck.y;
    const float vanStart = van.x;
    sim.frame();
    require(van.x > vanStart, "Service van did not move horizontally");
    require(truck.y > first, "Sweeper did not move through the engine path system");
    const float moved = truck.y;
    const float vanMoved = van.x;
    sim.frame(0);
    require(truck.y == moved && van.x == vanMoved, "Traffic moved while paused");

    auto state = sim.race.capture();
    state.position = {truck.x + truck.width / 2, truck.y + truck.height / 2};
    state.velocity = {0, 0};
    sim.race.restore(state);
    sim.frame();
    require(sim.deaths == 1 && sim.spawns == 1 && sim.race.state().recoveryCause == Recovery::Sweeper &&
            length(sim.race.position() - Track::Grid) < .01f, "Sweeper overlap did not cause one recovery");
    sim.frame();
    require(sim.deaths == 1, "Sweeper hit fired twice");
}

void testBarricade()
{
    Sim sim;
    sim.start();
    sim.cross(0, true);
    const Point checkpoint = sim.race.recoveryPosition();
    const auto &barricade = sim.race.barricade();
    const auto &block = *barricade.get<Transform>();
    const Point fixed{block.x, block.y};
    for (int i = 0; i < 60; ++i)
        sim.frame();
    require(!barricade.has<MovementPath>() && block.x == fixed.x && block.y == fixed.y,
            "The fixed barricade moved during the race");

    auto state = sim.race.capture();
    state.position = {block.x + block.width + 15, block.y + block.height / 2};
    state.velocity = {-200, 0};
    state.state.angle = Track::GridHeading;
    sim.race.restore(state);
    const float elapsed = sim.race.state().elapsed;
    for (int i = 0; i < 12; ++i)
        sim.frame();

    require(sim.collisions == 1 && sim.deaths == 1 && sim.spawns == 1 &&
            sim.race.state().recoveryCause == Recovery::Barricade &&
            sim.race.state().elapsed >= elapsed + 2.5f &&
            length(sim.race.position() - checkpoint) < .01f,
            "Barricade impact did not trigger one checkpoint recovery");
}

void testReplay()
{
    Sim sim;
    sim.start();
    sim.cross(0, true);
    auto state = sim.race.capture();
    state.position = {531, 707 + Track::CarLimit - 0.4f};
    state.velocity = {0, 275};
    state.state.angle = 1.5707963f;
    sim.race.restore(state);
    sim.replay.startRecording();
    sim.gas = true;
    for (int frame = 0; frame < 72; ++frame)
    {
        sim.brake = frame >= 6 && frame < 10;
        sim.steering = frame >= 12 && frame < 21 ? -1 : 0;
        sim.frame(frame >= 13 && frame < 19 ? 0 : 1.0f / 60.0f, nullptr, frame > 43 ? 2 : 1);
    }
    const auto saved = sim.race.capture();
    require(saved.state.wrecks == 1 && saved.state.nextGate == 1, "Recording did not include a checkpoint recovery");
    sim.replay.stop();
    sim.frame(0);
    const auto &recording = sim.replay.getRecording();
    require(recording.frames.size() == 72, "Replay did not record every frame");
    sim.frame(0, Race::RestartAction);
    sim.gas = false;
    sim.brake = true;
    sim.steering = 1;
    sim.replay.startPlayback();
    for (std::size_t frame = 0; frame < recording.frames.size(); ++frame)
        sim.frame(1.0f / 30.0f, Race::RestartAction);

    const auto played = sim.race.capture();
    require(!sim.replay.isPlaying() && length(saved.position - played.position) < .01f &&
            length(saved.velocity - played.velocity) < .01f &&
            saved.state.laps == played.state.laps && saved.state.nextGate == played.state.nextGate &&
            saved.state.elapsed == played.state.elapsed && saved.state.cooldown == played.state.cooldown &&
            saved.state.wrecks == played.state.wrecks && saved.trafficTime == played.trafficTime &&
            saved.state.practice == played.state.practice, "Replay diverged from the recorded race");
}

void testPersonalBest()
{
    RaceState state;
    BestTime best;
    state.stage = Stage::Finished;
    state.elapsed = 51.0f;
    auto result = best.finish(state, false);
    require(result.best == 5100 && !result.delta && result.newBest, "The first run did not set a best time");

    state.elapsed = 49.75f;
    result = best.finish(state, false);
    require(result.best == 4975 && result.delta == -125 && result.newBest, "The faster run did not set a best time");
    state.elapsed = 50.25f;
    result = best.finish(state, false);
    require(result.best == 4975 && result.delta == 50 && !result.newBest, "The slower run changed the best time");

    state.elapsed = 48.0f;
    state.practice = true;
    result = best.finish(state, false);
    require(result.best == 4975 && !result.delta && !result.newBest, "Practice changed the best time");
    state.practice = false;
    result = best.finish(state, true);
    require(result.best == 4975 && result.replay && !result.delta && !result.newBest, "Replay changed the best time");
    state.elapsed = 49.75f;
    result = best.finish(state, false);
    require(result.best == 4975 && result.delta == 0 && !result.newBest, "An equal time did not show a tie");
}

void testRendering()
{
    Engine engine("Midnight City test", RaceView::Width, RaceView::Height);
    auto &objects = engine.getObjects();
    objects.usePool(Race::PoolCapacity);
    Race race(objects, engine.getEvents(), engine.getCamera());
    RaceView view(engine, race);
    auto *renderer = engine.getRenderer().getHandle();

    const auto render = [&]
    {
        view.draw();
        view.draw();
        std::vector<RenderItem> snapshot;
        objects.copySnapshot(snapshot);
        engine.getRenderer().clear();
        const auto &window = engine.getWindow();
        objects.drawSnapshot(snapshot, renderer, window.getWidth(), window.getHeight(), engine.getCamera());
        std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> pixels(
            SDL_RenderReadPixels(renderer, nullptr), SDL_DestroySurface);
        require(pixels != nullptr, "The game frame did not render");
        Uint8 r, g, b;
        require(SDL_ReadSurfacePixel(pixels.get(), pixels->w - 2, pixels->h - 2, &r, &g, &b, nullptr) &&
                !(r == 0 && g == 90 && b == 180), "The frame did not fill the viewport");
        return pixels;
    };

    render();
    race.input(Race::StartAction);
    engine.getEvents().dispatch();
    render();
    race.advance(3);
    render();
    const float proportional = engine.getCamera().getZoom();
    objects.toggleScaleMode();
    render();
    require(engine.getCamera().getZoom() == 1.0f && proportional != 1.0f,
            "Switching to pixel view did not change the world zoom");

    auto tunnel = race.capture();
    tunnel.position = {1270, 226};
    tunnel.state.angle = 0;
    race.restore(tunnel);
    const auto withCar = render();
    race.car().get<Sprite>()->visible = false;
    const auto roadOnly = render();
    const auto pixel = [&](SDL_Surface *frame, Point world)
    {
        float x, y;
        engine.getCamera().worldToScreen(world.x, world.y, x, y);
        Uint8 r, g, b;
        require(SDL_ReadSurfacePixel(frame, static_cast<int>(x), static_cast<int>(y), &r, &g, &b, nullptr),
                "Render check was outside the visible viewport");
        return std::array<Uint8, 3>{r, g, b};
    };
    require(pixel(withCar.get(), {1264, 226}) == pixel(roadOnly.get(), {1264, 226}),
            "The car still draws in front of the tunnel pillar");
    require(pixel(withCar.get(), {1288, 226}) != pixel(roadOnly.get(), {1288, 226}),
            "The tunnel layer hid the car on the open road");
    race.car().get<Sprite>()->visible = true;

    auto boost = race.capture();
    boost.position = {915, 707};
    boost.state.elapsed = 4;
    boost.state.boostTime = 0.65f;
    race.restore(boost);
    const auto withFlame = render();
    const auto flame = objects.findByName("nitro exhaust");
    require(flame && flame->get<Sprite>()->visible && flame->get<Transform>()->x < boost.position.x,
            "Active nitro did not place a flame behind the car");
    const int firstFlame = flame->get<Sprite>()->frame;
    const auto warm = pixel(withFlame.get(), {875, 705});
    require(warm[0] > 220 && warm[0] > warm[1] && warm[1] > warm[2], "The nitro flame did not render");

    boost.state.boostTime = 0.58f;
    race.restore(boost);
    view.draw();
    require(flame->get<Sprite>()->frame != firstFlame, "The nitro flame did not flicker");
    boost.state.angle = Track::GridHeading;
    race.restore(boost);
    view.draw();
    require(flame->get<Transform>()->x > boost.position.x, "The flame did not follow the car's heading");

    boost.state.angle = 0;
    boost.state.boostTime = 0;
    race.restore(boost);
    const auto withoutFlame = render();
    require(!flame->get<Sprite>()->visible && pixel(withoutFlame.get(), {875, 705}) != warm,
            "The flame stayed visible after nitro ended");

    objects.toggleScaleMode();
    auto finish = race.capture();
    finish.state.stage = Stage::Finished;
    finish.state.laps = 3;
    finish.state.elapsed = 48.25f;
    finish.state.splits = {16, 16.25f, 16};
    race.restore(finish);
    BestTime best;
    view.setResult(best.finish(race.state(), false));
    render();
}
}

int main()
{
    try
    {
        testCrossings();
        testFullRace();
        testRecoveryAndPool();
        testNitroAliases();
        testSweeper();
        testBarricade();
        testReplay();
        testPersonalBest();
        testRendering();
        std::cout << "Midnight City verified\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
