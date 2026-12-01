#pragma once

#include "Online.h"
#include "Server.h"

#include <deque>
#include <mutex>

namespace cape
{
class Host
{
public:
    explicit Host(Server &server);
    ~Host();

private:
    struct Request
    {
        uint32_t owner;
        int64_t round, serial, turn;
        Control control;
        int choice;
    };

    struct Seat
    {
        uint32_t owner = 0;
        double lastSeen = 0;
        int64_t serial = 0;
        Control control;
        int hero = -1;
    };

    bool enqueue(const Event &event, uint32_t owner);
    void tick(float dt, double time);
    void status();

    Server &server;
    Camera camera;
    EventManager events{[] { return EventTime{0}; }};
    Match match;
    std::array<Seat, 2> seats{};
    std::mutex mutex;
    std::deque<Request> incoming;
    double nextStatus = 0;
};
}
