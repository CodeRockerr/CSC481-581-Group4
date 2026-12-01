#include "Host.h"
#include "View.h"

#include "EventObjects.h"
#include "ShotControls.h"
#include "NetworkIdentity.h"

#include <chrono>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <utility>

using namespace cape;
using namespace std::chrono_literals;

namespace
{
constexpr float Step = 1.0f / 60;

void require(bool condition, const char *message)
{
    if (!condition)
        throw std::runtime_error(message);
}

void captureFrame(Engine &engine, const char *name)
{
    const char *folder = std::getenv("CAPE_CLASH_SHOTS");
    if (!folder)
        return;
    auto *renderer = engine.getRenderer().getHandle();
    engine.getRenderer().clear();
    std::vector<RenderItem> frame;
    engine.getObjects().copySnapshot(frame);
    engine.getObjects().drawSnapshot(frame, renderer, engine.getWindow().getWidth(),
                                     engine.getWindow().getHeight(), engine.getCamera());
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> pixels(SDL_RenderReadPixels(renderer, nullptr), SDL_DestroySurface);
    const std::string path = std::string(folder) + "/" + name + ".bmp";
    require(pixels && SDL_SaveBMP(pixels.get(), path.c_str()), "Could not save screenshot");
}

void advance(Match &match, EventManager &events, GameObjectManager &objects,
             int frames, Control volt = {}, Control frost = {})
{
    for (int frame = 0; frame < frames; ++frame)
    {
        match.advance(Step, {volt, frost});
        volt.block = volt.super = volt.tap = volt.lock = false;
        frost.block = frost.super = frost.tap = frost.lock = false;
        events.dispatch();
        objects.flushDestroyed();
    }
}

void testRules()
{
    EventManager events([] { return EventTime{0}; });
    GameObjectManager objects;
    Camera camera;
    objects.usePool(PoolSize);
    Match match(objects, events, camera);
    const auto arenaObjects = objects.poolInUse();
    int collisions = 0, deaths = 0, spawns = 0;
    events.subscribe(EventTypes::Collision, [&](const Event &) { ++collisions; });
    events.subscribe(EventTypes::Death, [&](const Event &) { ++deaths; });
    events.subscribe(EventTypes::Spawn, [&](const Event &) { ++spawns; });

    const auto outcome = [&](float angle, bool super = false, bool block = false, int chargeFrames = 78)
    {
        match.start();
        events.dispatch();
        auto close = match.capture();
        close.poses[0][0] -= 48;
        close.poses[1][0] = close.poses[0][0] + 300;
        close.round.fighters[0].aim = angle;
        match.restore(close);
        const int before = collisions;
        advance(match, events, objects, chargeFrames, {0, 0, true}, {1, 0, true});
        require(match.capture().shots.empty() && match.capture().poses[1] == close.poses[1],
                "Charging and out-of-turn inputs must not fire or move the other fighter");
        advance(match, events, objects, 1, {0, 0, false, false, super}, {0, 0, true});
        const auto launched = match.capture();
        require(launched.shots.size() == 1 && launched.shots[0].super == super,
                "Releasing Space must launch exactly one shot of the selected type");
        require(match.round().fighters[0].superReady != super, "Only a launched super should consume it");
        advance(match, events, objects, 1, {}, {0, 0, false, block});
        for (int i = 0; i < 350 && match.round().turn.phase == ShotPhase::Flight; ++i)
            advance(match, events, objects, 1);
        require(match.round().turn.phase == ShotPhase::Result && collisions == before + 1,
                "One shot should produce one confirmed impact");
        require(objects.poolInUse() == arenaObjects && objects.poolPeakUsage() > arenaObjects,
                "Spent shot should return its pool slot");
        auto result = match.round().turn;
        advance(match, events, objects, 75);
        require(match.round().turn.hero == 1 && match.round().turn.index == 1,
                "The turn should pass to the other fighter after the hit");
        return result;
    };

    const auto head = outcome(9);
    const auto body = outcome(1);
    const auto legs = outcome(-6);
    const auto light = outcome(10, false, false, 40);
    const auto blocked = outcome(1, false, true);
    const auto heavy = outcome(9, true);
    require(head.spot == HitSpot::Head && body.spot == HitSpot::Body && legs.spot == HitSpot::Legs,
            "Impact height should classify head, body and legs");
    require(head.damage > body.damage && body.damage > legs.damage && light.spot == HitSpot::Body &&
            light.damage < body.damage && blocked.guardHit && !body.guardHit &&
            std::abs(blocked.damage * 2 - body.damage) <= 1 &&
            heavy.damage > head.damage, "Damage should follow location, force, blocking and super power");

    match.start();
    events.dispatch();
    auto longShot = match.capture();
    longShot.round.fighters[0].aim = 15;
    match.restore(longShot);
    advance(match, events, objects, 1, {0, 0, true, true});
    require(!match.round().turn.guarding, "The shooter should not be able to raise the defender's shield");
    advance(match, events, objects, 78, {0, 0, true}, {0, 0, false, true});
    require(match.round().turn.phase == ShotPhase::Aim && match.round().turn.guarding,
            "Shift should raise the shield before the opponent releases a shot");
    advance(match, events, objects, 1);
    advance(match, events, objects, 66);
    require(match.round().turn.phase == ShotPhase::Flight && match.round().turn.guarding,
            "The shield should stay active through a long flight after Shift is released");
    for (int i = 0; i < 90 && match.round().turn.phase == ShotPhase::Flight; ++i)
        advance(match, events, objects, 1);
    require(match.round().turn.damage > 0 && match.round().turn.guardHit && !match.round().turn.guarding,
            "A guarded impact should lower the shield and report reduced damage");
    advance(match, events, objects, 75);
    require(!match.round().turn.guarding && !match.round().turn.guardHit && match.round().turn.hero == 1,
            "The shield and guard result should clear when the turn changes");

    match.start();
    events.dispatch();
    auto timeout = match.capture();
    timeout.round.turn.time = .02f;
    match.restore(timeout);
    auto paused = match.capture();
    match.advance(0, {{Control{-1, 1, true}, Control{1}}});
    require(match.capture().poses == paused.poses && match.round().turn.time == paused.round.turn.time,
            "Zero timeline delta should freeze aiming and the clock");
    advance(match, events, objects, 3);
    require(match.round().turn.spot == HitSpot::Timeout, "Waiting should time out the shot");
    auto handoff = match.capture();
    handoff.round.turn.time = .005f;
    match.restore(handoff);
    match.advance(.08f, {{Control{}, Control{1, 1, true}}});
    require(match.round().turn.hero == 1 && match.round().turn.charge == 0 &&
            match.capture().poses[1] == handoff.poses[1],
            "A timeout should pass the turn without applying inputs from the old turn");

    match.start();
    events.dispatch();
    advance(match, events, objects, 1, {0, 0, false, false, false, true});
    bool missed = false;
    for (int i = 0; i < 310 && match.round().turn.hero == 0; ++i)
    {
        advance(match, events, objects, 1);
        missed |= match.round().turn.spot == HitSpot::Miss;
    }
    require(missed && match.round().turn.hero == 1, "A shot that misses should still pass the turn");

    match.start();
    events.dispatch();
    for (int score = 1; score <= WinsNeeded; ++score)
    {
        auto near = match.capture();
        near.poses[0][0] = LeftEdge - FighterWidth / 2 - 5;
        near.round.fighters[0].grounded = false;
        match.restore(near);
        advance(match, events, objects, 58);
        require(match.round().cause == Cause::Ringout && match.round().fighters[1].wins == score &&
                deaths == score, "A ring-out must count once");
        advance(match, events, objects, 85);
    }
    require(match.round().phase == Phase::Finished && spawns > 2, "Three points should end the match");

    match.start();
    events.dispatch();
    while (objects.tryCreate("pool filler"))
    {
    }
    advance(match, events, objects, 1, {0, 0, true});
    advance(match, events, objects, 1);
    require(match.capture().shots.empty() && objects.poolAvailable() == 0 &&
            match.round().turn.phase == ShotPhase::Result, "Pool exhaustion should pass the shot cleanly");
    const auto id = objects.getAll().back()->getId();
    objects.destroy(id);
    objects.flushDestroyed();
    advance(match, events, objects, 52);
    advance(match, events, objects, 30, {}, {0, 0, true});
    advance(match, events, objects, 1);
    require(objects.poolInUse() == PoolSize && match.capture().shots.size() == 1,
            "Firing should resume after the pool releases a slot");
    const auto shot = match.capture();
    advance(match, events, objects, 8);
    const auto moved = match.capture().shots.front();
    match.restore(shot);
    advance(match, events, objects, 8);
    const auto resumed = match.capture().shots.front();
    require(resumed.x == moved.x && resumed.y == moved.y && resumed.vy == moved.vy,
            "A replay snapshot should preserve the projectile arc in flight");
}

void testShieldBudget()
{
    Engine engine("Cape Clash scorecard test", Width, Height);
    auto &objects = engine.getObjects();
    auto &events = engine.getEvents();
    objects.usePool(PoolSize);
    Match match(objects, events, engine.getCamera());
    View view(engine);
    match.start();
    events.dispatch();

    for (int round = 1; round <= WinsNeeded; ++round)
    {
        for (int defender = 0; defender < 2; ++defender)
        {
            auto shot = match.capture();
            shot.round.turn = {};
            shot.round.turn.hero = 1 - defender;
            match.restore(shot);
            const Control shield{0, 0, false, true};
            const Control volt = defender == 0 ? shield : Control{};
            const Control frost = defender == 1 ? shield : Control{};
            advance(match, events, objects, 1, volt, frost);
            advance(match, events, objects, 1, volt, frost);
            require(match.round().fighters[defender].shields == std::max(0, ShieldCharges - round) &&
                    match.round().turn.guarding == (round <= ShieldCharges),
                    "Each fighter should get two shield uses across rounds and only spend one per shot");
        }
        auto edge = match.capture();
        edge.poses[0][0] = LeftEdge - FighterWidth / 2 - 5;
        edge.round.fighters[0].grounded = false;
        match.restore(edge);
        advance(match, events, objects, 145);
        require(match.round().fighters[1].wins == round && match.round().history.back().round == round &&
                match.round().history.back().spot == HitSpot::Ringout,
                "History should retain the end of each round");
    }
    require(match.round().phase == Phase::Finished && match.round().history.size() == WinsNeeded,
            "The scorecard should retain the match results");
    view.draw(match.round(), nullptr, match.round().soloHero, 0);
    captureFrame(engine, "cape-scorecard");
    view.toggleHistory();
    view.draw(match.round(), nullptr, match.round().soloHero, 0);
    captureFrame(engine, "cape-history");
    match.start();
    events.dispatch();
    require(match.round().fighters[0].shields == ShieldCharges &&
            match.round().fighters[1].shields == ShieldCharges && match.round().history.empty(),
            "A new match should give both fighters two shields and clear history");
}

void testObstacles()
{
    EventManager events([] { return EventTime{0}; });
    GameObjectManager objects;
    Camera camera;
    objects.usePool(PoolSize);
    Match match(objects, events, camera);
    match.start();
    events.dispatch();

    const auto &barrier = *objects.findByName("roof barrier");
    const auto &drone = *objects.findByName("patrol drone");
    const auto initialDrone = drone.get<Transform>()->x;
    advance(match, events, objects, 90, {1});
    require(drone.get<Transform>()->x != initialDrone, "The drone should move during the turn");
    const auto *volt = match.fighter(0).get<Transform>();
    require(volt->x + volt->width / 2 < barrier.get<Transform>()->x, "The barrier should stop walking");

    for (const auto *obstacle : {&barrier, &drone})
    {
        match.start();
        events.dispatch();
        advance(match, events, objects, 24);
        auto snapshot = match.capture();
        const auto &t = *obstacle->get<Transform>();
        snapshot.round.turn.phase = ShotPhase::Flight;
        snapshot.shots.push_back({0, 0, t.x - 40, t.y + 2, 400, 0, 5, false});
        match.restore(snapshot);
        for (int i = 0; i < 46 && match.round().turn.phase == ShotPhase::Flight; ++i)
            advance(match, events, objects, 1);
        const auto expected = obstacle == &barrier ? HitSpot::Barrier : HitSpot::Drone;
        require(match.round().turn.spot == expected && match.capture().shots.empty() &&
                match.round().fighters[1].hp == Health, "Each obstacle should stop a shot without player damage");
    }
}

void testSoloOpponent()
{
    EventManager events([] { return EventTime{0}; });
    GameObjectManager objects;
    Camera camera;
    objects.usePool(PoolSize);
    Match match(objects, events, camera);
    match.start();
    events.dispatch();
    std::array<bool, 2> hit{};
    for (int i = 0; i < 2400 && !(hit[0] && hit[1]); ++i)
    {
        advance(match, events, objects, 1, match.rival(0), match.rival(1));
        for (int hero = 0; hero < 2; ++hero)
            hit[hero] |= match.round().fighters[hero].hp < Health;
    }
    require(hit[0] && hit[1], "The computer must be able to aim and land shots as either fighter");
}

void testAirborneKnockout()
{
    EventManager events([] { return EventTime{0}; });
    GameObjectManager objects;
    Camera camera;
    objects.usePool(PoolSize);
    Match match(objects, events, camera);

    for (const int wins : {0, WinsNeeded - 1})
    {
        match.start();
        events.dispatch();
        auto midJump = match.capture();
        const int loser = wins == 0 ? 1 : 0;
        const int winner = 1 - loser;
        midJump.round.fighters[loser].hp = 12;
        midJump.round.fighters[winner].wins = wins;
        midJump.round.fighters[winner].aim = 0;
        midJump.round.turn.hero = winner;
        midJump.round.turn.charge = 1;
        midJump.round.turn.charging = true;
        midJump.poses[1][0] = midJump.poses[0][0] + 114;
        for (int i = 0; i < 2; ++i)
        {
            midJump.poses[i][1] -= 85;
            midJump.poses[i][2] = -100;
            midJump.round.fighters[i].grounded = false;
        }
        match.restore(midJump);

        const auto &defeated = match.fighter(loser);
        const auto &pose = *defeated.get<Transform>();
        const auto &sprite = *defeated.get<Sprite>();
        for (int i = 0; i < 16 && match.round().phase == Phase::Fighting; ++i)
            advance(match, events, objects, 1);
        require(match.round().phase == Phase::Knockout && !match.round().fighters[loser].grounded,
                "The shot should knock out the fighter in the air");
        const float heightAtHit = pose.y;
        advance(match, events, objects, 8);
        require(pose.y > heightAtHit && pose.y + pose.height < Roof && sprite.frame == 10,
                "A knocked-out fighter should fall before playing the ground animation");
        advance(match, events, objects, 56);
        require(pose.y + pose.height == Roof && match.round().fighters[loser].grounded && sprite.frame == 15,
                "The last knockout pose should rest on the roof");
        advance(match, events, objects, 90);

        require(match.round().fighters[winner].wins == wins + 1, "Landing should never award another point");
        if (wins == 0)
            require(match.round().phase == Phase::Fighting && match.round().fighters[loser].hp == Health,
                    "The next round should start after the fighter lands");
        else
            require(match.round().phase == Phase::Finished && pose.y + pose.height == Roof && sprite.frame == 15,
                    "The last knockout should stay on the roof through the match result");
    }
}

void testReplay()
{
    Engine engine("Cape Clash solo test", Width, Height);
    auto &objects = engine.getObjects();
    auto &events = engine.getEvents();
    auto &replay = engine.getReplay();
    objects.usePool(PoolSize);
    Match match(objects, events, engine.getCamera());
    View view(engine);
    view.draw(match.round(), nullptr, match.round().soloHero, 0);
    captureFrame(engine, "cape-title");

    ShotControls controls(objects, events);
    const auto shift = [](SDL_Scancode key) { return key == SDL_SCANCODE_RSHIFT; };
    InputSystem::poll(events, objects, {shift, shift});
    events.dispatch();
    const auto block = controls.read();
    require(block.block && !block.super && !block.charge, "Shift alone should only block");
    replay.setStateCallbacks([&]() -> std::any { return match.capture(); }, [&](const std::any &snapshot)
    {
        view.clearEffects();
        match.restore(std::any_cast<const Match::Snapshot &>(snapshot));
        controls.reset();
    });
    controls.action(SelectAction, 1);
    events.dispatch();
    require(match.round().soloHero == 1, "Solo mode should let you choose Frost");
    match.start();
    events.dispatch();
    auto state = match.capture();
    state.round.turn.hero = 1;
    state.round.fighters[1].aim = 1;
    state.round.fighters[0].hp = 30;
    state.poses[0][0] += 400;
    match.restore(state);

    auto tick = [&](auto down, auto pressed)
    {
        replay.beginFrame({Step, {{Step, 1, false}}});
        InputSystem::poll(events, objects, {down, pressed});
        replay.dispatch(ReplayPhase::Input);
        if (!replay.isPlaying())
            controls.action(ChargeAction, down(SDL_SCANCODE_SPACE) ? 1 : 0);
        std::array<Control, 2> fighters{};
        fighters[match.round().soloHero] = controls.read();
        match.advance(replay.getFrameTiming().timelines[0].delta, fighters);
        replay.dispatch(ReplayPhase::Update);
        view.draw(match.round(), nullptr, match.round().soloHero, Step);
        replay.dispatch(ReplayPhase::Workers);
        replay.endFrame();
        objects.flushDestroyed();
    };

    replay.startRecording();
    constexpr int Frames = 229;
    for (int i = 0; i < Frames; ++i)
    {
        const auto down = [i](SDL_Scancode key)
        {
            return ((key == SDL_SCANCODE_UP || key == SDL_SCANCODE_DOWN) && i == 0) ||
                   (key == SDL_SCANCODE_W && i > 0 && i < 87) ||
                   (key == SDL_SCANCODE_S && i == 85);
        };
        const auto justDown = [i, down](SDL_Scancode key) { return (i == 0 || i == 85) && down(key); };
        tick(down, justDown);
        if (i < 87)
            require(match.round().turn.locked && match.round().fighters[1].aim == 1,
                    "The aim chord should lock in the selected angle");
        if (i == 85)
            require(match.round().turn.phase == ShotPhase::Flight && !match.round().fighters[1].superReady,
                    "S alone should immediately launch the Super Shot");
        if (i == 67)
            captureFrame(engine, "cape-aim");
        if (i == 101)
            captureFrame(engine, "cape-super");
    }
    const auto expected = match.capture();
    require(expected.round.fighters[1].wins == 1 && expected.round.fighters[0].hp == Health &&
            expected.round.phase == Phase::Fighting && !expected.round.fighters[1].superReady &&
            expected.round.fighters[1].shots == 1 && expected.round.fighters[1].hits == 1 &&
            expected.round.fighters[1].damageDealt == 30 && expected.round.history.size() == 1,
            "Solo recording should include a single-key Super Shot, knockout and respawn");

    replay.stop();
    auto switched = match.capture();
    switched.round.soloHero = 0;
    match.restore(switched);
    replay.startPlayback();
    for (int i = 0; i < Frames; ++i)
    {
        tick([](SDL_Scancode key) { return key == SDL_SCANCODE_A; }, [](SDL_Scancode) { return false; });
        if (i == 151)
            captureFrame(engine, "cape-replay");
    }
    const auto result = match.capture();
    require(!replay.isPlaying() && result.poses == expected.poses && result.round.soloHero == 1 &&
            result.round.fighters[1].wins == expected.round.fighters[1].wins &&
            result.round.turn.hero == expected.round.turn.hero &&
            result.round.history == expected.round.history &&
            result.round.fighters[1].superReady == expected.round.fighters[1].superReady,
            "Playback must repeat the shot and ignore live input");
}

struct Station
{
    EventManager events{[] { return EventTime{0}; }};
    GameObjectManager objects;
    std::unique_ptr<Client> client;
    Control control;
    int impacts = 0;
    int choice = -1;

