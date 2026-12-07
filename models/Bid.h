#ifndef BID_H
#define BID_H

#include "Money.h"

#include <ctime>
#include <iostream>
#include <string>

namespace bidsphere
{

class AuctionAuditor;

/**
 * Immutable domain value representing a single bid placed on an auction.
 */
class Bid
{
private:
    int bidId_;
    int auctionId_;
    int bidderId_;
    std::string bidderUsername_;
    Money amount_;
    std::time_t timestamp_;

public:
    Bid();
    Bid(int bidId,
        int auctionId,
        int bidderId,
        std::string bidderUsername,
        Money amount,
        std::time_t timestamp = std::time(nullptr));

    int getBidId() const noexcept;
    int getAuctionId() const noexcept;
    int getBidderId() const noexcept;
    const std::string& getBidderUsername() const noexcept;
    Money getAmount() const noexcept;
    std::time_t getTimestamp() const noexcept;
    std::string formattedTimestamp() const;

    // Higher amount is greater; on identical amounts, earlier timestamp wins priority
    bool operator<(const Bid& rhs) const noexcept;
    bool operator>(const Bid& rhs) const noexcept;
    bool operator==(const Bid& rhs) const noexcept;
    bool operator!=(const Bid& rhs) const noexcept;

    friend std::ostream& operator<<(std::ostream& os, const Bid& bid);
    friend std::istream& operator>>(std::istream& is, Bid& bid);
    friend class AuctionAuditor;
};

} // namespace bidsphere

#endif
