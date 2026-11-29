#include "RaceNetwork.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace midnight
{
namespace
{
constexpr uint16_t DefaultPort = 5556;

WireFormat raceFormat(const char *name)
{
    WireFormat format;
    if (!NetProtocol::parseFormat(name, format))
        throw std::invalid_argument("Expected binary or text encoding");
    return format;
}

bool fieldInRange(const EventFields &fields, const char *key, int64_t limit)
{
    const auto field = fields.find(key);
    if (field == fields.end())
        return false;
    const auto *value = std::get_if<int64_t>(&field->second);
    return value && *value >= 1 && *value <= limit;
}
}

uint16_t racePort(const std::string &value)
{
    std::size_t end = 0;
    const int port = std::stoi(value, &end);
    if (port < 1 || port > 65535 || end != value.size())
        throw std::invalid_argument("Port must be between 1 and 65535");
    return static_cast<uint16_t>(port);
}

bool acceptCheckpoint(const Event &event, uint32_t owner)
{
    const auto *fields = std::get_if<EventFields>(&event.payload);
    return event.type == Race::CheckpointEvent && owner != 0 && event.source.ownerId == owner &&
           event.source.netId == 1 && EventObjects::isNone(event.target) && fields &&
           fieldInRange(*fields, "gate", Track::GateCount) && fieldInRange(*fields, "lap", 3);
}

RaceNetwork::RaceNetwork(EventManager &events, GameObject &car, int argc, char **argv)
{
    if (argc == 1)
        return;

    const std::string option = argv[1];
    if (option == "--client" && argc >= 3 && argc <= 5)
    {
        const auto port = argc >= 4 ? racePort(argv[3]) : DefaultPort;
        const auto format = argc == 5 ? raceFormat(argv[4]) : WireFormat::Binary;
        client = std::make_unique<NetworkClient>(argv[2], port, format);
        if (!client->connect())
            throw std::runtime_error("Could not connect to the Midnight City server");
        car.add<NetworkIdentity>(client->getClientId(), Race::RacerKind, 1);
        bridge = std::make_unique<NetEventBridge>(events, *client);
    }
    else if (option == "--p2p" && (argc == 4 || argc == 5))
    {
        const std::string endpoint = argv[3];
        const auto colon = endpoint.rfind(':');
        if (colon == std::string::npos || colon == 0)
            throw std::invalid_argument("Expected peer HOST:PORT");
        const auto bind = racePort(argv[2]);
        const auto remote = racePort(endpoint.substr(colon + 1));
        const auto format = argc == 5 ? raceFormat(argv[4]) : WireFormat::Binary;
        peers = std::make_unique<PeerSession>(bind, format);
        peers->connectTo(endpoint.substr(0, colon), remote);
        car.add<NetworkIdentity>(peers->getOwnerId(), Race::RacerKind, 1);
    }
    else
    {
        throw std::invalid_argument("Usage: midnight_city [--client HOST [PORT [binary|text]] | --p2p PORT HOST:PORT [binary|text]]");
    }

    rivals.setLocalOwner(car.get<NetworkIdentity>()->ownerId);
}

const char *RaceNetwork::mode() const
{
    return client ? "SERVER" : peers ? "PEER" : "";
}

std::size_t RaceNetwork::update(GameObjectManager &objects, double scale,
                                const NetReplicator::SpawnFn &onSpawn)
{
    if (!online())
        return 0;
    if (bridge)
    {
        client->setSendIntervalMs(static_cast<int>(std::lround(1000.0 / (60.0 * scale))));
        bridge->pump();
    }

    auto states = (client ? client->getReplicator() : peers->getReplicator()).remoteStates();
    states.erase(std::remove_if(states.begin(), states.end(), [](const ObjectState &state)
                               {
                                   return state.kind != Race::RacerKind || !std::isfinite(state.x) ||
                                          !std::isfinite(state.y) || state.x < 0 || state.y < 0 ||
                                          state.x > Track::Width || state.y > Track::Height;
                               }), states.end());
    std::sort(states.begin(), states.end(), [](const ObjectState &a, const ObjectState &b)
              { return netKey(a.owner, a.netId) < netKey(b.owner, b.netId); });
    if (states.size() > MaxRivals)
        states.resize(MaxRivals);
    for (auto &state : states)
    {
        state.width = state.height = Race::CarSize;
        state.frame %= Race::CarFrames;
    }
    rivals.replaceAll(states);
    return rivals.sync(objects, onSpawn, [](GameObject &object) { object.active = false; });
}

void RaceNetwork::publish(const GameObjectManager &objects)
{
    if (client)
        client->publish(objects);
    if (peers)
        peers->publish(objects);
}
}
