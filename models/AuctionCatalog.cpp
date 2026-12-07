#include "AuctionCatalog.h"
#include "../exceptions/BidSphereException.h"
#include "../templates/Algorithms.h"
#include "../utils/StreamFormat.h"

#include <iomanip>

namespace bidsphere
{

AuctionCatalog::AuctionCatalog(std::vector<std::shared_ptr<const Auction>> auctions)
    : auctions_(std::move(auctions))
{
}

void AuctionCatalog::addAuction(std::shared_ptr<const Auction> auction)
{
    if (!auction)
    {
        throw ValidationException("Cannot add null auction to AuctionCatalog.");
    }
    this->auctions_.push_back(std::move(auction));
}

std::size_t AuctionCatalog::size() const noexcept
{
    return this->auctions_.size();
}

bool AuctionCatalog::empty() const noexcept
{
    return this->auctions_.empty();
}

const Auction& AuctionCatalog::operator[](std::size_t index) const
{
    if (index >= this->auctions_.size())
    {
        throw ValidationException("AuctionCatalog index out of range.");
    }
    return *this->auctions_[index];
}

std::vector<std::shared_ptr<const Auction>> AuctionCatalog::filterOpen() const
{
    return filterItems(this->auctions_,
                       [](const std::shared_ptr<const Auction>& a)
                       {
                           return a && a->isOpen();
                       });
}

std::vector<std::shared_ptr<const Auction>> AuctionCatalog::filterBySeller(int sellerId) const
{
    return filterItems(this->auctions_,
                       [sellerId](const std::shared_ptr<const Auction>& a)
                       {
                           return a && a->getSellerId() == sellerId;
                       });
}

void AuctionCatalog::sortByEndingSoon()
{
    sortItems(this->auctions_,
              [](const std::shared_ptr<const Auction>& a,
                 const std::shared_ptr<const Auction>& b)
              {
                  return a->getTimer().getEndTime() < b->getTimer().getEndTime();
              });
}

void AuctionCatalog::sortByCurrentPriceDesc()
{
    sortItems(this->auctions_,
              [](const std::shared_ptr<const Auction>& a,
                 const std::shared_ptr<const Auction>& b)
              {
                  return a->getCurrentPrice() > b->getCurrentPrice();
              });
}

void AuctionCatalog::formatTable(std::ostream& os) const
{
    FormatGuard guard(os);
    os << headerCell("ID", 6)
       << headerCell("Title", 24)
       << headerCell("Type", 10)
       << std::right << std::setw(11) << "Current"
       << "  " << std::left << std::setw(8) << "Status"
       << std::setw(10) << "TimeLeft"
       << std::setw(14) << "Winner" << '\n'
       << tableDivider;

    if (this->auctions_.empty())
    {
        os << "  (No auctions available)\n";
        return;
    }

    int openCount = 0;
    for (const auto& auction : this->auctions_)
    {
        if (auction->isOpen())
        {
            ++openCount;
        }
        os << *auction << '\n';
    }

    double openPct = (static_cast<double>(openCount) * 100.0) /
                     static_cast<double>(this->auctions_.size());
    os << tableDivider
       << "Total: " << this->auctions_.size()
       << " | Open: " << openCount
       << " (" << std::fixed << std::setprecision(2) << openPct << "%)\n";
}

} // namespace bidsphere
