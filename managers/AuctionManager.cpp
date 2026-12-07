#include "AuctionManager.h"
#include "../exceptions/BidSphereException.h"
#include "../templates/Algorithms.h"

#include <chrono>
#include <limits>
#include <sstream>

namespace bidsphere
{

AuctionManager::AuctionManager(UserManager& userManager,
                               EventBus& eventBus,
                               DatabaseManager* db)
    : userManager_(userManager),
      eventBus_(eventBus),
      db_(db),
      auditor_(256),
      nextAuctionId_(1),
      nextBidId_(1),
      timerRunning_(false)
{
    if (this->db_ != nullptr)
    {
        this->loadFromDatabase();
    }
}

AuctionManager::~AuctionManager() noexcept
{
    this->stopTimer();
}

void AuctionManager::loadFromDatabase()
{
    if (this->db_ == nullptr)
    {
        return;
    }

    auto usernamesById = this->userManager_.getUsernamesByIdMap();

    std::lock_guard<std::mutex> lock(this->mutex_);
    auto loaded = this->db_->loadAllAuctions(usernamesById);
    this->auctionsRepo_.clear();
    for (const auto& auction : loaded)
    {
        this->auctionsRepo_.add(auction->getAuctionId(), auction);
    }
    this->nextAuctionId_ = this->db_->getMaxAuctionId() + 1;
    this->nextBidId_ = this->db_->getMaxBidId() + 1;
}

void AuctionManager::startTimer(int checkIntervalMs)
{
    bool expected = false;
    if (!this->timerRunning_.compare_exchange_strong(expected, true))
    {
        return;
    }

    if (checkIntervalMs < 50)
    {
        checkIntervalMs = 50;
    }

    this->timerThread_ = std::thread(
        [this, checkIntervalMs]()
        {
            std::unique_lock<std::mutex> cvLock(this->timerCvMutex_);
            while (this->timerRunning_.load())
            {
                this->timerCv_.wait_for(
                    cvLock,
                    std::chrono::milliseconds(checkIntervalMs),
                    [this]() { return !this->timerRunning_.load(); });

                if (!this->timerRunning_.load())
                {
                    break;
                }

                cvLock.unlock();
                try
                {
                    this->closeExpiredAuctions();
                }
                catch (...)
                {
                    // Keep timer thread alive even if an individual closure logs an error
                }
                cvLock.lock();
            }
        });
}

void AuctionManager::stopTimer() noexcept
{
    if (this->timerRunning_.exchange(false))
    {
        this->timerCv_.notify_all();
        if (this->timerThread_.joinable())
        {
            this->timerThread_.join();
        }
    }
}

bool AuctionManager::isTimerRunning() const noexcept
{
    return this->timerRunning_.load();
}

AuctionSummary AuctionManager::toSummary(const Auction& auction, std::time_t now)
{
    AuctionSummary s;
    s.auctionId = auction.getAuctionId();
    s.sellerId = auction.getSellerId();
    s.sellerUsername = auction.getSellerUsername();
    s.title = auction.getTitle();
    s.description = auction.getDescription();
    s.type = auction.getType();
    s.typeName = auction.getTypeName();
    s.startingPrice = auction.getStartingPrice();
    s.reservePrice = auction.getReservePrice();
    s.minIncrement = auction.getMinIncrement();
    s.currentPrice = auction.getCurrentPrice();
    s.minimumNextBid = auction.getMinimumNextBid();
    s.status = auction.getStatus();
    s.statusName = auction.getStatusName();
    s.winnerId = auction.getWinnerId();
    s.winnerUsername = auction.getWinnerUsername();
    s.remainingSeconds = auction.isOpen() ? auction.getTimer().remainingSeconds(now) : 0;
    s.bidCount = auction.getBidHistory().size();
    s.reserveMet = auction.isReserveMet();
    return s;
}

int AuctionManager::createAuction(int sellerId,
                                  AuctionType type,
                                  const std::string& title,
                                  const std::string& description,
                                  Money startingPrice,
                                  Money reservePrice,
                                  Money minIncrement,
                                  long long durationSeconds)
{
    auto user = this->userManager_.getUserSharedById(sellerId);
    auto seller = std::dynamic_pointer_cast<Seller>(user);
    if (!seller || !seller->canCreateAuction())
    {
        throw AuthException("Only registered sellers can create auctions.");
    }

    validateGreaterThan(durationSeconds, 0LL, "Auction duration");
    if (title.find('|') != std::string::npos || description.find('|') != std::string::npos)
    {
        throw ValidationException("Auction title and description cannot contain '|'.");
    }

    AuctionEvent createdEvent{};
    int newId = 0;

    {
        std::lock_guard<std::mutex> lock(this->mutex_);
        std::lock_guard<std::recursive_mutex> sellerStateLock(seller->stateMutex_);

        if (seller->listingsCreatedCount_ == std::numeric_limits<int>::max())
        {
            throw ValidationException("Seller listing counter has reached its maximum value.");
        }
        const int newListingCount = seller->listingsCreatedCount_ + 1;
        newId = this->nextAuctionId_;
        AuctionTimer timer = AuctionTimer::fromDurationSeconds(durationSeconds);

        std::shared_ptr<Auction> auction;
        if (type == AuctionType::ENGLISH)
        {
            auction = std::make_shared<EnglishAuction>(
                newId, seller->getUserId(), seller->getUsername(), title,
                description, startingPrice, minIncrement, timer);
        }
        else if (type == AuctionType::RESERVE)
        {
            auction = std::make_shared<ReserveAuction>(
                newId, seller->getUserId(), seller->getUsername(), title,
                description, startingPrice, reservePrice, minIncrement, timer);
        }
        else
        {
            throw ValidationException("Unsupported auction type.");
        }

        // Allocate and stage the in-memory object before committing SQLite. If the
        // database transaction fails, remove the staged entry without exposing it
        // to readers (AuctionManager::mutex_ is still held).
        this->auctionsRepo_.add(newId, auction);
        try
        {
            if (this->db_ != nullptr)
            {
                this->db_->insertAuctionAndUpdateSeller(*auction, *seller, newListingCount);
            }
            seller->listingsCreatedCount_ = newListingCount;
        }
        catch (...)
        {
            this->auctionsRepo_.remove(newId);
            throw;
        }

        ++this->nextAuctionId_;

        std::ostringstream msg;
        msg << "Auction #" << newId << " '" << title << "' (" << auction->getTypeName()
            << ") created by " << seller->getUsername() << " starting at " << startingPrice;
        this->auditor_.recordEvent(msg.str());
        createdEvent = AuctionEvent{EventType::AUCTION_CREATED, newId, msg.str()};
    }

    this->eventBus_.publish(createdEvent);
    return newId;
}

bool AuctionManager::closeAuctionUnlocked(Auction& auction,
                                          std::vector<AuctionEvent>& outEvents)
{
    if (!auction.isOpen())
    {
        return false;
    }

    const auto previousHighest = auction.getBidHistory().getHighestBid();
    int proposedWinnerId = 0;
    std::string proposedWinnerName;
    Money proposedFinalPrice = auction.getCurrentPrice();
    const bool hasWinner = auction.determineWinner(
        proposedWinnerId, proposedWinnerName, proposedFinalPrice);

    std::shared_ptr<Buyer> refundBuyer;
    std::shared_ptr<Seller> sellerObj;
    if (hasWinner)
    {
        sellerObj = std::dynamic_pointer_cast<Seller>(
            this->userManager_.getUserSharedById(auction.getSellerId()));
        if (!sellerObj)
        {
            throw PersistenceException("Auction seller is missing; refusing to settle the auction.");
        }
    }
    else if (previousHighest.has_value())
    {
        refundBuyer = std::dynamic_pointer_cast<Buyer>(
            this->userManager_.getUserSharedById(previousHighest->getBidderId()));
        if (!refundBuyer)
        {
            throw PersistenceException("Highest bidder is missing; refusing to close the auction without refund.");
        }
    }

    // Only one user is modified during settlement. Hold that user's common state
    // lock until the transaction commits or all in-memory changes are rolled back.
    std::unique_lock<std::recursive_mutex> userStateLock;
    if (sellerObj)
    {
        userStateLock = std::unique_lock<std::recursive_mutex>(sellerObj->stateMutex_);
    }
    else if (refundBuyer)
    {
        userStateLock = std::unique_lock<std::recursive_mutex>(refundBuyer->stateMutex_);
    }

    const AuctionStatus oldStatus = auction.status_;
    const int oldWinnerId = auction.winnerId_;
    std::string oldWinnerUsername = auction.winnerUsername_;
    const Money oldCurrentPrice = auction.currentPrice_;

    const Money oldSellerSales = sellerObj ? sellerObj->totalSettledSales_ : Money(0);
    const Money oldBuyerBalance = refundBuyer ? refundBuyer->simulatedBalance_ : Money(0);

    try
    {
        // Calculate all potentially-overflowing values before mutating anything.
        const Money newSellerSales = sellerObj
                                         ? oldSellerSales + proposedFinalPrice
                                         : oldSellerSales;
        const Money newBuyerBalance = refundBuyer && previousHighest.has_value()
                                          ? oldBuyerBalance + previousHighest->getAmount()
                                          : oldBuyerBalance;

        const bool closedWithWinner = auction.close();
        if (closedWithWinner != hasWinner ||
            (hasWinner && auction.getWinnerId() != proposedWinnerId))
        {
            throw AuctionException("Auction winner changed while preparing settlement.");
        }

        if (sellerObj)
        {
            sellerObj->totalSettledSales_ = newSellerSales;
        }
        if (refundBuyer)
        {
            refundBuyer->simulatedBalance_ = newBuyerBalance;
        }

        if (this->db_ != nullptr)
        {
            this->db_->updateAuctionClosure(auction, refundBuyer.get(), sellerObj.get());
        }
    }
    catch (...)
    {
        // Restore the exact pre-closure state. DatabaseManager's transaction has
        // already rolled back before its exception reaches this block.
        auction.status_ = oldStatus;
        auction.winnerId_ = oldWinnerId;
        auction.winnerUsername_ = std::move(oldWinnerUsername);
        auction.currentPrice_ = oldCurrentPrice;
        if (sellerObj)
        {
            sellerObj->totalSettledSales_ = oldSellerSales;
        }
        if (refundBuyer)
        {
            refundBuyer->simulatedBalance_ = oldBuyerBalance;
        }
        throw;
    }

    std::ostringstream msg;
    msg << "Auction #" << auction.getAuctionId() << " ('" << auction.getTitle() << "') closed. ";
    if (hasWinner)
    {
        msg << "Winner: " << auction.getWinnerUsername()
            << " at " << auction.getCurrentPrice();
    }
    else
    {
        msg << "No winner (no bids or reserve unmet).";
    }
    this->auditor_.recordEvent(msg.str());
    outEvents.push_back(AuctionEvent{EventType::AUCTION_CLOSED, auction.getAuctionId(), msg.str()});
    return true;
}

Bid AuctionManager::placeBid(int auctionId, int buyerId, Money amount)
{
    auto user = this->userManager_.getUserSharedById(buyerId);
    auto buyer = std::dynamic_pointer_cast<Buyer>(user);
    if (!buyer || !buyer->canBid())
    {
        throw AuthException("Only registered buyers can place bids.");
    }

    std::vector<AuctionEvent> eventsToPublish;
    Bid committedBid;

    {
        std::unique_lock<std::mutex> lock(this->mutex_);
        auto auction = this->auctionsRepo_.findByKey(auctionId);
        if (!auction)
        {
            throw AuctionException("Auction #" + std::to_string(auctionId) + " not found.");
        }

        const std::time_t now = std::time(nullptr);
        if (auction->isOpen() && auction->isExpired(now))
        {
            this->closeAuctionUnlocked(*auction, eventsToPublish);
            lock.unlock();
            for (const auto& ev : eventsToPublish)
            {
                this->eventBus_.publish(ev);
            }
            throw AuctionException("Auction #" + std::to_string(auctionId) + " is closed.");
        }
        if (!auction->isOpen())
        {
            throw AuctionException("Auction #" + std::to_string(auctionId) + " is closed.");
        }

        const int bidId = this->nextBidId_;
        Bid candidate(bidId, auctionId, buyer->getUserId(), buyer->getUsername(), amount, now);
        if (candidate.getBidderId() == auction->getSellerId())
        {
            throw InvalidBidException("Seller cannot bid on their own auction.");
        }
        auction->validateBid(candidate);

        const auto previousHighest = auction->getBidHistory().getHighestBid();
        std::shared_ptr<Buyer> previousLeader;
        if (previousHighest.has_value())
        {
            previousLeader = std::dynamic_pointer_cast<Buyer>(
                this->userManager_.getUserSharedById(previousHighest->getBidderId()));
            if (!previousLeader)
            {
                throw PersistenceException("Previous highest bidder is missing from the user repository.");
            }
        }

        // Prepare the new bid history before touching persistent or user state. The
        // move assignment after a successful database transaction is non-allocating
        // for the standard allocators used by these containers.
        BidHistory stagedHistory = auction->bidHistory_;
        stagedHistory.addBid(candidate);

        auto commitBidWithUserLocks = [&]()
        {
            const Money oldBuyerBalance = buyer->simulatedBalance_;
            const Money oldLeaderBalance =
                (previousLeader && previousLeader.get() != buyer.get())
                    ? previousLeader->simulatedBalance_
                    : Money(0);
            const int oldBidCount = buyer->bidsPlacedCount_;
            if (oldBidCount == std::numeric_limits<int>::max())
            {
                throw ValidationException("Buyer bid counter has reached its maximum value.");
            }

            Money availableBalance = oldBuyerBalance;
            if (previousHighest.has_value() && previousLeader.get() == buyer.get())
            {
                availableBalance += previousHighest->getAmount();
            }
            if (availableBalance < amount)
            {
                std::ostringstream oss;
                oss << "Insufficient simulated buyer balance (" << availableBalance
                    << " available) for bid " << amount << ".";
                throw InvalidBidException(oss.str());
            }

            const Money newBuyerBalance = availableBalance - amount;
            const Money newLeaderBalance =
                (previousHighest.has_value() && previousLeader.get() != buyer.get())
                    ? oldLeaderBalance + previousHighest->getAmount()
                    : oldLeaderBalance;

            buyer->simulatedBalance_ = newBuyerBalance;
            buyer->bidsPlacedCount_ = oldBidCount + 1;
            if (previousLeader && previousLeader.get() != buyer.get())
            {
                previousLeader->simulatedBalance_ = newLeaderBalance;
            }

            try
            {
                if (this->db_ != nullptr)
                {
                    this->db_->recordBidAndUpdateAuction(
                        candidate,
                        candidate.getAmount(),
                        buyer.get(),
                        previousLeader.get());
                }
            }
            catch (...)
            {
                buyer->simulatedBalance_ = oldBuyerBalance;
                buyer->bidsPlacedCount_ = oldBidCount;
                if (previousLeader && previousLeader.get() != buyer.get())
                {
                    previousLeader->simulatedBalance_ = oldLeaderBalance;
                }
                throw;
            }

            auction->bidHistory_ = std::move(stagedHistory);
            auction->currentPrice_ = candidate.getAmount();
            ++this->nextBidId_;
            committedBid = candidate;
        };

        if (previousLeader && previousLeader.get() != buyer.get())
        {
            std::unique_lock<std::recursive_mutex> buyerLock(buyer->stateMutex_, std::defer_lock);
            std::unique_lock<std::recursive_mutex> leaderLock(previousLeader->stateMutex_, std::defer_lock);
            std::lock(buyerLock, leaderLock);
            commitBidWithUserLocks();
        }
        else
        {
            std::lock_guard<std::recursive_mutex> buyerLock(buyer->stateMutex_);
            commitBidWithUserLocks();
        }

        std::ostringstream msg;
        msg << "Bid #" << bidId << " of " << amount << " placed by "
            << buyer->getUsername() << " on Auction #" << auctionId;
        this->auditor_.recordEvent(msg.str());
        eventsToPublish.push_back(AuctionEvent{EventType::BID_PLACED, auctionId, msg.str()});
    }

    for (const auto& ev : eventsToPublish)
    {
        this->eventBus_.publish(ev);
    }
    return committedBid;
}

int AuctionManager::closeExpiredAuctions()
{
    std::vector<AuctionEvent> events;
    int closedCount = 0;
    std::time_t now = std::time(nullptr);

    {
        std::lock_guard<std::mutex> lock(this->mutex_);
        auto allAuctions = this->auctionsRepo_.getAll();
        for (const auto& auction : allAuctions)
        {
            if (auction->isOpen() && auction->isExpired(now))
            {
                if (this->closeAuctionUnlocked(*auction, events))
                {
                    ++closedCount;
                }
            }
        }
    }

    for (const auto& ev : events)
    {
        this->eventBus_.publish(ev);
    }
    return closedCount;
}

bool AuctionManager::closeAuctionById(int auctionId, int requesterId)
{
    std::vector<AuctionEvent> events;
    bool closed = false;

    {
        std::lock_guard<std::mutex> lock(this->mutex_);
        auto auction = this->auctionsRepo_.findByKey(auctionId);
        if (!auction)
        {
            throw AuctionException("Auction #" + std::to_string(auctionId) + " not found.");
        }
        if (auction->getSellerId() != requesterId)
        {
            throw AuthException("Only the auction's seller can manually close it.");
        }
        closed = this->closeAuctionUnlocked(*auction, events);
    }

    for (const auto& ev : events)
    {
        this->eventBus_.publish(ev);
    }
    return closed;
}

std::vector<AuctionSummary> AuctionManager::listAuctions(bool openOnly) const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    std::time_t now = std::time(nullptr);
    auto all = this->auctionsRepo_.getAll();

