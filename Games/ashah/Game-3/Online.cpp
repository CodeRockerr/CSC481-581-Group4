#include "Online.h"

#include <stdexcept>

#include <algorithm>
#include <sstream>

namespace cape
{
int64_t integer(const EventFields &fields, const char *key)
{
    const auto it = fields.find(key);
    const auto *value = it == fields.end() ? nullptr : std::get_if<int64_t>(&it->second);
    return value ? *value : -1;
}

double number(const EventFields &fields, const char *key)
{
    const auto it = fields.find(key);
    const auto *value = it == fields.end() ? nullptr : std::get_if<double>(&it->second);
    return value ? *value : 0;
}

uint16_t portFrom(const std::string &text)
{
    std::size_t used = 0;
    const int port = std::stoi(text, &used);
    if (used != text.size() || port < 1 || port > 65535)
        throw std::invalid_argument("Port must be between 1 and 65535");
    return static_cast<uint16_t>(port);
}

Client::Client(EventManager &events, const char *host, uint16_t port, WireFormat format)
    : events(events), client(host, port, format)
{
    if (!client.connect())
        throw std::runtime_error("Could not connect to Cape Clash server");
    bridge = std::make_unique<NetEventBridge>(events, client);
    subscription = events.subscribe(Status, [this](const Event &event) { accept(event); });
    state.phase = Phase::Waiting;
}

Client::~Client() { events.unsubscribe(subscription); }

bool Client::isPlayer() const
{
    const auto id = client.getClientId();
    return players[0] == id || players[1] == id;
}

int Client::hero() const
{
    const auto id = client.getClientId();
    return heroOwners[0] == id ? 0 : heroOwners[1] == id ? 1 : -1;
}

int Client::takenHero() const
{
    const auto id = client.getClientId();
    if (heroOwners[0] && heroOwners[0] != id)
        return 0;
    if (heroOwners[1] && heroOwners[1] != id)
        return 1;
    return -1;
}

void Client::accept(const Event &event)
{
    const auto *data = std::get_if<EventFields>(&event.payload);
    if (event.origin != EventOrigin::Network || event.id.ownerId != 0 || !data)
        return;
    state.phase = static_cast<Phase>(integer(*data, "phase"));
    state.cause = static_cast<Cause>(integer(*data, "cause"));
    const auto round = static_cast<int>(integer(*data, "round"));
    const auto turnIndex = static_cast<int>(integer(*data, "turn"));
    if (state.id != round || state.turn.index != turnIndex)
        heartbeat = 0;
    state.id = round;
    auto &turn = state.turn;
    turn.index = turnIndex;
    turn.hero = static_cast<int>(integer(*data, "shooter"));
    turn.phase = static_cast<ShotPhase>(integer(*data, "shot"));
    turn.spot = static_cast<HitSpot>(integer(*data, "spot"));
    turn.damage = static_cast<int>(integer(*data, "damage"));
    turn.time = static_cast<float>(number(*data, "turn_time"));
    turn.charge = static_cast<float>(number(*data, "power"));
    turn.charging = integer(*data, "charging") == 1;
    turn.super = integer(*data, "super") == 1;
    turn.locked = integer(*data, "locked") == 1;
    turn.guarding = integer(*data, "guarding") == 1;
    turn.guardHit = integer(*data, "guard_hit") == 1;
    state.winner = static_cast<int>(integer(*data, "winner"));
    state.history.clear();
    const auto list = data->find("history");
    const auto *entries = list == data->end() ? nullptr : std::get_if<std::string>(&list->second);
    if (entries)
    {
        std::istringstream rows(*entries);
        ShotReport entry;
        int spot = 0;
        while (state.history.size() < HistoryLimit &&
               rows >> entry.round >> entry.turn >> entry.hero >> entry.damage >> spot >> entry.blocked >> entry.super)
        {
            if (entry.hero >= 0 && entry.hero < 2 && spot > 0 && spot <= static_cast<int>(HitSpot::Ringout))
            {
                entry.spot = static_cast<HitSpot>(spot);
                state.history.push_back(entry);
            }
        }
    }
    for (int i = 0; i < 2; ++i)
    {
        players[i] = static_cast<uint32_t>(integer(*data, i ? "player1" : "player0"));
        heroOwners[i] = static_cast<uint32_t>(integer(*data, i ? "owner1" : "owner0"));
        auto &f = state.fighters[i];
        f.hp = static_cast<int>(integer(*data, i ? "hp1" : "hp0"));
        f.wins = static_cast<int>(integer(*data, i ? "wins1" : "wins0"));
        f.shields = static_cast<int>(integer(*data, i ? "shields1" : "shields0"));
        f.shots = static_cast<int>(integer(*data, i ? "shots1" : "shots0"));
        f.hits = static_cast<int>(integer(*data, i ? "hits1" : "hits0"));
        f.damageDealt = static_cast<int>(integer(*data, i ? "dealt1" : "dealt0"));
        f.aim = static_cast<float>(number(*data, i ? "aim1" : "aim0"));
        f.facing = integer(*data, i ? "facing1" : "facing0") == -1 ? -1 : 1;
        f.superReady = integer(*data, i ? "super1" : "super0") == 1;
    }
}

void Client::update(float dt, Control control, int choice)
{
    bridge->pump();
    heartbeat -= dt;
    if (state.phase == Phase::Fighting && state.turn.phase == ShotPhase::Aim)
    {
        state.turn.time = std::max(0.0f, state.turn.time - dt);
        if (state.turn.charging)
            state.turn.charge = std::min(1.0f, state.turn.charge + dt / ChargeSeconds);
    }

    if (heartbeat > 0 && control.axis == sent.axis && control.charge == sent.charge &&
        control.aim == sent.aim && !control.block && !control.super && !control.lock && choice < 0)
        return;
    heartbeat = .24f;
    sent = control;
    Event event;
    event.type = Command;
    event.source = {client.getClientId(), 1};
    event.shareable = true;
    event.payload = EventFields{{"round", int64_t{state.id}}, {"action", int64_t{++serial}},
                                {"turn", int64_t{state.turn.index}}, {"axis", int64_t{control.axis}},
                                {"aim", int64_t{control.aim}}, {"charge", int64_t{control.charge}},
                                {"block", int64_t{control.block}}, {"super", int64_t{control.super}},
                                {"lock", int64_t{control.lock}}, {"choice", int64_t{choice}}};
    events.raise(std::move(event));
}

void Client::sync(GameObjectManager &objects, const NetReplicator::SpawnFn &decorate)
{
    auto states = client.getReplicator().remoteStates();
    states.erase(std::remove_if(states.begin(), states.end(), [](const ObjectState &s)
    {
        return s.owner != 0 || s.kind < FighterKind || s.kind > DroneKind;
    }), states.end());
    replicas.replaceAll(states);
    replicas.sync(objects, decorate, [](GameObject &object) { object.active = false; });
}
}
