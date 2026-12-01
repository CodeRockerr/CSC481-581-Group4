#pragma once

#include "Match.h"
#include "NetEventBridge.h"

namespace cape
{
constexpr uint16_t Port = 5557;
constexpr EventType Command = EventTypes::FirstGame + 141;
constexpr EventType Status = EventTypes::FirstGame + 142;

class Client
{
public:
    Client(EventManager &events, const char *host, uint16_t port, WireFormat format);
    ~Client();

    const Round &round() const { return state; }
    bool isPlayer() const;
    int hero() const;
    int takenHero() const;
    void update(float dt, Control control, int choice = -1);
    void sync(GameObjectManager &objects, const NetReplicator::SpawnFn &decorate);

private:
    void accept(const Event &event);

    EventManager &events;
    NetworkClient client;
    std::unique_ptr<NetEventBridge> bridge;
    NetReplicator replicas;
    EventManager::Subscription subscription;
    Round state;
    std::array<uint32_t, 2> players{}, heroOwners{};
    Control sent;
    uint32_t serial = 0;
    float heartbeat = 0;
};

int64_t integer(const EventFields &fields, const char *key);
double number(const EventFields &fields, const char *key);
uint16_t portFrom(const std::string &text);
}
