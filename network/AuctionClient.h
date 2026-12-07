#ifndef AUCTION_CLIENT_H
#define AUCTION_CLIENT_H

#include "../managers/AuctionManager.h"
#include "../models/User.h"
#include "../templates/NonCopyable.h"

#include <cstdint>
#include <string>
#include <vector>

namespace bidsphere
{

struct RemoteUserSession
{
    int userId{0};
    std::string username;
    Role role{Role::BUYER};
    Money balance;
};

struct RemoteBidInfo
{
    int bidId{0};
    std::string bidderUsername;
    Money amount;
    std::string timestamp;
};

/**
 * Synchronous Winsock2 TCP client communicating with AuctionServer.
 */
class AuctionClient : private NonCopyable
{
private:
    std::uintptr_t socket_;
    bool connected_;

    std::string sendSingleCommand(const std::string& commandLine);
    std::vector<std::string> sendMultiLineCommand(const std::string& commandLine);

    static bool writeAll(std::uintptr_t sock, const std::string& data);
    static std::string readLine(std::uintptr_t sock);

public:
    AuctionClient();
    ~AuctionClient() noexcept;

    void connectTo(const std::string& host, std::uint16_t port);
    void disconnect() noexcept;
    bool isConnected() const noexcept;

    std::string ping();
    std::pair<int, Role> registerUser(const std::string& username,
                                      const std::string& password,
                                      Role role);
    RemoteUserSession login(const std::string& username, const std::string& password);
    Money depositCredits(Money amount);
    std::vector<AuctionSummary> listAuctions();
    int createAuction(AuctionType type,
                      const std::string& title,
                      const std::string& description,
                      Money startingPrice,
                      Money reservePrice,
                      Money minIncrement,
                      long long durationSeconds);
    std::pair<int, Money> placeBid(int auctionId, Money amount);
    std::vector<RemoteBidInfo> getBidHistory(int auctionId);
};

} // namespace bidsphere

#endif
