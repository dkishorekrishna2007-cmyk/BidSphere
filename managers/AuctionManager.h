#ifndef AUCTION_MANAGER_H
#define AUCTION_MANAGER_H

#include "../database/DatabaseManager.h"
#include "../models/Auction.h"
#include "../models/AuctionAuditor.h"
#include "../models/AuctionCatalog.h"
#include "../templates/Repository.h"
#include "EventBus.h"
#include "UserManager.h"

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <iosfwd>

namespace bidsphere
{

/**
 * Thread-safe DTO snapshot of an Auction safe to pass across threads/UI
 * without holding internal locks or dangling pointers.
 */
struct AuctionSummary
{
    int auctionId{0};
    int sellerId{0};
    std::string sellerUsername;
    std::string title;
    std::string description;
    AuctionType type{AuctionType::ENGLISH};
    std::string typeName;
    Money startingPrice;
    Money reservePrice;
    Money minIncrement;
    Money currentPrice;
    Money minimumNextBid;
    AuctionStatus status{AuctionStatus::OPEN};
    std::string statusName;
    int winnerId{0};
    std::string winnerUsername;
    long long remainingSeconds{0};
    std::size_t bidCount{0};
    bool reserveMet{false};
};

/**
 * Core concurrent auction engine managing listings, atomic bid placement,
 * background timer expiration, SQLite persistence, and EventBus notifications.
 */
class AuctionManager
{
private:
    mutable std::mutex mutex_;
    Repository<int, Auction> auctionsRepo_;
    UserManager& userManager_;
    EventBus& eventBus_;
    DatabaseManager* db_;
    AuctionAuditor auditor_;

    int nextAuctionId_;
    int nextBidId_;

    std::atomic<bool> timerRunning_;
    std::condition_variable timerCv_;
    std::mutex timerCvMutex_;
    std::thread timerThread_;

    static AuctionSummary toSummary(const Auction& auction, std::time_t now);
    bool closeAuctionUnlocked(Auction& auction, std::vector<AuctionEvent>& outEvents);

public:
    AuctionManager(UserManager& userManager,
                   EventBus& eventBus,
                   DatabaseManager* db = nullptr);
    ~AuctionManager() noexcept;

    void loadFromDatabase();

    void startTimer(int checkIntervalMs = 250);
    void stopTimer() noexcept;
    bool isTimerRunning() const noexcept;

    int createAuction(int sellerId,
                      AuctionType type,
                      const std::string& title,
                      const std::string& description,
                      Money startingPrice,
                      Money reservePrice,
                      Money minIncrement,
                      long long durationSeconds);

    Bid placeBid(int auctionId, int buyerId, Money amount);
    int closeExpiredAuctions();
    bool closeAuctionById(int auctionId, int requesterId);

    std::vector<AuctionSummary> listAuctions(bool openOnly = false) const;
    AuctionSummary getAuctionSummary(int auctionId) const;
    std::vector<Bid> getBidHistory(int auctionId) const;
    AuctionCatalog buildCatalogSnapshot() const;

    std::string getAuditReport() const;
    std::string auditAuction(int auctionId) const;
};

} // namespace bidsphere

#endif
