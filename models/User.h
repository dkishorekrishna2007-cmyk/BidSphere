#ifndef USER_H
#define USER_H

#include "Money.h"

#include <iostream>
#include <mutex>
#include <string>

namespace bidsphere
{

class AuctionAuditor;
class AuctionManager;
class UserManager;
class DatabaseManager;

enum class Role
{
    BUYER,
    SELLER
};

/**
 * Abstract base class representing an authenticated BidSphere user.
 * Stores only salted PBKDF2-HMAC-SHA256 password hashes, never plaintext passwords.
 */
class User
{
protected:
    // Protects mutable role-specific state shared by the CLI, GUI and worker threads.
    // Recursive because manager transactions hold this lock while persistence reads getters.
    mutable std::recursive_mutex stateMutex_;

    int userId;
    std::string username;
    std::string passwordHash;
    Role role;

    User(int id,
         const std::string& username,
         const std::string& passwordOrHash,
         Role role);

public:
    virtual ~User() noexcept;

    int getUserId() const noexcept;
    const std::string& getUsername() const noexcept;
    Role getRole() const noexcept;
    const std::string& getPasswordHash() const noexcept;

    bool checkPassword(const std::string& rawPassword) const;

    virtual std::string getRoleName() const = 0;
    virtual std::string getCapabilitiesSummary() const = 0;
    virtual bool canBid() const noexcept = 0;
    virtual bool canCreateAuction() const noexcept = 0;
    virtual void displayDashboard(std::ostream& os) const = 0;
    virtual std::string serialize() const;

    friend std::ostream& operator<<(std::ostream& os, const User& user);
    friend class AuctionAuditor;
    friend class AuctionManager;
    friend class UserManager;
    friend class DatabaseManager;
};

/**
 * Buyer user capable of browsing auctions, maintaining simulated bid credits,
 * and placing competitive bids.
 */
class Buyer : public User
{
private:
    Money simulatedBalance_;
    int bidsPlacedCount_;

public:
    Buyer(int id,
          const std::string& username,
          const std::string& passwordOrHash,
          Money initialBalance = Money(100000),
          int bidsPlacedCount = 0);

    ~Buyer() noexcept override;

    Money getBalance() const;
    int getBidsPlacedCount() const;

    void depositSimulatedCredits(const Money& amount);
    void deductSimulatedCredits(const Money& amount);
    void refundSimulatedCredits(const Money& amount);
    void incrementBidsPlaced();

    std::string getRoleName() const override;
    std::string getCapabilitiesSummary() const override;
    bool canBid() const noexcept override;
    bool canCreateAuction() const noexcept override;
    void displayDashboard(std::ostream& os) const override;
    std::string serialize() const override;

    friend class AuctionManager;
    friend class UserManager;
};

/**
 * Seller user capable of creating English and Reserve auctions and tracking sales.
 */
class Seller : public User
{
private:
    int listingsCreatedCount_;
    Money totalSettledSales_;

public:
    Seller(int id,
           const std::string& username,
           const std::string& passwordOrHash,
           int listingsCreated = 0,
           Money totalSales = Money(0));

    ~Seller() noexcept override;

    int getListingsCreatedCount() const;
    Money getTotalSettledSales() const;

    void recordListingCreated();
    void recordSettledSale(const Money& amount);

    std::string getRoleName() const override;
    std::string getCapabilitiesSummary() const override;
    bool canBid() const noexcept override;
    bool canCreateAuction() const noexcept override;
    void displayDashboard(std::ostream& os) const override;
    std::string serialize() const override;

    friend class AuctionManager;
    friend class UserManager;
};

} // namespace bidsphere

#endif
