#ifndef AUCTION_SERVER_H
#define AUCTION_SERVER_H

#include "../managers/AuctionManager.h"
#include "../managers/EventBus.h"
#include "../managers/UserManager.h"
#include "../templates/NonCopyable.h"

#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace bidsphere
{

struct SequencedEvent
{
    std::uint64_t seq{0};
    AuctionEvent event;
};

/**
 * Lightweight multi-client Winsock2 TCP server bound to localhost (127.0.0.1).
 * Uses private NonCopyable inheritance for exclusive socket ownership.
 */
class AuctionServer : private NonCopyable
{
private:
    UserManager& userManager_;
    AuctionManager& auctionManager_;
    EventBus& eventBus_;

    std::string bindHost_;
    std::uint16_t port_;
    std::uintptr_t listenSocket_;
    std::atomic<bool> running_;
    std::thread acceptThread_;

    struct ClientWorker
    {
        std::thread thread;
        std::shared_ptr<std::atomic<bool>> finished;
    };

    mutable std::mutex clientThreadsMutex_;
    std::vector<ClientWorker> clientThreads_;

    mutable std::mutex eventsMutex_;
    std::uint64_t nextEventSeq_{1};
    std::deque<SequencedEvent> recentEvents_;
    int eventSubId_{0};

    void acceptLoop();
    void handleClient(std::uintptr_t clientSocket);
    void reapFinishedClientThreads(bool joinAll = false) noexcept;
    std::string processCommand(const std::string& line, int& sessionUserId);

    static bool sendAll(std::uintptr_t sock, const std::string& data);
    static bool recvLine(std::uintptr_t sock, std::string& outLine, int timeoutMs);

public:
    AuctionServer(UserManager& userManager,
                  AuctionManager& auctionManager,
                  EventBus& eventBus,
                  std::uint16_t port = 8080,
                  std::string bindHost = "127.0.0.1");
    ~AuctionServer() noexcept;

    void start();
    void stop() noexcept;

    bool isRunning() const noexcept;
    std::uint16_t getBoundPort() const noexcept;
};

} // namespace bidsphere

#endif
