#include "BidHistory.h"
#include "../exceptions/BidSphereException.h"
#include "../utils/StreamFormat.h"

#include <iomanip>

namespace bidsphere
{

void BidHistory::addBid(const Bid& bid)
{
    this->chronologicalBids_.push_back(bid);
    this->maxBidHeap_.push(bid);
    this->uniqueBidderIds_.insert(bid.getBidderId());
}

std::optional<Bid> BidHistory::getHighestBid() const
{
    if (this->maxBidHeap_.empty())
    {
        return std::nullopt;
    }
    return this->maxBidHeap_.top();
}

const std::vector<Bid>& BidHistory::getAllBids() const noexcept
{
    return this->chronologicalBids_;
}

std::size_t BidHistory::uniqueBidderCount() const noexcept
{
    return this->uniqueBidderIds_.size();
}

std::size_t BidHistory::size() const noexcept
{
    return this->chronologicalBids_.size();
}

bool BidHistory::empty() const noexcept
{
    return this->chronologicalBids_.empty();
}

void BidHistory::clear() noexcept
{
    this->chronologicalBids_.clear();
    while (!this->maxBidHeap_.empty())
    {
        this->maxBidHeap_.pop();
    }
    this->uniqueBidderIds_.clear();
}

const Bid& BidHistory::operator[](std::size_t index) const
{
    if (index >= this->chronologicalBids_.size())
    {
        throw ValidationException("BidHistory index out of range.");
    }
    return this->chronologicalBids_[index];
}

void BidHistory::formatTable(std::ostream& os) const
{
    FormatGuard guard(os);
    os << headerCell("Bid ID", 8)
       << headerCell("Bidder", 18)
       << std::right << std::setw(12) << "Amount"
       << "  " << std::left << std::setw(20) << "Timestamp" << '\n'
       << ruleLine('-', 62);

    if (this->chronologicalBids_.empty())
    {
        os << "  (No bids placed yet)\n";
        return;
    }

    for (const auto& bid : this->chronologicalBids_)
    {
        os << bid << '\n';
    }
}

} // namespace bidsphere
