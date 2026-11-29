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
    bool gasWasDown = false;
    bool brakeWasDown = false;
    int steering = 0;
    int collisions = 0;
    int deaths = 0;
    int spawns = 0;

    Sim() : race(pooledObjects(), events, camera)
    {
        InputSystem::clearChords();
        InputSystem::registerChord(Race::BoostAction, {SDL_SCANCODE_W, SDL_SCANCODE_SPACE});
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
                return (key == SDL_SCANCODE_W && gas) || (key == SDL_SCANCODE_SPACE && brake) ||
                       (key == SDL_SCANCODE_A && steering < 0) || (key == SDL_SCANCODE_D && steering > 0);
            },
            [&](SDL_Scancode key)
            {
                return (key == SDL_SCANCODE_W && gas && !gasWasDown) ||
                       (key == SDL_SCANCODE_SPACE && brake && !brakeWasDown);
            }};
        replay.beginFrame({dt, {{dt, 1, false}, {dt * static_cast<float>(scale), scale, dt == 0}}});
        InputSystem::poll(events, objects, keys);
        replay.dispatch(ReplayPhase::Input);
        if (!replay.isPlaying())
        {
            if (gas != race.state().throttle)
                race.input(Race::ThrottleAction, gas ? 1.0f : 0.0f);
            if (action)
                race.input(action);
        }
        race.advance(replay.getFrameTiming().timelines[1].delta);
        replay.dispatch(ReplayPhase::Update);
        replay.dispatch(ReplayPhase::Workers);
        replay.endFrame();
        objects.flushDestroyed();
        gasWasDown = gas;
        brakeWasDown = brake;
    }

    void start()
    {
        frame(0, Race::StartAction);
        require(race.state().stage == Stage::Countdown, "Enter did not begin the countdown");
        frame(1, nullptr, 0.5);
        require(race.state().countdown == 2.5f, "Countdown ignored half speed");
        frame(1, nullptr, 2.0);
        require(race.state().countdown == 0.5f, "Countdown ignored double speed");
        frame(0.5f);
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
    sim.start();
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
            sim.race.state().elapsed == 0 && length(sim.race.position() - Track::Grid) < 0.01f,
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
    const Point checkpoint = sim.race.state().recoveryPosition;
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
    sim.gas = sim.brake = true;
    sim.frame();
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
            saved.state.wrecks == played.state.wrecks, "Replay diverged from the recorded race");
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
    };

    render();
    race.input(Race::StartAction);
    engine.getEvents().dispatch();
    render();
    race.advance(3);
    render();
    objects.toggleScaleMode();
    render();
    objects.toggleScaleMode();
    auto finish = race.capture();
    finish.state.stage = Stage::Finished;
    finish.state.laps = 3;
    finish.state.elapsed = 48.25f;
    finish.state.splits = {16, 16.25f, 16};
    race.restore(finish);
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
        testReplay();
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
