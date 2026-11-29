#pragma once

#include "NetEventBridge.h"
#include "PeerSession.h"
#include "Race.h"

#include <memory>

namespace midnight
{
uint16_t racePort(const std::string &value);
bool acceptCheckpoint(const Event &event, uint32_t owner);

class RaceNetwork
{
public:
    static constexpr std::size_t MaxRivals = 8;
    RaceNetwork(EventManager &events, GameObject &car, int argc, char **argv);

    const char *mode() const;
    bool online() const { return client || peers; }
    std::size_t update(GameObjectManager &objects, double scale,
                       const NetReplicator::SpawnFn &onSpawn = nullptr);
    void publish(const GameObjectManager &objects);

private:
    std::unique_ptr<NetworkClient> client;
    std::unique_ptr<PeerSession> peers;
    std::unique_ptr<NetEventBridge> bridge;
    NetReplicator rivals;
};
}
