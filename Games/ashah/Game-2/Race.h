#pragma once

#include "Components.h"
#include "EventObjects.h"
#include "GamePlayEvents.h"
#include "MovementPath.h"
#include "Track.h"

#include <array>
#include <vector>

namespace midnight
{
enum class Stage { Ready, Countdown, Running, Finished };
enum class Recovery { Guardrail, Sweeper, ServiceVan, Barricade };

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
    bool reverse = false;
    bool practice = false;
    Recovery recoveryCause = Recovery::Guardrail;
    bool boostPressed = false;
    bool waitingForSpawn = false;
    int lastGate = -1;
};

class Race
{
public:
    static constexpr int CarSize = 64;
    static constexpr int CarFrames = 48;
    static constexpr int CarLayer = 4;
    static constexpr int RemoteCarLayer = 3;
    static constexpr int PoolCapacity = 72;
    static constexpr int MaxMarks = 36;
    static constexpr float QualifyingTime = 55.0f;
    static constexpr const char *BoostAction = "nitro";
    static constexpr const char *ArrowBoostAction = "nitro_arrow";
    static constexpr const char *ReverseAction = "reverse";
    static constexpr EventType CheckpointEvent = EventTypes::FirstGame + 40;
    static constexpr uint16_t RacerKind = NetKind::FirstGameKind + 40;
    static constexpr const char *StartAction = "start_race";
    static constexpr const char *RestartAction = "restart_race";

    struct Snapshot
    {
        RaceState state;
        Point position;
        Point velocity;
        float trafficTime;
        GameplayEvents::TransientState contacts;
    };

    Race(GameObjectManager &objects, EventManager &events, Camera &camera);
    ~Race();

    Race(const Race &) = delete;
    Race &operator=(const Race &) = delete;

    static void bindInput();
    GameObject &car() { return racer; }
    GameObject &sweeper() { return *traffic[0]; }
    GameObject &serviceVan() { return *traffic[1]; }
    GameObject &barricade() { return barrier; }
    const RaceState &state() const { return progress; }
    Point position() const;
    float speed() const;
    Point recoveryPosition() const;
    Snapshot capture() const;
    void restore(const Snapshot &snapshot);
    void advance(float delta, double scale = 1.0);
    void input(const char *action, float value = 1);

private:
    struct Mark
    {
        uint32_t id;
        float time;
    };

    void reset(Stage stage);
    void onInput(const Event &event);
    bool step(float dt, float steering, bool throttle, bool brake);
    void passGate(Point before, Point after);
    void moveTo(Point pos);
    void hitRail(Point normal, float impact);
    void updateMarks(float dt);
    void clearMarks();
    void makeMark(Point pos);
    void updateCarFrame();
    void resetTraffic(float elapsed);

    GameObjectManager &objects;
    EventManager &events;
    GameplayEvents gameplay;
    GameObject &racer;
    GameObject &rail;
    std::array<GameObject *, 2> traffic;
    GameObject &barrier;
    Transform &transform;
    PhysicsBody &body;
    Sprite &carSprite;
    EventManager::Subscription inputSubscription;
    RaceState progress;
    float lastImpact = 0;
    std::vector<Mark> marks;
};
}
