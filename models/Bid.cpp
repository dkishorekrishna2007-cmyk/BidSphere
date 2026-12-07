#include "Bid.h"
#include "../utils/TimeUtil.h"
#include "../exceptions/BidSphereException.h"
#include "../utils/StreamFormat.h"

#include <iomanip>
#include <sstream>

namespace bidsphere
{

Bid::Bid()
    : bidId_(0),
      auctionId_(0),
      bidderId_(0),
      amount_(0),
      timestamp_(std::time(nullptr))
{
}

Bid::Bid(int bidId,
         int auctionId,
         int bidderId,
         std::string bidderUsername,
         Money amount,
         std::time_t timestamp)
    : bidId_(bidId),
      auctionId_(auctionId),
      bidderId_(bidderId),
      bidderUsername_(std::move(bidderUsername)),
      amount_(amount),
      timestamp_(timestamp)
{
    if (auctionId <= 0 || bidderId <= 0)
    {
        throw ValidationException("Bid must reference valid positive auction and bidder IDs.");
    }
    if (!amount.isPositive())
    {
        throw InvalidBidException("Bid amount must be strictly positive.");
    }
    if (this->bidderUsername_.empty())
    {
        throw ValidationException("Bid bidder username cannot be empty.");
    }
}

int Bid::getBidId() const noexcept
{
    return this->bidId_;
}

int Bid::getAuctionId() const noexcept
{
    return this->auctionId_;
}

int Bid::getBidderId() const noexcept
{
    return this->bidderId_;
}

const std::string& Bid::getBidderUsername() const noexcept
{
    return this->bidderUsername_;
}

Money Bid::getAmount() const noexcept
{
    return this->amount_;
}

std::time_t Bid::getTimestamp() const noexcept
{
    return this->timestamp_;
}

std::string Bid::formattedTimestamp() const
{
    std::tm tmBuf{};
    safeLocalTime(this->timestamp_, tmBuf);
    std::ostringstream oss;
    oss << std::put_time(&tmBuf, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}

bool Bid::operator<(const Bid& rhs) const noexcept
{
    if (this->amount_ != rhs.amount_)
    {
        return this->amount_ < rhs.amount_;
    }
    // Earlier timestamp has higher priority when amounts tie
    return this->timestamp_ > rhs.timestamp_;
}

bool Bid::operator>(const Bid& rhs) const noexcept
{
    return rhs < *this;
}

bool Bid::operator==(const Bid& rhs) const noexcept
{
    return this->bidId_ == rhs.bidId_ &&
           this->auctionId_ == rhs.auctionId_ &&
           this->bidderId_ == rhs.bidderId_ &&
           this->amount_ == rhs.amount_;
}

bool Bid::operator!=(const Bid& rhs) const noexcept
{
    return !(*this == rhs);
}

std::ostream& operator<<(std::ostream& os, const Bid& bid)
{
    FormatGuard guard(os);
    os << std::left << std::setw(8) << bid.bidId_
       << std::setw(18) << bid.bidderUsername_
       << std::right << std::setw(12) << bid.amount_
       << "  " << bid.formattedTimestamp();
    return os;
}

std::istream& operator>>(std::istream& is, Bid& bid)
{
    int bidId = 0;
    int auctionId = 0;
    int bidderId = 0;
    std::string username;
    Money amount;

    if (!(is >> bidId >> auctionId >> bidderId >> username >> amount))
    {
        is.setstate(std::ios::failbit);
        return is;
    }
    try
    {
        bid = Bid(bidId, auctionId, bidderId, username, amount, std::time(nullptr));
    }
    catch (const BidSphereException&)
    {
        is.setstate(std::ios::failbit);
    }
    return is;
}

} // namespace bidsphere
