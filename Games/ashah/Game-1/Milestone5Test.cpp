#include "SeaDashTrail.h"
#include "SeaReplay.h"
#include "SpawnPoint.h"
#include <cmath>
#include <iostream>
#include <set>

namespace
{
    void require(bool condition, const char *message)
    {
        if (!condition) throw std::runtime_error(message);
    }

    struct Dive
    {
        Engine engine{"Current Dash check", 320, 200};
        Sea::Progress progress;
        Sea::PlayerMotion motion;
        Sea::DashTrail trail;
        std::vector<uint32_t> pearls;
        GameObject &player = engine.getObjects().create("captain");
        Sea::Events events{engine, player, progress, motion, pearls,
                           [](const std::string &, float) {}, [&]() { trail.clear(); }};
        std::set<SDL_Scancode> held;

        Dive()
        {
            player.add<Transform>(450, 760, Sea::DiverWidth, Sea::DiverHeight);
            player.add<Collider>();
            player.add<PhysicsBody>(-1, true);
            player.add<PlayerInput>(Sea::MoveSpeed, Sea::JumpSpeed);
            player.add<PlayerIntent>();
            auto &spawn = engine.getObjects().create();
            spawn.add<Transform>(50, 350, 24, 24);
            spawn.add<SpawnPoint>(Sea::Spawns[0].name);
            engine.getPhysics().setGravity(Sea::Gravity);
            Sea::registerDashChords();
            events.onDash = [&](int direction)
            {
                if (!Sea::startCurrentDash(position(), motion, direction)) return false;
                trail.emit(position(), direction, nullptr);
                return true;
            };
            engine.getReplay().setStateCallbacks([&]() -> std::any
            {
                Sea::ReplayState state{};
                state.objects = Sea::captureObjects(engine.getObjects());
                state.progress = progress;
                state.motion = motion;
                state.events = events.capture();
                return state;
            }, [&](const std::any &saved)
            {
                const auto &state = std::any_cast<const Sea::ReplayState &>(saved);
                Sea::restoreObjects(engine.getObjects(), state.objects);
                progress = state.progress;
                motion = state.motion;
                events.restore(state.events);
                InputSystem::resetChords();
                trail.clear();
            });
        }

        ~Dive() { InputSystem::clearChords(); }

        Transform &position() { return *player.get<Transform>(); }

        void frame(std::set<SDL_Scancode> keys = {}, float liveDelta = .02f, bool paused = false)
        {
            auto &replay = engine.getReplay();
            const float delta = paused ? 0.f : liveDelta;
            replay.beginFrame({liveDelta, {{delta, 1, paused}, {delta, 1, paused}}});
            const auto timing = replay.getFrameTiming().timelines[Engine::PlayerTime];
            auto &timeline = engine.getTimeline(Engine::PlayerTime);
            if (timing.paused) timeline.pause(); else timeline.unpause();
            InputSystem::poll(engine.getEvents(), engine.getObjects(), {
                [&](SDL_Scancode key) { return keys.count(key) != 0; },
                [&](SDL_Scancode key) { return keys.count(key) != 0 && held.count(key) == 0; }
            });
            held = std::move(keys);
            replay.dispatch(ReplayPhase::Input);
            trail.update(timing.delta);
            const auto &input = *player.get<PlayerIntent>();
            Sea::movePlayer(engine.getObjects(), player, motion, engine.getPhysics(), timing.delta,
                            input.moveX, input.jumpPressed, {}, input.jumpHeld, input.downHeld);
            replay.dispatch(ReplayPhase::Update);
            replay.dispatch(ReplayPhase::Workers);
            replay.endFrame();
        }
    };

    const std::set<SDL_Scancode> Right{SDL_SCANCODE_D, SDL_SCANCODE_SPACE};
    const std::set<SDL_Scancode> Left{SDL_SCANCODE_A, SDL_SCANCODE_SPACE};

