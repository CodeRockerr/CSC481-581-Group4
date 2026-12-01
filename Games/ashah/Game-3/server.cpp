#include "Host.h"

#include <iostream>
#include <stdexcept>

int main(int argc, char **argv)
{
    try
    {
        if (argc > 2)
            throw std::invalid_argument("Usage: cape_clash_server [PORT]");
        Server server(argc == 2 ? cape::portFrom(argv[1]) : cape::Port);
        cape::Host host(server);
        server.run();
    }
    catch (const std::exception &error)
    {
        std::cerr << "Cape Clash server: " << error.what() << '\n';
        return 1;
    }
}
