#ifndef BID_HISTORY_H
#define BID_HISTORY_H

#include "Bid.h"

#include <cstddef>
#include <iostream>
#include <optional>
#include <queue>
#include <set>
#include <vector>

namespace bidsphere
{

/**
 * Tracks all bids for an auction chronologically and maintains
 * a priority_queue max-heap for fast highest-bid lookup.
 */
class BidHistory
{
private:
    std::vector<Bid> chronologicalBids_;
    std::priority_queue<Bid> maxBidHeap_;
    std::set<int> uniqueBidderIds_;

public:
    BidHistory() = default;

    void addBid(const Bid& bid);
    std::optional<Bid> getHighestBid() const;
    const std::vector<Bid>& getAllBids() const noexcept;
    std::size_t uniqueBidderCount() const noexcept;
    std::size_t size() const noexcept;
    bool empty() const noexcept;
    void clear() noexcept;

    const Bid& operator[](std::size_t index) const;
    void formatTable(std::ostream& os) const;
};

} // namespace bidsphere

#endif