    void dashRules()
    {
        Dive dive;
        dive.position().y = 350;
        dive.frame(Right);
        require(dive.motion.dashRemaining == 0, "Dash fired above water");
        dive.position().y = 760;
        dive.frame({SDL_SCANCODE_D});
        require(dive.motion.dashRemaining == 0 && dive.player.get<PlayerIntent>()->moveX == 1,
                "Steering alone must remain available");
        dive.frame({SDL_SCANCODE_SPACE});
        require(dive.motion.dashRemaining == 0 && dive.player.get<PlayerIntent>()->jumpHeld,
                "Swimming alone must remain available");
        dive.frame(Right, .02f, true);
        dive.frame(Right);
        require(dive.trail.inUse() == 0, "A chord held through pause fired on resume");
        dive.frame();
        dive.frame({SDL_SCANCODE_A, SDL_SCANCODE_D, SDL_SCANCODE_SPACE});
        require(dive.trail.inUse() == 0, "Opposing directions must cancel");
        dive.frame();

        const float start = dive.position().x;
        dive.frame(Right);
        require(dive.position().x > start + 12 && dive.motion.dashDirection == 1 &&
                dive.trail.inUse() == 8 && dive.events.recentEvents().back() == "Current Dash right - Input",
                "Right chord must dash, create pooled bubbles and log the action");
        const auto motion = dive.motion;
        const float pausedX = dive.position().x;
        for (int i = 0; i < 24; ++i) dive.frame(Right, .02f, true);
        require(dive.position().x == pausedX && dive.motion.dashRemaining == motion.dashRemaining &&
                dive.motion.dashCooldown == motion.dashCooldown && dive.trail.inUse() == 8,
                "Pause changed dash motion, timers or bubbles");
        dive.frame();
        dive.frame(Left);
        require(dive.motion.dashDirection == 1 && dive.events.recentEvents().size() == 1,
                "Cooldown accepted another dash");
        for (int i = 0; i < 55; ++i) dive.frame(Left);
        require(dive.motion.dashRemaining == 0 && dive.motion.dashCooldown == 0 &&
                dive.trail.inUse() == 0 && dive.events.recentEvents().size() == 1,
                "Held chord repeated or expired bubbles did not return to the pool");

        dive.frame();
        const float beforeLeft = dive.position().x;
        dive.frame(Left);
        require(dive.position().x < beforeLeft - 12 && dive.trail.inUse() == 8 &&
                dive.events.recentEvents().back() == "Current Dash left - Input",
                "Left chord did not reuse released slots");
        dive.events.respawn();
        dive.engine.getEvents().dispatch();
        require(dive.trail.inUse() == 0 && dive.motion.dashRemaining == 0 && dive.motion.dashCooldown == 0,
                "Respawn left dash state or bubbles behind");
        dive.motion.grounded = true;
        dive.position().y = 760;
        require(!Sea::startCurrentDash(dive.position(), dive.motion, 1),
                "A grounded diver must not dash");
    }

    void pooledTrail()
    {
        Sea::DashTrail trail(4);
        Transform diver(450, 760, Sea::DiverWidth, Sea::DiverHeight);
        trail.emit(diver, 1, nullptr);
        trail.emit(diver, -1, nullptr);
        require(trail.inUse() == 4 && trail.peak() == 4, "Trail exceeded its fixed capacity");
        trail.update(.37f);
        require(trail.inUse() == 0, "Expired particles did not return all slots");
        trail.emit(diver, -1, nullptr);
        require(trail.inUse() == 4, "Released particle slots were not reused");
        trail.clear();
        require(trail.inUse() == 0 && trail.capacity() == 4 && trail.peak() == 4,
                "Clearing particles discarded the pool or its usage history");
    }

    void replayDash(bool startMidDash)
    {
        Dive dive;
        auto &replay = dive.engine.getReplay();
        if (startMidDash) dive.frame(Right);
        replay.startRecording();
        for (int i = 0; i < 5; ++i) dive.frame(i == 0 ? Right : std::set<SDL_Scancode>{});
        const float x = dive.position().x, y = dive.position().y;
        const auto expected = dive.motion;
        require(expected.dashRemaining > 0 && dive.events.recentEvents().size() == 1,
                "The recording did not include an active dash");
        replay.stop();
        for (int i = 0; i < 30; ++i) dive.frame();
        require(!replay.isRecording() && dive.trail.inUse() == 0, "Setup did not finish the live dash");

        for (int attempt = 0; attempt < 2; ++attempt)
        {
            replay.startPlayback();
            for (int i = 0; i < 5; ++i) dive.frame(Left, .04f);
            require(!replay.isPlaying() && std::fabs(dive.position().x - x) < .001f &&
                    std::fabs(dive.position().y - y) < .001f && dive.motion.dashDirection == expected.dashDirection &&
                    dive.motion.dashRemaining == expected.dashRemaining && dive.motion.dashCooldown == expected.dashCooldown &&
                    dive.events.recentEvents().size() == 1,
                    "Replay changed the recorded dash, position or cooldown");
        }
    }
}

int main()
{
    try
    {
        dashRules();
        pooledTrail();
        replayDash(false);
        replayDash(true);
        std::cout << "PASS: Current Dash controls, cooldown, pause, respawn, pooled trail reuse and replay.\n";
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
