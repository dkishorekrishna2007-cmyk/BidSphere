#include "../database/DatabaseManager.h"
#include "../exceptions/BidSphereException.h"
#include "../managers/AuctionManager.h"
#include "../managers/EventBus.h"
#include "../managers/UserManager.h"
#include "../models/AuctionCatalog.h"
#ifdef _WIN32
#include "../network/AuctionClient.h"
#endif
#include "../utils/StreamFormat.h"

#include <iomanip>
#include <iostream>
#include <limits>
#include <string>

namespace
{

void printAuctionSummaryTable(const std::vector<bidsphere::AuctionSummary>& list)
{
    using namespace bidsphere;
    FormatGuard guard(std::cout);
    std::cout << headerCell("ID", 6)
              << headerCell("Title", 22)
              << headerCell("Type", 10)
              << std::right << std::setw(11) << "Current"
              << std::setw(11) << "MinNext"
              << "  " << std::left << std::setw(8) << "Status"
              << std::setw(9) << "Left"
              << std::setw(14) << "Winner" << '\n'
              << tableDivider;

    if (list.empty())
    {
        std::cout << "  (No auctions found)\n";
        return;
    }

    for (const auto& a : list)
    {
        std::cout << std::left << std::setw(6) << a.auctionId
                  << std::setw(22) << a.title.substr(0, 21)
                  << std::setw(10) << a.typeName
                  << std::right << std::setw(11) << a.currentPrice
                  << std::setw(11) << a.minimumNextBid
                  << "  " << std::left << std::setw(8) << a.statusName
                  << std::setw(9) << (a.status == AuctionStatus::OPEN
                                          ? (std::to_string(a.remainingSeconds) + "s")
                                          : "-")
                  << std::setw(14) << (a.winnerUsername.empty() ? "-" : a.winnerUsername)
                  << '\n';
    }
}

void runLocalMode()
{
    using namespace bidsphere;
    DatabaseManager db("bidsphere.db");
    EventBus eventBus;
    UserManager userManager(&db);
    AuctionManager auctionManager(userManager, eventBus, &db);
    auctionManager.startTimer(250);

    std::shared_ptr<User> currentUser;
    bool running = true;

    while (running)
    {
        try
        {
            std::cout << '\n' << ruleLine('=', 60);
            if (!currentUser)
            {
                std::cout << "BidSphere CLI (Local Mode) - Not Logged In\n"
                          << "1. Register\n"
                          << "2. Login\n"
                          << "3. List Auctions\n"
                          << "0. Exit\n"
                          << "Choice: ";
                int ch = readIntValidated(std::cin, 0, 3, "menu choice");
                if (ch == 0)
                {
                    running = false;
                }
                else if (ch == 1)
                {
                    std::cout << "Username: ";
                    std::string uname = readNonEmptyLine(std::cin, "username");
                    std::cout << "Password: ";
                    std::string pwd = readNonEmptyLine(std::cin, "password");
                    std::cout << "Role (1=Buyer, 2=Seller): ";
                    int r = readIntValidated(std::cin, 1, 2, "role");
                    auto created = userManager.registerUserStrict(
                        uname, pwd, r == 2 ? Role::SELLER : Role::BUYER);
                    std::cout << "Registered: " << *created << '\n';
                }
                else if (ch == 2)
                {
                    std::cout << "Username: ";
                    std::string uname = readNonEmptyLine(std::cin, "username");
                    std::cout << "Password: ";
                    std::string pwd = readNonEmptyLine(std::cin, "password");
                    currentUser = userManager.authenticate(uname, pwd);
                    currentUser->displayDashboard(std::cout);
                }
                else if (ch == 3)
                {
                    printAuctionSummaryTable(auctionManager.listAuctions(false));
                }
            }
            else
            {
                currentUser = userManager.getUserSharedById(currentUser->getUserId());
                currentUser->displayDashboard(std::cout);
                std::cout << "1. List All Auctions\n"
                          << "2. View Bid History\n"
                          << "3. Place Bid (Buyer)\n"
                          << "4. Deposit +$100 Credits (Buyer)\n"
                          << "5. Create Auction (Seller)\n"
                          << "6. Audit Report\n"
                          << "7. Logout\n"
                          << "0. Exit\n"
                          << "Choice: ";
                int ch = readIntValidated(std::cin, 0, 7, "menu choice");
                if (ch == 0)
                {
                    running = false;
                }
                else if (ch == 1)
                {
                    printAuctionSummaryTable(auctionManager.listAuctions(false));
                }
                else if (ch == 2)
                {
                    std::cout << "Auction ID: ";
                    int id = readIntValidated(std::cin, 1, 1000000, "auction ID");
                    auto bids = auctionManager.getBidHistory(id);
                    BidHistory bh;
                    for (const auto& b : bids) bh.addBid(b);
                    bh.formatTable(std::cout);
                }
                else if (ch == 3)
                {
                    std::cout << "Auction ID: ";
                    int id = readIntValidated(std::cin, 1, 1000000, "auction ID");
                    std::cout << "Bid Amount (e.g. 50.00): ";
                    std::string amtStr = readNonEmptyLine(std::cin, "bid amount");
                    Bid b = auctionManager.placeBid(
                        id, currentUser->getUserId(), Money::fromString(amtStr));
                    std::cout << "Bid accepted: " << b << '\n';
                }
                else if (ch == 4)
                {
                    userManager.depositBuyerCredits(currentUser->getUserId(), Money(10000));
                    std::cout << "Deposited $100.00 simulated credits.\n";
                }
                else if (ch == 5)
                {
                    std::cout << "Title: ";
                    std::string title = readNonEmptyLine(std::cin, "title");
                    std::cout << "Description: ";
                    std::string desc = readNonEmptyLine(std::cin, "description");
                    std::cout << "Type (1=English, 2=Reserve): ";
                    int t = readIntValidated(std::cin, 1, 2, "auction type");
                    std::cout << "Starting price (e.g. 25.00): ";
                    Money start = Money::fromString(readNonEmptyLine(std::cin, "starting price"));
                    Money reserve(0);
                    if (t == 2)
                    {
                        std::cout << "Reserve price (e.g. 50.00): ";
                        reserve = Money::fromString(readNonEmptyLine(std::cin, "reserve price"));
                    }
                    std::cout << "Minimum increment (e.g. 5.00): ";
                    Money inc = Money::fromString(readNonEmptyLine(std::cin, "min increment"));
                    std::cout << "Duration seconds: ";
                    int dur = readIntValidated(std::cin, 5, 86400, "duration");
                    int id = auctionManager.createAuction(
                        currentUser->getUserId(),
                        t == 2 ? AuctionType::RESERVE : AuctionType::ENGLISH,
                        title, desc, start, reserve, inc, dur);
                    std::cout << "Created Auction #" << id << '\n';
                }
                else if (ch == 6)
                {
                    std::cout << auctionManager.getAuditReport();
                }
                else if (ch == 7)
                {
                    currentUser.reset();
                }
            }
        }
        catch (const BidSphereException& ex)
        {
            std::cout << "[ERROR - " << ex.category() << "] " << ex.what() << '\n';
            if (std::cin.eof())
            {
                running = false;
            }
        }
    }

    auctionManager.stopTimer();
}

#ifdef _WIN32
void runTcpClientMode(const std::string& host, std::uint16_t port)
{
    using namespace bidsphere;
    AuctionClient client;
    client.connectTo(host, port);
    std::cout << "Connected to BidSphere TCP server at " << host << ":" << port
              << " (" << client.ping() << ")\n";

    bool loggedIn = false;
    RemoteUserSession session;
    bool running = true;

    while (running)
    {
        try
        {
            std::cout << '\n' << ruleLine('-', 50)
                      << (loggedIn
                              ? ("Connected as " + session.username + " [" +
                                 (session.role == Role::SELLER ? "SELLER" : "BUYER") + "]\n")
                              : "Connected (Not Logged In)\n")
                      << "1. Register\n2. Login\n3. List Auctions\n"
                      << "4. Create Auction (Seller)\n5. Place Bid (Buyer)\n"
                      << "6. Bid History\n0. Disconnect & Exit\nChoice: ";
            int ch = readIntValidated(std::cin, 0, 6, "menu choice");
            if (ch == 0)
            {
                running = false;
            }
            else if (ch == 1)
            {
                std::cout << "Username: ";
                std::string u = readNonEmptyLine(std::cin, "username");
                std::cout << "Password: ";
                std::string p = readNonEmptyLine(std::cin, "password");
                std::cout << "Role (1=Buyer, 2=Seller): ";
                int r = readIntValidated(std::cin, 1, 2, "role");
                auto res = client.registerUser(u, p, r == 2 ? Role::SELLER : Role::BUYER);
                std::cout << "Registered user #" << res.first << '\n';
            }
            else if (ch == 2)
            {
                std::cout << "Username: ";
                std::string u = readNonEmptyLine(std::cin, "username");
                std::cout << "Password: ";
                std::string p = readNonEmptyLine(std::cin, "password");
                session = client.login(u, p);
                loggedIn = true;
                std::cout << "Logged in! Simulated balance: " << session.balance << '\n';
            }
            else if (ch == 3)
            {
                printAuctionSummaryTable(client.listAuctions());
            }
            else if (ch == 4)
            {
                std::cout << "Title: ";
                std::string t = readNonEmptyLine(std::cin, "title");
                std::cout << "Description: ";
                std::string d = readNonEmptyLine(std::cin, "description");
                std::cout << "Type (1=English, 2=Reserve): ";
                int tp = readIntValidated(std::cin, 1, 2, "type");
                std::cout << "Start ($): ";
                Money s = Money::fromString(readNonEmptyLine(std::cin, "start"));
                Money rv(0);
                if (tp == 2)
                {
                    std::cout << "Reserve ($): ";
                    rv = Money::fromString(readNonEmptyLine(std::cin, "reserve"));
                }
                std::cout << "Increment ($): ";
                Money inc = Money::fromString(readNonEmptyLine(std::cin, "increment"));
                std::cout << "Duration (sec): ";
                int dur = readIntValidated(std::cin, 5, 86400, "duration");
                int id = client.createAuction(
                    tp == 2 ? AuctionType::RESERVE : AuctionType::ENGLISH,
                    t, d, s, rv, inc, dur);
                std::cout << "Created Auction #" << id << '\n';
            }
            else if (ch == 5)
            {
                std::cout << "Auction ID: ";
                int id = readIntValidated(std::cin, 1, 1000000, "auction ID");
                std::cout << "Amount ($): ";
                Money amt = Money::fromString(readNonEmptyLine(std::cin, "amount"));
                auto res = client.placeBid(id, amt);
                std::cout << "Accepted Bid #" << res.first << " (" << res.second << ")\n";
            }
            else if (ch == 6)
            {
                std::cout << "Auction ID: ";
                int id = readIntValidated(std::cin, 1, 1000000, "auction ID");
                auto hist = client.getBidHistory(id);
                for (const auto& b : hist)
                {
                    std::cout << "  #" << b.bidId << " | " << b.bidderUsername
                              << " | " << b.amount << " | " << b.timestamp << '\n';
                }
            }
        }
        catch (const BidSphereException& ex)
        {
            std::cout << "[ERROR] " << ex.what() << '\n';
            if (std::cin.eof())
            {
                running = false;
            }
        }
    }
}

}
#endif // _WIN32

} // namespace

int main(int argc, char* argv[])
{
    try
    {
#ifdef _WIN32
        if (argc >= 2 && std::string(argv[1]) == "--connect")
        {
            std::string host = (argc >= 3) ? argv[2] : "127.0.0.1";
            std::uint16_t port = (argc >= 4)
                                     ? static_cast<std::uint16_t>(std::stoi(argv[3]))
                                     : 8080;
            runTcpClientMode(host, port);
        }
        else
        {
            runLocalMode();
        }
#else
        (void)argc;
        (void)argv;
        runLocalMode();
#endif
        return 0;
    }
    catch (const std::exception& ex)
    {
        std::cerr << "Fatal error: " << ex.what() << '\n';
        return 1;
    }
}
