#ifndef AUCTION_H
#define AUCTION_H

#include "AuctionTimer.h"
#include "BidHistory.h"
#include "Money.h"

#include <iostream>
#include <string>

namespace bidsphere
{

class AuctionAuditor;
class AuctionManager;

enum class AuctionStatus
{
    OPEN,
    CLOSED
};

enum class AuctionType
{
    ENGLISH,
    RESERVE
};

/**
 * Abstract base class for BidSphere auctions.
 * Composes AuctionTimer and BidHistory and defines polymorphic bidding/closure rules.
 */
class Auction
{
protected:
    int auctionId_;
    int sellerId_;
    std::string sellerUsername_;
    std::string title_;
    std::string description_;
    Money startingPrice_;
    Money minIncrement_;
    Money currentPrice_;
    AuctionStatus status_;
    int winnerId_;
    std::string winnerUsername_;
    AuctionTimer timer_;
    BidHistory bidHistory_;

    Auction(int auctionId,
            int sellerId,
            std::string sellerUsername,
            std::string title,
            std::string description,
            Money startingPrice,
            Money minIncrement,
            AuctionTimer timer,
            AuctionStatus status = AuctionStatus::OPEN,
            Money currentPrice = Money(0),
            int winnerId = 0,
            std::string winnerUsername = "");

public:
    virtual ~Auction() noexcept;

    int getAuctionId() const noexcept;
    int getSellerId() const noexcept;
    const std::string& getSellerUsername() const noexcept;
    const std::string& getTitle() const noexcept;
    const std::string& getDescription() const noexcept;
    Money getStartingPrice() const noexcept;
    Money getMinIncrement() const noexcept;
    Money getCurrentPrice() const noexcept;
    AuctionStatus getStatus() const noexcept;
    std::string getStatusName() const;
    int getWinnerId() const noexcept;
    const std::string& getWinnerUsername() const noexcept;
    const AuctionTimer& getTimer() const noexcept;
    const BidHistory& getBidHistory() const noexcept;
    bool isOpen() const noexcept;
    bool isExpired(std::time_t now = std::time(nullptr)) const noexcept;

    virtual AuctionType getType() const noexcept = 0;
    virtual std::string getTypeName() const = 0;
    virtual Money getReservePrice() const noexcept = 0;
    virtual bool isReserveMet() const noexcept = 0;
    virtual Money getMinimumNextBid() const = 0;
    virtual void validateBid(const Bid& bid) const = 0;
    virtual bool determineWinner(int& outWinnerId,
                                 std::string& outWinnerUsername,
                                 Money& outFinalPrice) const = 0;

    virtual void placeBid(const Bid& bid);
    void restoreHistoricalBid(const Bid& bid);
    virtual bool close();

    friend std::ostream& operator<<(std::ostream& os, const Auction& auction);
    friend class AuctionAuditor;
    friend class AuctionManager;
};

/**
 * Standard ascending-price English auction: highest bid wins upon closure.
 */
class EnglishAuction : public Auction
{
public:
    EnglishAuction(int auctionId,
                   int sellerId,
                   std::string sellerUsername,
                   std::string title,
                   std::string description,
                   Money startingPrice,
                   Money minIncrement,
                   AuctionTimer timer,
                   AuctionStatus status = AuctionStatus::OPEN,
                   Money currentPrice = Money(0),
                   int winnerId = 0,
                   std::string winnerUsername = "");

    ~EnglishAuction() noexcept override;

    AuctionType getType() const noexcept override;
    std::string getTypeName() const override;
    Money getReservePrice() const noexcept override;
    bool isReserveMet() const noexcept override;
    Money getMinimumNextBid() const override;
    void validateBid(const Bid& bid) const override;
    bool determineWinner(int& outWinnerId,
                         std::string& outWinnerUsername,
                         Money& outFinalPrice) const override;
};

/**
 * Reserve-price auction: highest bid wins only if it meets or exceeds reservePrice_.
 */
class ReserveAuction : public Auction
{
private:
    Money reservePrice_;

public:
    ReserveAuction(int auctionId,
                   int sellerId,
                   std::string sellerUsername,
                   std::string title,
                   std::string description,
                   Money startingPrice,
                   Money reservePrice,
                   Money minIncrement,
                   AuctionTimer timer,
                   AuctionStatus status = AuctionStatus::OPEN,
                   Money currentPrice = Money(0),
                   int winnerId = 0,
                   std::string winnerUsername = "");

    ~ReserveAuction() noexcept override;

    AuctionType getType() const noexcept override;
    std::string getTypeName() const override;
    Money getReservePrice() const noexcept override;
    bool isReserveMet() const noexcept override;
    Money getMinimumNextBid() const override;
    void validateBid(const Bid& bid) const override;
    bool determineWinner(int& outWinnerId,
                         std::string& outWinnerUsername,
                         Money& outFinalPrice) const override;
};

} // namespace bidsphere

#endif
