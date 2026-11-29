#pragma once

#include "Components.h"
#include "EventObjects.h"
#include "GamePlayEvents.h"
#include "Track.h"

#include <array>
#include <vector>

namespace midnight
{
enum class Stage { Ready, Countdown, Running, Finished };

struct RaceState
{
    Stage stage = Stage::Ready;
    float countdown = 3;
    float elapsed = 0;
    float lapStart = 0;
    std::array<float, 3> splits{};
    int laps = 0;
    int nextGate = 0;
    int wrecks = 0;
    float angle = Track::GridHeading;
    float boostTime = 0;
    float cooldown = 0;
    float recoveryTime = 0;
    float markDelay = 0;
    bool throttle = false;
    bool boostPressed = false;
    bool waitingForSpawn = false;
    Point recoveryPosition = Track::Grid;
    float recoveryAngle = Track::GridHeading;
};

class Race
{
public:
    static constexpr int CarSize = 64;
    static constexpr int CarFrames = 48;
    static constexpr int PoolCapacity = 56;
    static constexpr int MaxMarks = 36;
    static constexpr float QualifyingTime = 55.0f;
    static constexpr const char *BoostAction = "nitro";
    static constexpr const char *ThrottleAction = "throttle";
    static constexpr const char *StartAction = "start_race";
    static constexpr const char *RestartAction = "restart_race";

    struct Snapshot
    {
        RaceState state;
        Point position;
        Point velocity;
    };

    Race(GameObjectManager &objects, EventManager &events, Camera &camera);
    ~Race();

    Race(const Race &) = delete;
    Race &operator=(const Race &) = delete;

    GameObject &car() { return racer; }
    const RaceState &state() const { return progress; }
    Point position() const;
    float speed() const;
    Snapshot capture() const;
    void restore(const Snapshot &snapshot);
    void advance(float delta);
    void input(const char *action, float value = 1);

private:
    struct Mark
    {
        uint32_t id;
        float time;
    };

    void reset(Stage stage);
    void onInput(const Event &event);
    void step(float dt, float steering, bool brake, bool reverse);
    void passGate(Point before, Point after);
    void moveTo(Point pos);
    void hitRail(Point normal, float impact);
    void updateMarks(float dt);
    void clearMarks();
    void makeMark(Point pos);
    void updateCarFrame();

    GameObjectManager &objects;
    EventManager &events;
    GameplayEvents gameplay;
    GameObject &racer;
    GameObject &rail;
    GameObject &recovery;
    Transform &transform;
    PhysicsBody &body;
    Sprite &carSprite;
    EventManager::Subscription inputSubscription;
    RaceState progress;
    float lastImpact = 0;
    std::vector<Mark> marks;
};
}
