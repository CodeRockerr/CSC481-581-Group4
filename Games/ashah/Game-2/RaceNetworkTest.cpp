#include "RaceNetwork.h"
#include "Server.h"

#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace midnight;
using namespace std::chrono_literals;

namespace
{
void require(bool condition, const char *message)
{
    if (!condition)
        throw std::runtime_error(message);
}

struct Driver
{
    EventManager events{[] { return EventTime{0}; }};
    GameObjectManager objects;
    Camera camera;
    Race race{pooledObjects(), events, camera};
    std::unique_ptr<RaceNetwork> network;

    GameObjectManager &pooledObjects()
    {
        objects.usePool(Race::PoolCapacity);
        return objects;
    }

    void connect(const char *mode, const char *first, const char *second, const char *format)
    {
        std::string arguments[]{"midnight_city", mode, first, second, format};
        char *argv[]{arguments[0].data(), arguments[1].data(), arguments[2].data(),
                     arguments[3].data(), arguments[4].data()};
        network = std::make_unique<RaceNetwork>(events, race.car(), 5, argv);
        network->publish(objects);
    }

    void tick()
    {
        network->update(objects, 1.0);
        events.dispatch();
        network->publish(objects);
        objects.flushDestroyed();
    }

    GameObject *replicaOf(Driver &other)
    {
        const auto owner = other.race.car().get<NetworkIdentity>()->ownerId;
        return EventObjects::resolve(objects, {owner, 1});
    }
};

bool waitFor(Driver &left, Driver &right, const std::function<bool()> &condition)
{
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    do
    {
        left.tick();
        right.tick();
        if (condition())
            return true;
        std::this_thread::sleep_for(10ms);
    } while (std::chrono::steady_clock::now() < deadline);
    return false;
}

void testSnapshots(Driver &left, Driver &right)
{
    require(waitFor(left, right, [&] { return left.replicaOf(right) && right.replicaOf(left); }),
            "Two racers did not replicate");
    auto move = left.race.capture();
    move.position = {950, 707};
    move.state.angle = 0;
    left.race.restore(move);
    require(waitFor(left, right, [&]
            {
                const auto *copy = right.replicaOf(left);
                return copy && copy->get<Transform>()->x == move.position.x - Race::CarSize / 2 &&
                       copy->get<Sprite>()->frame == left.race.car().get<Sprite>()->frame &&
                       !copy->has<Collider>();
            }), "Moving remote racer did not update as a non-colliding ghost");
}

void testServer()
{
    Server server(5766);
    server.setEventFilter(acceptCheckpoint);
    std::exception_ptr serverFailure;
    std::thread thread([&]
    {
        try { server.run(); }
        catch (...) { serverFailure = std::current_exception(); }
    });

    try
    {
        Driver left, right;
        left.connect("--client", "127.0.0.1", "5766", "binary");
        right.connect("--client", "127.0.0.1", "5766", "text");
        testSnapshots(left, right);

        int seen = 0;
        right.events.subscribe(Race::CheckpointEvent, [&](const Event &event)
        {
            if (event.origin == EventOrigin::Network && acceptCheckpoint(event, event.source.ownerId))
                ++seen;
        });

        left.race.input(Race::StartAction);
        left.events.dispatch();
        left.race.advance(3);
        const Gate gate = Track::gate(0);
        auto approaching = left.race.capture();
        approaching.position = gate.center - gate.forward * 2;
        approaching.velocity = gate.forward * 210;
        approaching.state.angle = heading(gate.forward);
        left.race.restore(approaching);
        left.race.advance(1.0f / 30.0f);
        require(waitFor(left, right, [&] { return seen == 1; }), "A race checkpoint did not reach the other client");
        require(right.race.state().nextGate == 0, "A rival checkpoint advanced the receiver's race");

        Event invalid;
        invalid.type = Race::CheckpointEvent;
        invalid.source = EventObjects::of(left.race.car());
        invalid.shareable = true;
        invalid.payload = EventFields{{"gate", int64_t{99}}, {"lap", int64_t{1}}};
        left.events.raise(invalid);
        require(waitFor(left, right, [&] { return server.getEventsRejected() == 1; }),
                "The race server did not reject a malformed checkpoint");
        require(seen == 1 && server.getEventsRouted() == 1, "Duplicate or invalid checkpoint was routed");
    }
    catch (...)
    {
        server.stop();
        thread.join();
        if (serverFailure)
            std::rethrow_exception(serverFailure);
        throw;
    }
    server.stop();
    thread.join();
    if (serverFailure)
        std::rethrow_exception(serverFailure);
}

void testPeers()
{
    Driver lower, upper;
    upper.connect("--p2p", "5768", "127.0.0.1:5767", "text");
    lower.connect("--p2p", "5767", "127.0.0.1:5768", "binary");
    testSnapshots(lower, upper);
}
}

int main()
{
    try
    {
        testServer();
        testPeers();
        std::cout << "Midnight City network modes verified\n";
        return 0;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
