#include "RaceNetwork.h"
#include "Server.h"

#include <iostream>

int main(int argc, char **argv)
{
    try
    {
        if (argc > 2)
            throw std::invalid_argument("Usage: midnight_city_server [PORT]");
        const uint16_t port = argc == 2 ? midnight::racePort(argv[1]) : 5556;
        Server server(port);
        server.setEventFilter(midnight::acceptCheckpoint);
        std::cout << "Midnight City server listening on port " << port << std::endl;
        server.run();
    }
    catch (const std::exception &error)
    {
        std::cerr << "Midnight City server: " << error.what() << '\n';
        return 1;
    }
}
