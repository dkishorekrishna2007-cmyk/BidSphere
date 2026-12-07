#include "../database/DatabaseManager.h"
#include "../managers/AuctionManager.h"
#include "../managers/EventBus.h"
#include "../managers/UserManager.h"
#include "../network/AuctionServer.h"

#include <cstdint>
#include <iostream>
#include <string>

int main(int argc, char* argv[])
{
    std::uint16_t port = 8080;
    std::string dbPath = "bidsphere.db";

    if (argc >= 2)
    {
        port = static_cast<std::uint16_t>(std::stoi(argv[1]));
    }
    if (argc >= 3)
    {
        dbPath = argv[2];
    }

    try
    {
        bidsphere::DatabaseManager db(dbPath);
        bidsphere::EventBus eventBus;
        bidsphere::UserManager userManager(&db);
        bidsphere::AuctionManager auctionManager(userManager, eventBus, &db);

        eventBus.subscribe([](const bidsphere::AuctionEvent& ev)
        {
            std::cout << "[EVENT] " << ev.summary << '\n';
        });

        auctionManager.startTimer(250);

        bidsphere::AuctionServer server(userManager, auctionManager, eventBus, port, "127.0.0.1");
        server.start();

        std::cout << "====================================================\n"
                  << " BidSphere Local TCP Auction Server\n"
                  << " Listening on 127.0.0.1:" << server.getBoundPort() << "\n"
                  << " Database: " << dbPath << "\n"
                  << " Security Note: Localhost prototype only (no TLS).\n"
                  << " Press ENTER to stop server gracefully...\n"
                  << "====================================================\n";

        std::string dummy;
        std::getline(std::cin, dummy);

        server.stop();
        auctionManager.stopTimer();
        std::cout << "Server stopped cleanly.\n";
        return 0;
    }
    catch (const std::exception& ex)
    {
        std::cerr << "Server error: " << ex.what() << '\n';
        return 1;
    }
}