    explicit Station(WireFormat format)
    {
        objects.usePool(PoolSize);
        client = std::make_unique<Client>(events, "127.0.0.1", 5787, format);
        events.subscribe(Impact, [&](const Event &e) { impacts += e.origin == EventOrigin::Network; });
    }

    void tick()
    {
        client->update(.01f, control, std::exchange(choice, -1));
        control.super = control.block = control.lock = false;
        events.dispatch();
        client->sync(objects, nullptr);
        objects.flushDestroyed();
    }

    void capture(const char *name)
    {
        if (!std::getenv("CAPE_CLASH_SHOTS"))
            return;
        Engine engine("Cape Clash network evidence", Width, Height);
        engine.getObjects().usePool(PoolSize);
        View view(engine);
        NetReplicator projection;
        std::vector<ObjectState> states;
        for (const auto &object : objects.getAll())
        {
            ObjectState state;
            if (NetReplicator::capture(*object, state))
                states.push_back(state);
        }
        projection.replaceAll(states);
        projection.sync(engine.getObjects(), [&](GameObject &o, const ObjectState &s) { view.dress(o, s.kind); });
        view.draw(client->round(), client.get(), client->hero() == 1 ? 1 : 0, 0);
        captureFrame(engine, name);
    }
};

void testNetwork()
{
    Server server(5787);
    Host host(server);
    std::exception_ptr failure;
    std::thread thread([&]
    {
        try { server.run(); }
        catch (...) { failure = std::current_exception(); }
    });
    try
    {
        Station volt(WireFormat::Binary);
        std::unique_ptr<Station> frost;
        auto await = [&](const std::function<bool()> &done, auto duration)
        {
            const auto limit = std::chrono::steady_clock::now() + duration;
            do
            {
                volt.tick();
                if (frost)
                    frost->tick();
                if (done())
                    return true;
                std::this_thread::sleep_for(10ms);
            } while (std::chrono::steady_clock::now() < limit);
            return false;
        };
        require(await([&] { return volt.client->isPlayer(); }, 3s), "First player did not join the lobby");
        volt.choice = 0;
        require(await([&] { return volt.client->hero() == 0; }, 3s), "First player did not lock in Volt");
        frost = std::make_unique<Station>(WireFormat::Text);
        auto both = [&](Phase phase, int score)
        {
            return volt.client->round().phase == phase && frost->client->round().phase == phase &&
                   volt.client->round().fighters[0].wins == score && frost->client->round().fighters[0].wins == score;
        };
        require(await([&] { return frost->client->isPlayer() && frost->client->takenHero() == 0; }, 3s),
                "Second player should see Volt is already taken");
        frost->choice = 0;
        const auto duplicate = std::chrono::steady_clock::now() + 300ms;
        await([&] { return std::chrono::steady_clock::now() >= duplicate; }, 1s);
        require(both(Phase::Waiting, 0) && frost->client->hero() < 0, "Two players cannot pick the same fighter");
        frost->choice = 1;
        require(await([&] { return both(Phase::Fighting, 0) && frost->client->hero() == 1; }, 3s),
                "Two chosen fighters did not enter the same match");
        volt.control.axis = 1;
        require(await([&]
        {
            const auto *copy = EventObjects::resolve(frost->objects, {0, 1});
            return copy && copy->get<Transform>()->x > 270 && !copy->has<Collider>();
        }, 3s), "Frost should see Volt moving on the shared rooftop");
        volt.control = {0, -1};
        require(await([&] { return volt.client->round().fighters[0].aim <= 14; }, 3s),
                "Both clients should receive the aim angle");
        volt.control = {};
        volt.control.lock = true;
        require(await([&] { return volt.client->round().turn.locked && frost->client->round().turn.locked; }, 3s),
                "Both clients should see the explicit aim lock");
        volt.control.charge = true;
        frost->control.charge = true;
        frost->control.block = true;
        require(await([&] { return volt.client->round().turn.charging; }, 3s), "Volt should begin charging");
        const float lockedAngle = volt.client->round().fighters[0].aim;
        volt.control.aim = 1;
        require(await([&]
        {
            return volt.client->round().turn.charge >= .98f && frost->client->round().turn.charge >= .98f;
        }, 3s), "Both clients should receive the shot power");
        require(volt.client->round().fighters[0].aim == lockedAngle && frost->client->round().fighters[0].aim == lockedAngle,
                "Both clients should hold the same angle while charging");
        require(volt.client->round().turn.guarding && frost->client->round().turn.guarding &&
                volt.client->round().fighters[1].shields == 1 && frost->client->round().fighters[1].shields == 1,
                "Both clients should see the shield before the shot is released");
        require(volt.objects.poolInUse() == 4 && frost->objects.poolInUse() == 4,
                "Holding Space and out-of-turn inputs must not launch a shot");
        volt.control.charge = false;
        frost->control.charge = false;
        require(await([&] { return volt.objects.poolInUse() == 5 && frost->objects.poolInUse() == 5; }, 3s),
                "Releasing one charge should create one replicated shot");
        require(await([&] { return volt.impacts == 1 && frost->impacts == 1; }, 4s),
                "Confirmed hit event did not reach both clients");
        require(await([&]
        {
            const auto &a = volt.client->round();
            const auto &b = frost->client->round();
            return a.turn.phase == ShotPhase::Result && b.turn.phase == ShotPhase::Result &&
                   a.turn.spot == b.turn.spot && a.turn.guardHit && b.turn.guardHit &&
                   a.turn.damage == b.turn.damage && a.turn.damage > 0 &&
                   a.history.size() == 1 && a.history == b.history && a.history.back().blocked &&
                   a.fighters[0].shots == 1 && b.fighters[0].shots == 1 &&
                   a.fighters[0].hits == 1 && b.fighters[0].hits == 1 &&
                   a.fighters[0].damageDealt == a.turn.damage && b.fighters[0].damageDealt == a.turn.damage &&
                   a.fighters[1].hp == Health - a.turn.damage && b.fighters[1].hp == a.fighters[1].hp;
        }, 2s), "Both clients should report the same hit location and damage");
        volt.capture("cape-network-hit");
        require(await([&]
        {
            return volt.client->round().turn.hero == 1 && frost->client->round().turn.hero == 1;
        }, 3s), "Both clients should pass the turn to Frost");
        frost->control = {0, 0, false, false, true};
        require(await([&]
        {
            bool super = false;
            volt.objects.forEach<NetworkIdentity>([&](GameObject &, const NetworkIdentity &id)
            {
                super |= id.kind == SuperKind + 1;
            });
            return super && !volt.client->round().fighters[1].superReady;
        }, 3s), "Volt should see Frost's super shot and spent charge");
        frost.reset();
        require(await([&] { return volt.client->round().phase == Phase::Waiting; }, 4s), "Leaving should return the match to waiting");
        frost = std::make_unique<Station>(WireFormat::Text);
        require(await([&] { return frost->client->isPlayer() && volt.client->hero() < 0; }, 3s),
                "Leaving should release both picks");
        volt.choice = 1;
        frost->choice = 0;
        require(await([&] { return both(Phase::Fighting, 0) && volt.client->hero() == 1 && frost->client->hero() == 0; }, 3s),
                "A replacement player did not get a fresh round");
    }
    catch (...)
    {
        server.stop();
        thread.join();
        if (failure)
            std::rethrow_exception(failure);
        throw;
    }
    server.stop();
    thread.join();
    if (failure)
        std::rethrow_exception(failure);
}
}

int main(int argc, char **argv)
{
    try
    {
        if (argc == 2 && std::string_view(argv[1]) == "network")
            testNetwork();
        else
        {
            testRules();
            testShieldBudget();
            testObstacles();
            testSoloOpponent();
            testAirborneKnockout();
            testReplay();
        }
        std::cout << "Cape Clash checks passed\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
