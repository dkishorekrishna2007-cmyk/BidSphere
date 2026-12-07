#include "AuctionAuditor.h"
#include "../utils/TimeUtil.h"
#include "../utils/StreamFormat.h"

#include <ctime>
#include <iomanip>
#include <sstream>

namespace bidsphere
{

AuctionAuditor::AuctionAuditor(std::size_t capacity)
    : buffer_(capacity)
{
}

void AuctionAuditor::recordEvent(const std::string& eventMessage)
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    std::time_t now = std::time(nullptr);
    std::tm tmBuf{};
    safeLocalTime(now, tmBuf);

    std::ostringstream oss;
    oss << "[" << std::put_time(&tmBuf, "%H:%M:%S") << "] " << eventMessage;
    this->buffer_.append(oss.str());
}

std::string AuctionAuditor::inspectUserSecurity(const User& user) const
{
    std::ostringstream oss;
    oss << "User #" << user.userId << " (" << user.username << ") | "
        << "Role=" << user.getRoleName() << " | "
        << "HashPrefix=" << user.passwordHash.substr(0, 14) << "...";
    return oss.str();
}

std::string AuctionAuditor::inspectAuctionInternals(const Auction& auction) const
{
    std::ostringstream oss;
    oss << "Auction #" << auction.auctionId_
        << " Seller=" << auction.sellerUsername_
        << " Status=" << auction.getStatusName()
        << " Bids=" << auction.bidHistory_.size()
        << " Reserve=" << auction.getReservePrice()
        << " ReserveMet=" << (auction.isReserveMet() ? "YES" : "NO");
    return oss.str();
}

std::string AuctionAuditor::inspectBidDetails(const Bid& bid) const
{
    std::ostringstream oss;
    oss << "Bid #" << bid.bidId_
        << " Auction=" << bid.auctionId_
        << " Bidder=" << bid.bidderUsername_ << "(#" << bid.bidderId_ << ")"
        << " Amount=" << bid.amount_;
    return oss.str();
}

std::vector<std::string> AuctionAuditor::getRecentEntries() const
{
    std::lock_guard<std::mutex> lock(this->mutex_);
    std::vector<std::string> entries;
    entries.reserve(this->buffer_.size());
    for (std::size_t i = 0; i < this->buffer_.size(); ++i)
    {
        entries.push_back(this->buffer_[i]);
    }
    return entries;
}

void AuctionAuditor::printAuditReport(std::ostream& os) const
{
    auto entries = this->getRecentEntries();
    FormatGuard guard(os);
    os << ruleLine('=', 70)
       << "BIDSPHERE AUDIT LOG (" << entries.size() << " recent entries)\n"
       << ruleLine('-', 70);
    for (const auto& entry : entries)
    {
        os << entry << '\n';
    }
    os << ruleLine('=', 70);
}

} // namespace bidsphere
