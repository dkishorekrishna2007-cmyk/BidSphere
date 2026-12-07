#ifndef AUCTION_AUDITOR_H
#define AUCTION_AUDITOR_H

#include "Auction.h"
#include "AuditBuffer.h"
#include "User.h"

#include <iostream>
#include <mutex>
#include <string>
#include <vector>

namespace bidsphere
{

/**
 * Privileged friend auditor inspecting protected/private User, Bid, and Auction state
 * and recording diagnostic entries into a Rule-of-Five AuditBuffer.
 */
class AuctionAuditor
{
private:
    mutable std::mutex mutex_;
    AuditBuffer buffer_;

public:
    explicit AuctionAuditor(std::size_t capacity = 128);

    void recordEvent(const std::string& eventMessage);
    std::string inspectUserSecurity(const User& user) const;
    std::string inspectAuctionInternals(const Auction& auction) const;
    std::string inspectBidDetails(const Bid& bid) const;

    std::vector<std::string> getRecentEntries() const;
    void printAuditReport(std::ostream& os) const;
};

} // namespace bidsphere

#endif
