#pragma once

#include "Components.h"
#include "GamePlayEvents.h"
#include "Physics.h"

#include <array>

namespace cape
{
constexpr int Width = 1280, Height = 720;
constexpr float LeftEdge = 72, RightEdge = 1208, Roof = 586;
constexpr int FighterWidth = 136, FighterHeight = 136;
constexpr int PoolSize = 128, WinsNeeded = 3;
constexpr int Health = 100, ShieldCharges = 2, HistoryLimit = 8;
constexpr float AimSeconds = 15, ChargeSeconds = 1.25f;
constexpr float ShotGravity = 185, MinAim = -18, MaxAim = 64;
constexpr uint16_t FighterKind = 240, ShotKind = 242, SuperKind = 244;
constexpr uint16_t BarrierKind = 246, DroneKind = 247;
constexpr std::array<int, 2> SuperFrames{10, 4};
constexpr EventType Impact = EventTypes::FirstGame + 140;
constexpr const char *BraceAction = "cape_brace";
constexpr const char *RightBraceAction = "cape_brace_right";
constexpr const char *SuperAction = "cape_super";
constexpr const char *ChargeAction = "cape_charge";
constexpr const char *ChargeStartAction = "cape_charge_start";
constexpr const char *LockAction = "cape_lock";
constexpr const char *AimChordAction = "cape_aim_chord";
constexpr const char *StartAction = "cape_start";
constexpr const char *SelectAction = "cape_select";

enum class Phase { Waiting, Ready, Fighting, Knockout, Finished };
enum class Cause { None, Hit, Ringout };
enum class ShotPhase { Aim, Flight, Result };
enum class HitSpot { None, Head, Body, Legs, Miss, Timeout, Barrier, Drone, Ringout };

struct Control
{
    int axis = 0;
    int aim = 0;
    bool charge = false;
    bool block = false;
    bool super = false;
    bool tap = false;
    bool lock = false;
};

struct Fighter
{
    int hp = Health, wins = 0, facing = 1;
    int shields = ShieldCharges, shots = 0, hits = 0, damageDealt = 0;
    bool grounded = true, superReady = true;
    float aim = 20, attack = 0, recoil = 0;
    float knockback = 0, walk = 0;
};

struct Turn
{
    int hero = 0, index = 0, damage = 0;
    ShotPhase phase = ShotPhase::Aim;
    HitSpot spot = HitSpot::None;
    float time = AimSeconds, charge = 0;
    bool charging = false, super = false, locked = false, guarding = false, guardHit = false;
};

struct ShotReport
{
    int round = 0, turn = 0, hero = 0, damage = 0;
    HitSpot spot = HitSpot::None;
    bool blocked = false, super = false;

    bool operator==(const ShotReport &other) const
    {
        return round == other.round && turn == other.turn && hero == other.hero && damage == other.damage &&
               spot == other.spot && blocked == other.blocked && super == other.super;
    }
};

struct Round
{
    Phase phase = Phase::Ready;
    Cause cause = Cause::None;
    std::array<Fighter, 2> fighters{};
    Turn turn;
    std::vector<ShotReport> history;
    int id = 0, winner = -1, soloHero = 0;
    float time = 0, arenaTime = 0;
};

class Match
{
public:
    struct ShotState
    {
        uint32_t id;
        int owner;
        float x, y, vx, vy, life;
        bool super;
    };

    struct Snapshot
    {
        Round round;
        std::array<std::array<float, 3>, 2> poses;
        std::vector<ShotState> shots;
    };

    Match(GameObjectManager &objects, EventManager &events, Camera &camera, bool networked = false);
    ~Match();

    const Round &round() const { return state; }
    const GameObject &fighter(int index) const { return *fighters[index]; }
    Snapshot capture() const;
    void restore(const Snapshot &snapshot);
    void start();
    void wait();
    void advance(float dt, std::array<Control, 2> controls);
    Control rival(int hero) const;

private:
    struct Shot : Component
    {
        Shot(int shooter, float life, bool super) : shooter(shooter), life(life), super(super) {}
        int shooter;
        float life;
        bool super;
    };

    void reset(Phase phase, bool preserveScore);
    void updatePoses();
    void clearShots();
    void step(float dt, std::array<Control, 2> &controls);
    void stepKnockout(float dt);
    void stepPhysics(float dt);
    void startNextTurn();
    void updateDrone();
    void endShot(HitSpot spot, int damage = 0);
    void recordShot(HitSpot spot, int damage, int hero);
    void fire();
    bool spawnShot(ShotState shot);
    void hit(GameObject &fighter, GameObject &shot);
    void emitImpact(const GameObject &projectile);
    void knockOut(int loser, Cause cause);

    GameObjectManager &objects;
    EventManager &events;
    GameplayEvents gameplay;
    Physics physics{1000};
    Physics shotPhysics{ShotGravity};
    bool networked;
    Round state;
    std::array<GameObject *, 2> fighters{};
    GameObject *barrier = nullptr, *drone = nullptr;
    EventManager::Subscription startInput;
    bool deathPending = false;
};

SDL_FPoint muzzle(const Transform &fighter, int facing);
SDL_FPoint shotVelocity(int hero, int facing, float angle, float charge);
SDL_FPoint shotPosition(SDL_FPoint from, SDL_FPoint velocity, float time);
}
