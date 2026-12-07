#ifndef AUCTION_CATALOG_H
#define AUCTION_CATALOG_H

#include "Auction.h"

#include <cstddef>
#include <iostream>
#include <memory>
#include <vector>

namespace bidsphere
{

/**
 * Provides indexed, sortable, and filterable views over Auction collections.
 */
class AuctionCatalog
{
private:
    std::vector<std::shared_ptr<const Auction>> auctions_;

public:
    AuctionCatalog() = default;
    explicit AuctionCatalog(std::vector<std::shared_ptr<const Auction>> auctions);

    void addAuction(std::shared_ptr<const Auction> auction);
    std::size_t size() const noexcept;
    bool empty() const noexcept;

    const Auction& operator[](std::size_t index) const;

    std::vector<std::shared_ptr<const Auction>> filterOpen() const;
    std::vector<std::shared_ptr<const Auction>> filterBySeller(int sellerId) const;
    void sortByEndingSoon();
    void sortByCurrentPriceDesc();

    void formatTable(std::ostream& os) const;
};

} // namespace bidsphere

#endif
