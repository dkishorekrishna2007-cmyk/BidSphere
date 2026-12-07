#ifndef DATABASE_MANAGER_H
#define DATABASE_MANAGER_H

#include "../models/Auction.h"
#include "../models/Bid.h"
#include "../models/User.h"
#include "../templates/NonCopyable.h"

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

struct sqlite3;
struct sqlite3_stmt;

namespace bidsphere
{

/**
 * RAII SQLite3 persistence layer using private NonCopyable inheritance,
 * prepared statements, transactions, and explicit foreign-key constraints.
 */
class DatabaseManager : private NonCopyable
{
private:
    sqlite3* db_;
    std::string dbPath_;
    mutable std::recursive_mutex dbMutex_;

    class Statement : private NonCopyable
    {
    private:
        sqlite3* db_;
        sqlite3_stmt* stmt_;

    public:
        Statement(sqlite3* db, const std::string& sql);
        ~Statement() noexcept;

        void bindInt(int index, int value);
        void bindInt64(int index, std::int64_t value);
        void bindText(int index, const std::string& value);
        void bindNull(int index);

        bool stepRow();
        void stepDone();

        int columnInt(int col) const noexcept;
        std::int64_t columnInt64(int col) const noexcept;
        std::string columnText(int col) const;
        bool isColumnNull(int col) const noexcept;
    };

    class Transaction : private NonCopyable
    {
    private:
        DatabaseManager& manager_;
        bool committed_;

    public:
        explicit Transaction(DatabaseManager& manager);
        ~Transaction() noexcept;

        void commit();
    };

    void execSql(const std::string& sql);

public:
    explicit DatabaseManager(std::string dbPath = "bidsphere.db");
    ~DatabaseManager() noexcept;

    const std::string& getDbPath() const noexcept;
    void initializeSchema();

    // User persistence
    void insertUser(const User& user);
    void insertUsersAtomically(const std::vector<std::shared_ptr<User>>& users);
    void updateUserState(const User& user);
    std::vector<std::shared_ptr<User>> loadAllUsers();
    int getMaxUserId();

    // Auction & Bid persistence
    void insertAuction(const Auction& auction);
    void insertAuctionAndUpdateSeller(const Auction& auction,
                                      const Seller& seller,
                                      int newListingCount);
    void recordBidAndUpdateAuction(const Bid& bid,
                                   Money newCurrentPrice,
                                   const Buyer* updatedBidder,
                                   const Buyer* refundedPreviousBidder = nullptr);
    void updateAuctionClosure(const Auction& auction,
                              const Buyer* updatedWinner,
                              const Seller* updatedSeller);
    std::vector<std::shared_ptr<Auction>> loadAllAuctions(
        const std::unordered_map<int, std::string>& usernamesById);
    int getMaxAuctionId();
    int getMaxBidId();
};

} // namespace bidsphere

#endif
