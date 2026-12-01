#include "Host.h"

#include <algorithm>
#include <sstream>

namespace cape
{
namespace
{
GameObjectManager &pooled(Server &server)
{
    server.getObjects().usePool(PoolSize);
    return server.getObjects();
}
}

Host::Host(Server &server)
    : server(server), match(pooled(server), events, camera, true)
{
    server.setEventFilter([this](const Event &event, uint32_t owner)
    {
        enqueue(event, owner);
        return false;
    });
    server.setSceneUpdate([this](GameObjectManager &, float dt, double time) { tick(dt, time); });
    events.subscribe(Impact, [this](const Event &event) { this->server.broadcastEvent(event); });
}

Host::~Host() { server.stop(); }

bool Host::enqueue(const Event &event, uint32_t owner)
{
    const auto *data = std::get_if<EventFields>(&event.payload);
    if (event.type != Command || event.source.ownerId != owner || event.source.netId != 1 || !data)
        return false;

    const auto axis = integer(*data, "axis");
    const auto round = integer(*data, "round");
    const auto serial = integer(*data, "action");
    const auto choice = integer(*data, "choice");
    const auto aim = integer(*data, "aim");
    const auto turn = integer(*data, "turn");
    if (axis < -1 || axis > 1 || aim < -1 || aim > 1 || round < 0 || turn < 0 ||
        serial <= 0 || choice < -1 || choice > 1)
        return false;
    Request request{owner, round, serial, turn, {static_cast<int>(axis), static_cast<int>(aim),
                    integer(*data, "charge") == 1, integer(*data, "block") == 1,
                    integer(*data, "super") == 1, false, integer(*data, "lock") == 1},
                    static_cast<int>(choice)};
    std::lock_guard<std::mutex> lock(mutex);
    if (incoming.size() == 128)
        return false;
    incoming.push_back(request);
    return true;
}

void Host::tick(float dt, double time)
{
    const int oldRound = match.round().id;
    const auto oldPhase = match.round().phase;
    const auto oldTurn = match.round().turn;
    std::array<int, 2> hp{match.round().fighters[0].hp, match.round().fighters[1].hp};
    bool rosterChanged = false;
    for (auto &seat : seats)
        if (seat.owner && time - seat.lastSeen > 1.4)
        {
            seat = {};
            rosterChanged = true;
        }

    if (rosterChanged)
    {
        match.wait();
        for (auto &seat : seats)
        {
            seat.hero = -1;
            seat.control = {};
        }
    }

    const auto phase = match.round().phase;
    const bool choosing = phase == Phase::Waiting || phase == Phase::Finished;
    bool selectionChanged = false;
    std::deque<Request> requests;
    {
        std::lock_guard<std::mutex> lock(mutex);
        requests.swap(incoming);
    }
    for (const auto &request : requests)
    {
        auto seat = std::find_if(seats.begin(), seats.end(), [&](const Seat &s) { return s.owner == request.owner; });
        if (seat == seats.end())
        {
            seat = std::find_if(seats.begin(), seats.end(), [](const Seat &s) { return s.owner == 0; });
            if (seat == seats.end())
                continue;
            seat->owner = request.owner;
            rosterChanged = true;
        }
        if (request.serial <= seat->serial)
            continue;
        seat->serial = request.serial;
        seat->lastSeen = time;
        if (request.round != match.round().id)
            continue;
        if (choosing)
        {
            const bool taken = std::any_of(seats.begin(), seats.end(), [&](const Seat &s)
                                            { return s.hero == request.choice; });
            if (request.choice >= 0 && seat->hero < 0 && !taken)
            {
                seat->hero = request.choice;
                selectionChanged = true;
            }
        }
        else if (phase == Phase::Fighting && request.turn == match.round().turn.index)
        {
            const auto previous = seat->control;
            seat->control = request.control;
            seat->control.block |= previous.block;
            seat->control.super |= previous.super;
            seat->control.lock |= previous.lock;
            seat->control.tap = previous.tap || (previous.charge && !seat->control.charge);
        }
    }

    if (choosing && seats[0].hero >= 0 && seats[1].hero >= 0)
        match.start();

    std::array<Control, 2> controls{};
    if (match.round().id == oldRound)
        for (const auto &seat : seats)
            if (seat.hero >= 0)
                controls[seat.hero] = seat.control;

    events.dispatch();
    match.advance(dt, controls);
    events.dispatch();
    for (auto &seat : seats)
    {
        if (match.round().phase == Phase::Finished && oldPhase != Phase::Finished)
            seat.hero = -1;
        if (match.round().id != oldRound || match.round().phase != Phase::Fighting ||
            match.round().turn.index != oldTurn.index)
            seat.control = {};
        else
            seat.control.block = seat.control.super = seat.control.tap = seat.control.lock = false;
    }
    const auto &turn = match.round().turn;
    if (rosterChanged || selectionChanged || time >= nextStatus || oldRound != match.round().id ||
        oldPhase != match.round().phase || turn.index != oldTurn.index || turn.phase != oldTurn.phase ||
        turn.guarding != oldTurn.guarding || turn.charging != oldTurn.charging || turn.locked != oldTurn.locked ||
        hp[0] != match.round().fighters[0].hp ||
        hp[1] != match.round().fighters[1].hp)
    {
        nextStatus = time + (match.round().phase == Phase::Fighting ? .08 : .22);
        status();
    }
}

void Host::status()
{
    const auto &r = match.round();
    const auto &a = r.fighters[0], &b = r.fighters[1];
    const auto &turn = r.turn;
    std::ostringstream history;
    for (const auto &entry : r.history)
        history << entry.round << ' ' << entry.turn << ' ' << entry.hero << ' ' << entry.damage << ' '
                << static_cast<int>(entry.spot) << ' ' << entry.blocked << ' ' << entry.super << ' ';
    std::array<uint32_t, 2> owners{};
    for (const auto &seat : seats)
        if (seat.hero >= 0)
            owners[seat.hero] = seat.owner;
    Event event;
    event.type = Status;
    event.payload = EventFields{{"phase", int64_t{static_cast<int>(r.phase)}},
        {"cause", int64_t{static_cast<int>(r.cause)}}, {"round", int64_t{r.id}},
        {"winner", int64_t{r.winner}}, {"player0", int64_t{seats[0].owner}}, {"player1", int64_t{seats[1].owner}},
        {"owner0", int64_t{owners[0]}}, {"owner1", int64_t{owners[1]}},
        {"hp0", int64_t{a.hp}}, {"hp1", int64_t{b.hp}}, {"wins0", int64_t{a.wins}}, {"wins1", int64_t{b.wins}},
        {"shields0", int64_t{a.shields}}, {"shields1", int64_t{b.shields}},
        {"shots0", int64_t{a.shots}}, {"shots1", int64_t{b.shots}},
        {"hits0", int64_t{a.hits}}, {"hits1", int64_t{b.hits}},
        {"dealt0", int64_t{a.damageDealt}}, {"dealt1", int64_t{b.damageDealt}}, {"history", history.str()},
        {"aim0", double{a.aim}}, {"aim1", double{b.aim}},
        {"facing0", int64_t{a.facing}}, {"facing1", int64_t{b.facing}},
        {"super0", int64_t{a.superReady}}, {"super1", int64_t{b.superReady}},
        {"turn", int64_t{turn.index}}, {"shooter", int64_t{turn.hero}},
        {"shot", int64_t{static_cast<int>(turn.phase)}}, {"spot", int64_t{static_cast<int>(turn.spot)}},
        {"damage", int64_t{turn.damage}}, {"turn_time", double{turn.time}}, {"power", double{turn.charge}},
        {"charging", int64_t{turn.charging}}, {"super", int64_t{turn.super}},
        {"locked", int64_t{turn.locked}}, {"guarding", int64_t{turn.guarding}}, {"guard_hit", int64_t{turn.guardHit}}};
    server.broadcastEvent(std::move(event));
}
}