    std::vector<AuctionSummary> result;
    result.reserve(all.size());
    for (const auto& auction : all)
    {
        if (openOnly && !auction->isOpen())
        {
            continue;
        }
        result.push_back(toSummary(*auction, now));
    }

    sortItems(result,
              [](const AuctionSummary& a, const AuctionSummary& b)
              {
                  return a.auctionId < b.auctionId;
              });
    return result;
}

AuctionSummary AuctionManager::getAuctionSummary(int auctionId) const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    auto auction = this->auctionsRepo_.findByKey(auctionId);
    if (!auction)
    {
        throw AuctionException("Auction #" + std::to_string(auctionId) + " not found.");
    }
    return toSummary(*auction, std::time(nullptr));
}

std::vector<Bid> AuctionManager::getBidHistory(int auctionId) const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    auto auction = this->auctionsRepo_.findByKey(auctionId);
    if (!auction)
    {
        throw AuctionException("Auction #" + std::to_string(auctionId) + " not found.");
    }
    return auction->getBidHistory().getAllBids();
}

AuctionCatalog AuctionManager::buildCatalogSnapshot() const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    AuctionCatalog catalog;
    for (const auto& auction : this->auctionsRepo_.getAll())
    {
        catalog.addAuction(auction);
    }
    return catalog;
}

std::string AuctionManager::getAuditReport() const
{
    std::ostringstream report;
    this->auditor_.printAuditReport(report);
    return report.str();
}

std::string AuctionManager::auditAuction(int auctionId) const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    auto auction = this->auctionsRepo_.findByKey(auctionId);
    if (!auction)
    {
        throw AuctionException("Auction #" + std::to_string(auctionId) + " not found.");
    }
    return this->auditor_.inspectAuctionInternals(*auction);
}

} // namespace bidsphere
