#include "User.h"
#include "../database/PasswordHasher.h"
#include "../exceptions/BidSphereException.h"
#include "../utils/StreamFormat.h"

#include <iomanip>
#include <sstream>

namespace bidsphere
{

User::User(int id,
           const std::string& username,
           const std::string& passwordOrHash,
           Role role)
{
    if (id <= 0)
    {
        throw ValidationException("User ID must be positive.");
    }
    if (username.empty() || passwordOrHash.empty())
    {
        throw ValidationException("Username and password cannot be empty.");
    }
    if (username.find('|') != std::string::npos)
    {
        throw ValidationException("Username cannot contain '|'.");
    }

    this->userId = id;
    this->username = username;
    this->role = role;

    if (PasswordHasher::isHashedFormat(passwordOrHash))
    {
        this->passwordHash = passwordOrHash;
    }
    else
    {
        this->passwordHash = PasswordHasher::hashPassword(passwordOrHash);
    }
}

User::~User() noexcept = default;

int User::getUserId() const noexcept
{
    return this->userId;
}

const std::string& User::getUsername() const noexcept
{
    return this->username;
}

Role User::getRole() const noexcept
{
    return this->role;
}

const std::string& User::getPasswordHash() const noexcept
{
    return this->passwordHash;
}

bool User::checkPassword(const std::string& rawPassword) const
{
    return PasswordHasher::verifyPassword(rawPassword, this->passwordHash);
}

std::string User::serialize() const
{
    return std::to_string(this->userId) + "|" +
           this->username + "|" +
           this->passwordHash + "|" +
           this->getRoleName();
}

std::ostream& operator<<(std::ostream& os, const User& user)
{
    FormatGuard guard(os);
    os << "[" << user.getRoleName() << " #" << user.userId << "] " << user.username;
    return os;
}

// ------------------------------------------------------------
// Buyer
// ------------------------------------------------------------

Buyer::Buyer(int id,
             const std::string& username,
             const std::string& passwordOrHash,
             Money initialBalance,
             int bidsPlacedCount)
    : User(id, username, passwordOrHash, Role::BUYER),
      simulatedBalance_(initialBalance),
      bidsPlacedCount_(bidsPlacedCount)
{
    if (!initialBalance.isNonNegative())
    {
        throw ValidationException("Buyer initial simulated balance cannot be negative.");
    }
}

Buyer::~Buyer() noexcept = default;

Money Buyer::getBalance() const
{
    std::lock_guard<std::recursive_mutex> lock(this->stateMutex_);
    return this->simulatedBalance_;
}

int Buyer::getBidsPlacedCount() const
{
    std::lock_guard<std::recursive_mutex> lock(this->stateMutex_);
    return this->bidsPlacedCount_;
}

void Buyer::depositSimulatedCredits(const Money& amount)
{
    std::lock_guard<std::recursive_mutex> lock(this->stateMutex_);
    if (!amount.isPositive())
    {
        throw ValidationException("Deposit amount must be positive.");
    }
    this->simulatedBalance_ += amount;
}

void Buyer::deductSimulatedCredits(const Money& amount)
{
    std::lock_guard<std::recursive_mutex> lock(this->stateMutex_);
    if (!amount.isPositive())
    {
        throw ValidationException("Deduction amount must be positive.");
    }
    if (this->simulatedBalance_ < amount)
    {
        throw InvalidBidException("Insufficient simulated buyer balance for bid.");
    }
    this->simulatedBalance_ -= amount;
}

void Buyer::refundSimulatedCredits(const Money& amount)
{
    std::lock_guard<std::recursive_mutex> lock(this->stateMutex_);
    if (!amount.isPositive())
    {
        throw ValidationException("Refund amount must be positive.");
    }
    this->simulatedBalance_ += amount;
}

void Buyer::incrementBidsPlaced()
{
    std::lock_guard<std::recursive_mutex> lock(this->stateMutex_);
    ++this->bidsPlacedCount_;
}

std::string Buyer::getRoleName() const
{
    return "BUYER";
}

std::string Buyer::getCapabilitiesSummary() const
{
    return "Browse auctions, place bids, track bid history, manage simulated credits";
}

bool Buyer::canBid() const noexcept
{
    return true;
}

bool Buyer::canCreateAuction() const noexcept
{
    return false;
}

void Buyer::displayDashboard(std::ostream& os) const
{
    std::lock_guard<std::recursive_mutex> lock(this->stateMutex_);
    FormatGuard guard(os);
    os << ruleLine('=', 60)
       << "BUYER DASHBOARD - " << this->username << " (ID: " << this->userId << ")\n"
       << "Simulated Credits : " << this->simulatedBalance_ << "\n"
       << "Bids Placed       : " << this->bidsPlacedCount_ << "\n"
       << "Capabilities      : " << this->getCapabilitiesSummary() << "\n"
       << ruleLine('=', 60);
}

std::string Buyer::serialize() const
{
    std::lock_guard<std::recursive_mutex> lock(this->stateMutex_);
    return User::serialize() + "|" +
           std::to_string(this->simulatedBalance_.minorUnits()) + "|" +
           std::to_string(this->bidsPlacedCount_);
}

// ------------------------------------------------------------
// Seller
// ------------------------------------------------------------

Seller::Seller(int id,
               const std::string& username,
               const std::string& passwordOrHash,
               int listingsCreated,
               Money totalSales)
    : User(id, username, passwordOrHash, Role::SELLER),
      listingsCreatedCount_(listingsCreated),
      totalSettledSales_(totalSales)
{
}

Seller::~Seller() noexcept = default;

int Seller::getListingsCreatedCount() const
{
    std::lock_guard<std::recursive_mutex> lock(this->stateMutex_);
    return this->listingsCreatedCount_;
}

Money Seller::getTotalSettledSales() const
{
    std::lock_guard<std::recursive_mutex> lock(this->stateMutex_);
    return this->totalSettledSales_;
}

void Seller::recordListingCreated()
{
    std::lock_guard<std::recursive_mutex> lock(this->stateMutex_);
    ++this->listingsCreatedCount_;
}

void Seller::recordSettledSale(const Money& amount)
{
    std::lock_guard<std::recursive_mutex> lock(this->stateMutex_);
    if (amount.isNonNegative())
    {
        this->totalSettledSales_ += amount;
    }
}

std::string Seller::getRoleName() const
{
    return "SELLER";
}

std::string Seller::getCapabilitiesSummary() const
{
    return "Create English/Reserve auctions, monitor bids, settle closed listings";
}

bool Seller::canBid() const noexcept
{
    return false;
}

bool Seller::canCreateAuction() const noexcept
{
    return true;
}

void Seller::displayDashboard(std::ostream& os) const
{
    std::lock_guard<std::recursive_mutex> lock(this->stateMutex_);
    FormatGuard guard(os);
    os << ruleLine('=', 60)
       << "SELLER DASHBOARD - " << this->username << " (ID: " << this->userId << ")\n"
       << "Listings Created  : " << this->listingsCreatedCount_ << "\n"
       << "Total Sales (Sim) : " << this->totalSettledSales_ << "\n"
       << "Capabilities      : " << this->getCapabilitiesSummary() << "\n"
       << ruleLine('=', 60);
}

std::string Seller::serialize() const
{
    std::lock_guard<std::recursive_mutex> lock(this->stateMutex_);
    return User::serialize() + "|" +
           std::to_string(this->listingsCreatedCount_) + "|" +
           std::to_string(this->totalSettledSales_.minorUnits());
}

} // namespace bidsphere
