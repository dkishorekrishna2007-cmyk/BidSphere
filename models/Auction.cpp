#include "Auction.h"
#include "../exceptions/BidSphereException.h"
#include "../utils/StreamFormat.h"

#include <iomanip>
#include <sstream>

namespace bidsphere
{

Auction::Auction(int auctionId,
                 int sellerId,
                 std::string sellerUsername,
                 std::string title,
                 std::string description,
                 Money startingPrice,
                 Money minIncrement,
                 AuctionTimer timer,
                 AuctionStatus status,
                 Money currentPrice,
                 int winnerId,
                 std::string winnerUsername)
    : auctionId_(auctionId),
      sellerId_(sellerId),
      sellerUsername_(std::move(sellerUsername)),
      title_(std::move(title)),
      description_(std::move(description)),
      startingPrice_(startingPrice),
      minIncrement_(minIncrement),
      currentPrice_(currentPrice.isPositive() ? currentPrice : startingPrice),
      status_(status),
      winnerId_(winnerId),
      winnerUsername_(std::move(winnerUsername)),
      timer_(timer)
{
    if (auctionId <= 0 || sellerId <= 0)
    {
        throw ValidationException("Auction and seller IDs must be positive.");
    }
    if (this->title_.empty())
    {
        throw ValidationException("Auction title cannot be empty.");
    }
    if (!startingPrice.isPositive() || !minIncrement.isPositive())
    {
        throw ValidationException("Starting price and minimum increment must be positive.");
    }
}

Auction::~Auction() noexcept = default;

int Auction::getAuctionId() const noexcept
{
    return this->auctionId_;
}

int Auction::getSellerId() const noexcept
{
    return this->sellerId_;
}

const std::string& Auction::getSellerUsername() const noexcept
{
    return this->sellerUsername_;
}

const std::string& Auction::getTitle() const noexcept
{
    return this->title_;
}

const std::string& Auction::getDescription() const noexcept
{
    return this->description_;
}

Money Auction::getStartingPrice() const noexcept
{
    return this->startingPrice_;
}

Money Auction::getMinIncrement() const noexcept
{
    return this->minIncrement_;
}

Money Auction::getCurrentPrice() const noexcept
{
    return this->currentPrice_;
}

AuctionStatus Auction::getStatus() const noexcept
{
    return this->status_;
}

std::string Auction::getStatusName() const
{
    return this->status_ == AuctionStatus::OPEN ? "OPEN" : "CLOSED";
}

int Auction::getWinnerId() const noexcept
{
    return this->winnerId_;
}

const std::string& Auction::getWinnerUsername() const noexcept
{
    return this->winnerUsername_;
}

const AuctionTimer& Auction::getTimer() const noexcept
{
    return this->timer_;
}

const BidHistory& Auction::getBidHistory() const noexcept
{
    return this->bidHistory_;
}

bool Auction::isOpen() const noexcept
{
    return this->status_ == AuctionStatus::OPEN;
}

bool Auction::isExpired(std::time_t now) const noexcept
{
    return this->timer_.isExpired(now);
}

void Auction::placeBid(const Bid& bid)
{
    if (this->status_ != AuctionStatus::OPEN)
    {
        throw AuctionException("Cannot place bid: auction is already closed.");
    }
    if (this->timer_.isExpired(bid.getTimestamp()))
    {
        throw AuctionException("Cannot place bid: auction timer has expired.");
    }
    if (bid.getAuctionId() != this->auctionId_)
    {
        throw InvalidBidException("Bid auction ID does not match target auction.");
    }
    if (bid.getBidderId() == this->sellerId_)
    {
        throw InvalidBidException("Seller cannot bid on their own auction.");
    }

    this->validateBid(bid);
    this->bidHistory_.addBid(bid);
    this->currentPrice_ = bid.getAmount();
}

void Auction::restoreHistoricalBid(const Bid& bid)
{
    this->bidHistory_.addBid(bid);
    if (bid.getAmount() > this->currentPrice_)
    {
        this->currentPrice_ = bid.getAmount();
    }
}

bool Auction::close()
{
    if (this->status_ == AuctionStatus::CLOSED)
    {
        return this->winnerId_ > 0;
    }

    this->status_ = AuctionStatus::CLOSED;
    int winId = 0;
    std::string winUser;
    Money finalPrice(0);
    if (this->determineWinner(winId, winUser, finalPrice))
    {
        this->winnerId_ = winId;
        this->winnerUsername_ = std::move(winUser);
        this->currentPrice_ = finalPrice;
        return true;
    }

    this->winnerId_ = 0;
    this->winnerUsername_.clear();
    return false;
}

std::ostream& operator<<(std::ostream& os, const Auction& auction)
{
    FormatGuard guard(os);
    os << std::left << std::setw(6) << auction.auctionId_
       << std::setw(24) << auction.title_.substr(0, 23)
       << std::setw(10) << auction.getTypeName()
       << std::right << std::setw(11) << auction.currentPrice_
       << "  " << std::left << std::setw(8) << auction.getStatusName()
       << std::setw(10) << (auction.isOpen() ? auction.timer_.formattedRemaining() : "-")
       << std::setw(14) << (auction.winnerUsername_.empty() ? "-" : auction.winnerUsername_);
    return os;
}

// ------------------------------------------------------------
// EnglishAuction
// ------------------------------------------------------------

EnglishAuction::EnglishAuction(int auctionId,
                               int sellerId,
                               std::string sellerUsername,
                               std::string title,
                               std::string description,
                               Money startingPrice,
                               Money minIncrement,
                               AuctionTimer timer,
                               AuctionStatus status,
                               Money currentPrice,
                               int winnerId,
                               std::string winnerUsername)
    : Auction(auctionId,
              sellerId,
              std::move(sellerUsername),
              std::move(title),
              std::move(description),
              startingPrice,
              minIncrement,
              timer,
              status,
              currentPrice,
              winnerId,
              std::move(winnerUsername))
{
}

EnglishAuction::~EnglishAuction() noexcept = default;

AuctionType EnglishAuction::getType() const noexcept
{
    return AuctionType::ENGLISH;
}

std::string EnglishAuction::getTypeName() const
{
    return "ENGLISH";
}

Money EnglishAuction::getReservePrice() const noexcept
{
    return Money(0);
}

bool EnglishAuction::isReserveMet() const noexcept
{
    return !this->bidHistory_.empty();
}

Money EnglishAuction::getMinimumNextBid() const
{
    if (this->bidHistory_.empty())
    {
        return this->startingPrice_;
    }
    return this->currentPrice_ + this->minIncrement_;
}

void EnglishAuction::validateBid(const Bid& bid) const
{
    Money minRequired = this->getMinimumNextBid();
    if (bid.getAmount() < minRequired)
    {
        std::ostringstream oss;
        oss << "Bid " << bid.getAmount()
            << " is below minimum required bid " << minRequired << ".";
        throw InvalidBidException(oss.str());
    }
}

bool EnglishAuction::determineWinner(int& outWinnerId,
                                     std::string& outWinnerUsername,
                                     Money& outFinalPrice) const
{
    auto highest = this->bidHistory_.getHighestBid();
    if (!highest.has_value())
    {
        return false;
    }
    outWinnerId = highest->getBidderId();
    outWinnerUsername = highest->getBidderUsername();
    outFinalPrice = highest->getAmount();
    return true;
}

// ------------------------------------------------------------
// ReserveAuction
// ------------------------------------------------------------

ReserveAuction::ReserveAuction(int auctionId,
                               int sellerId,
                               std::string sellerUsername,
                               std::string title,
                               std::string description,
                               Money startingPrice,
                               Money reservePrice,
                               Money minIncrement,
                               AuctionTimer timer,
                               AuctionStatus status,
                               Money currentPrice,
                               int winnerId,
                               std::string winnerUsername)
    : Auction(auctionId,
              sellerId,
              std::move(sellerUsername),
              std::move(title),
              std::move(description),
              startingPrice,
              minIncrement,
              timer,
              status,
              currentPrice,
              winnerId,
              std::move(winnerUsername)),
      reservePrice_(reservePrice)
{
    if (reservePrice < startingPrice)
    {
        throw ValidationException("Reserve price cannot be less than starting price.");
    }
}

ReserveAuction::~ReserveAuction() noexcept = default;

AuctionType ReserveAuction::getType() const noexcept
{
    return AuctionType::RESERVE;
}

std::string ReserveAuction::getTypeName() const
{
    return "RESERVE";
}

Money ReserveAuction::getReservePrice() const noexcept
{
    return this->reservePrice_;
}

bool ReserveAuction::isReserveMet() const noexcept
{
    auto highest = this->bidHistory_.getHighestBid();
    return highest.has_value() && highest->getAmount() >= this->reservePrice_;
}

Money ReserveAuction::getMinimumNextBid() const
{
    if (this->bidHistory_.empty())
    {
        return this->startingPrice_;
    }
    return this->currentPrice_ + this->minIncrement_;
}

void ReserveAuction::validateBid(const Bid& bid) const
{
    Money minRequired = this->getMinimumNextBid();
    if (bid.getAmount() < minRequired)
    {
        std::ostringstream oss;
        oss << "Bid " << bid.getAmount()
            << " is below minimum required bid " << minRequired << ".";
        throw InvalidBidException(oss.str());
    }
}

bool ReserveAuction::determineWinner(int& outWinnerId,
                                     std::string& outWinnerUsername,
                                     Money& outFinalPrice) const
{
    auto highest = this->bidHistory_.getHighestBid();
    if (!highest.has_value() || highest->getAmount() < this->reservePrice_)
    {
        return false;
    }
    outWinnerId = highest->getBidderId();
    outWinnerUsername = highest->getBidderUsername();
    outFinalPrice = highest->getAmount();
    return true;
}

} // namespace bidsphere
