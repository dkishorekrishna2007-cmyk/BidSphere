#include "DatabaseManager.h"
#include "../exceptions/BidSphereException.h"

#include <sqlite3.h>

#include <algorithm>
#include <functional>
#include <iostream>
#include <utility>

namespace bidsphere
{

// ------------------------------------------------------------
// DatabaseManager::Statement (RAII prepared statement)
// ------------------------------------------------------------

DatabaseManager::Statement::Statement(sqlite3* db, const std::string& sql)
    : db_(db),
      stmt_(nullptr)
{
    int rc = sqlite3_prepare_v2(this->db_, sql.c_str(), -1, &this->stmt_, nullptr);
    if (rc != SQLITE_OK)
    {
        std::string err = this->db_ ? sqlite3_errmsg(this->db_) : "null db";
        throw PersistenceException("Failed to prepare SQL statement: " + err);
    }
}

DatabaseManager::Statement::~Statement() noexcept
{
    if (this->stmt_ != nullptr)
    {
        sqlite3_finalize(this->stmt_);
        this->stmt_ = nullptr;
    }
}

void DatabaseManager::Statement::bindInt(int index, int value)
{
    if (sqlite3_bind_int(this->stmt_, index, value) != SQLITE_OK)
    {
        throw PersistenceException(std::string("SQLite bindInt failed: ") +
                                   sqlite3_errmsg(this->db_));
    }
}

void DatabaseManager::Statement::bindInt64(int index, std::int64_t value)
{
    if (sqlite3_bind_int64(this->stmt_, index, static_cast<sqlite3_int64>(value)) != SQLITE_OK)
    {
        throw PersistenceException(std::string("SQLite bindInt64 failed: ") +
                                   sqlite3_errmsg(this->db_));
    }
}

void DatabaseManager::Statement::bindText(int index, const std::string& value)
{
    if (sqlite3_bind_text(this->stmt_, index, value.c_str(),
                          static_cast<int>(value.size()), SQLITE_TRANSIENT) != SQLITE_OK)
    {
        throw PersistenceException(std::string("SQLite bindText failed: ") +
                                   sqlite3_errmsg(this->db_));
    }
}

void DatabaseManager::Statement::bindNull(int index)
{
    if (sqlite3_bind_null(this->stmt_, index) != SQLITE_OK)
    {
        throw PersistenceException(std::string("SQLite bindNull failed: ") +
                                   sqlite3_errmsg(this->db_));
    }
}

bool DatabaseManager::Statement::stepRow()
{
    int rc = sqlite3_step(this->stmt_);
    if (rc == SQLITE_ROW)
    {
        return true;
    }
    if (rc == SQLITE_DONE)
    {
        return false;
    }
    throw PersistenceException(std::string("SQLite query step failed: ") +
                               sqlite3_errmsg(this->db_));
}

void DatabaseManager::Statement::stepDone()
{
    int rc = sqlite3_step(this->stmt_);
    if (rc != SQLITE_DONE)
    {
        throw PersistenceException(std::string("SQLite execution failed: ") +
                                   sqlite3_errmsg(this->db_));
    }
}

int DatabaseManager::Statement::columnInt(int col) const noexcept
{
    return sqlite3_column_int(this->stmt_, col);
}

std::int64_t DatabaseManager::Statement::columnInt64(int col) const noexcept
{
    return static_cast<std::int64_t>(sqlite3_column_int64(this->stmt_, col));
}

std::string DatabaseManager::Statement::columnText(int col) const
{
    const unsigned char* raw = sqlite3_column_text(this->stmt_, col);
    if (!raw)
    {
        return "";
    }
    return reinterpret_cast<const char*>(raw);
}

bool DatabaseManager::Statement::isColumnNull(int col) const noexcept
{
    return sqlite3_column_type(this->stmt_, col) == SQLITE_NULL;
}

// ------------------------------------------------------------
// DatabaseManager::Transaction (RAII transaction)
// ------------------------------------------------------------

DatabaseManager::Transaction::Transaction(DatabaseManager& manager)
    : manager_(manager),
      committed_(false)
{
    this->manager_.execSql("BEGIN IMMEDIATE;");
}

DatabaseManager::Transaction::~Transaction() noexcept
{
    if (!this->committed_)
    {
        try
        {
            this->manager_.execSql("ROLLBACK;");
        }
        catch (...)
        {
            // Destructors must never propagate exceptions
        }
    }
}

void DatabaseManager::Transaction::commit()
{
    if (!this->committed_)
    {
        this->manager_.execSql("COMMIT;");
        this->committed_ = true;
    }
}

// ------------------------------------------------------------
// DatabaseManager
// ------------------------------------------------------------

DatabaseManager::DatabaseManager(std::string dbPath)
    : db_(nullptr),
      dbPath_(std::move(dbPath))
{
    int rc = sqlite3_open_v2(
        this->dbPath_.c_str(),
        &this->db_,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
        nullptr);

    if (rc != SQLITE_OK)
    {
        std::string err = this->db_ ? sqlite3_errmsg(this->db_) : "Unknown SQLite open error";
        if (this->db_)
        {
            sqlite3_close(this->db_);
            this->db_ = nullptr;
        }
        throw PersistenceException("Cannot open SQLite database '" + this->dbPath_ + "': " + err);
    }

    sqlite3_busy_timeout(this->db_, 3000);
    this->initializeSchema();
}

DatabaseManager::~DatabaseManager() noexcept
{
    if (this->db_ != nullptr)
    {
        sqlite3_close(this->db_);
        this->db_ = nullptr;
    }
}

const std::string& DatabaseManager::getDbPath() const noexcept
{
    return this->dbPath_;
}

void DatabaseManager::execSql(const std::string& sql)
{
    char* errMsg = nullptr;
    int rc = sqlite3_exec(this->db_, sql.c_str(), nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK)
    {
        std::string msg = errMsg ? errMsg : sqlite3_errmsg(this->db_);
        if (errMsg)
        {
            sqlite3_free(errMsg);
        }
        throw PersistenceException("SQLite error: " + msg);
    }
}

void DatabaseManager::initializeSchema()
{
    std::lock_guard<std::recursive_mutex> lock(this->dbMutex_);
    this->execSql("PRAGMA foreign_keys = ON;");
    if (this->dbPath_ != ":memory:")
    {
        this->execSql("PRAGMA journal_mode = WAL;");
    }

    this->execSql(
        "CREATE TABLE IF NOT EXISTS users ("
        "  id INTEGER PRIMARY KEY,"
        "  username TEXT NOT NULL UNIQUE,"
        "  password_hash TEXT NOT NULL,"
        "  role TEXT NOT NULL CHECK(role IN ('BUYER', 'SELLER')),"
        "  balance_cents INTEGER NOT NULL DEFAULT 0,"
        "  stat_count INTEGER NOT NULL DEFAULT 0,"
        "  sales_cents INTEGER NOT NULL DEFAULT 0,"
        "  created_at INTEGER NOT NULL"
        ");"

        "CREATE TABLE IF NOT EXISTS auctions ("
        "  id INTEGER PRIMARY KEY,"
        "  seller_id INTEGER NOT NULL REFERENCES users(id),"
        "  title TEXT NOT NULL,"
        "  description TEXT NOT NULL,"
        "  type TEXT NOT NULL CHECK(type IN ('ENGLISH', 'RESERVE')),"
        "  starting_price_cents INTEGER NOT NULL CHECK(starting_price_cents > 0),"
        "  reserve_price_cents INTEGER NOT NULL DEFAULT 0 CHECK(reserve_price_cents >= 0),"
        "  min_increment_cents INTEGER NOT NULL CHECK(min_increment_cents > 0),"
        "  current_price_cents INTEGER NOT NULL CHECK(current_price_cents > 0),"
        "  status TEXT NOT NULL CHECK(status IN ('OPEN', 'CLOSED')),"
        "  winner_id INTEGER REFERENCES users(id),"
        "  start_time INTEGER NOT NULL,"
        "  end_time INTEGER NOT NULL"
        ");"

        "CREATE TABLE IF NOT EXISTS bids ("
        "  id INTEGER PRIMARY KEY,"
        "  auction_id INTEGER NOT NULL REFERENCES auctions(id) ON DELETE CASCADE,"
        "  bidder_id INTEGER NOT NULL REFERENCES users(id),"
        "  amount_cents INTEGER NOT NULL CHECK(amount_cents > 0),"
        "  created_at INTEGER NOT NULL"
        ");"

        "CREATE INDEX IF NOT EXISTS idx_users_username ON users(username);"
        "CREATE INDEX IF NOT EXISTS idx_auctions_status_end ON auctions(status, end_time);"
        "CREATE INDEX IF NOT EXISTS idx_auctions_seller ON auctions(seller_id);"
        "CREATE INDEX IF NOT EXISTS idx_bids_auction_amount ON bids(auction_id, amount_cents DESC);"
    );
}

void DatabaseManager::insertUser(const User& user)
{
    std::lock_guard<std::recursive_mutex> stateLock(user.stateMutex_);
    std::lock_guard<std::recursive_mutex> lock(this->dbMutex_);
    try
    {
        Transaction tx(*this);
        Statement stmt(
            this->db_,
            "INSERT INTO users "
            "(id, username, password_hash, role, balance_cents, stat_count, sales_cents, created_at) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?);");

        stmt.bindInt(1, user.getUserId());
        stmt.bindText(2, user.getUsername());
        stmt.bindText(3, user.getPasswordHash());
        stmt.bindText(4, user.getRoleName());

        if (const auto* buyer = dynamic_cast<const Buyer*>(&user))
        {
            stmt.bindInt64(5, buyer->getBalance().minorUnits());
            stmt.bindInt(6, buyer->getBidsPlacedCount());
            stmt.bindInt64(7, 0);
        }
        else if (const auto* seller = dynamic_cast<const Seller*>(&user))
        {
            stmt.bindInt64(5, 0);
            stmt.bindInt(6, seller->getListingsCreatedCount());
            stmt.bindInt64(7, seller->getTotalSettledSales().minorUnits());
        }
        else
        {
            stmt.bindInt64(5, 0);
            stmt.bindInt(6, 0);
            stmt.bindInt64(7, 0);
        }

        stmt.bindInt64(8, static_cast<std::int64_t>(std::time(nullptr)));
        stmt.stepDone();
        tx.commit();
    }
    catch (const PersistenceException&)
    {
        throw; // Rethrow after RAII rollback
    }
}

void DatabaseManager::insertUsersAtomically(const std::vector<std::shared_ptr<User>>& users)
{
    if (users.empty())
    {
        return;
    }

    // Follow the same user-state -> database lock order as deposits, bids and
    // ordinary user updates. This method is public, so do not assume all supplied
    // User objects are still private staging objects owned by the importer.
    std::vector<std::shared_ptr<User>> orderedUsers = users;
    for (const auto& user : orderedUsers)
    {
        if (!user)
        {
            throw PersistenceException("Cannot import a null user record.");
        }
    }
    std::sort(orderedUsers.begin(), orderedUsers.end(),
              [](const std::shared_ptr<User>& lhs, const std::shared_ptr<User>& rhs)
              {
                  if (lhs->getUserId() != rhs->getUserId())
                  {
                      return lhs->getUserId() < rhs->getUserId();
                  }
                  return std::less<const User*>{}(lhs.get(), rhs.get());
              });

    std::vector<std::unique_lock<std::recursive_mutex>> stateLocks;
    stateLocks.reserve(orderedUsers.size());
    for (const auto& user : orderedUsers)
    {
        stateLocks.emplace_back(user->stateMutex_);
    }

    std::lock_guard<std::recursive_mutex> lock(this->dbMutex_);
    Transaction tx(*this);
    for (const auto& user : orderedUsers)
    {
        Statement stmt(
            this->db_,
            "INSERT INTO users "
            "(id, username, password_hash, role, balance_cents, stat_count, sales_cents, created_at) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?);");
        stmt.bindInt(1, user->getUserId());
        stmt.bindText(2, user->getUsername());
        stmt.bindText(3, user->getPasswordHash());
        stmt.bindText(4, user->getRoleName());

        if (const auto* buyer = dynamic_cast<const Buyer*>(user.get()))
        {
            stmt.bindInt64(5, buyer->getBalance().minorUnits());
            stmt.bindInt(6, buyer->getBidsPlacedCount());
            stmt.bindInt64(7, 0);
        }
        else if (const auto* seller = dynamic_cast<const Seller*>(user.get()))
        {
            stmt.bindInt64(5, 0);
            stmt.bindInt(6, seller->getListingsCreatedCount());
            stmt.bindInt64(7, seller->getTotalSettledSales().minorUnits());
        }
        else
        {
            throw PersistenceException("Unsupported user subtype during import.");
        }

        stmt.bindInt64(8, static_cast<std::int64_t>(std::time(nullptr)));
        stmt.stepDone();
    }
    tx.commit();
}

void DatabaseManager::updateUserState(const User& user)
{
    std::lock_guard<std::recursive_mutex> stateLock(user.stateMutex_);
    std::lock_guard<std::recursive_mutex> lock(this->dbMutex_);
    Statement stmt(
        this->db_,
        "UPDATE users SET balance_cents = ?, stat_count = ?, sales_cents = ? WHERE id = ?;");

    if (const auto* buyer = dynamic_cast<const Buyer*>(&user))
    {
        stmt.bindInt64(1, buyer->getBalance().minorUnits());
        stmt.bindInt(2, buyer->getBidsPlacedCount());
        stmt.bindInt64(3, 0);
    }
    else if (const auto* seller = dynamic_cast<const Seller*>(&user))
    {
        stmt.bindInt64(1, 0);
        stmt.bindInt(2, seller->getListingsCreatedCount());
        stmt.bindInt64(3, seller->getTotalSettledSales().minorUnits());
    }
    else
    {
        stmt.bindInt64(1, 0);
        stmt.bindInt(2, 0);
        stmt.bindInt64(3, 0);
    }
    stmt.bindInt(4, user.getUserId());
    stmt.stepDone();
}

std::vector<std::shared_ptr<User>> DatabaseManager::loadAllUsers()
{
    std::lock_guard<std::recursive_mutex> lock(this->dbMutex_);
    std::vector<std::shared_ptr<User>> result;
    Statement stmt(
        this->db_,
        "SELECT id, username, password_hash, role, balance_cents, stat_count, sales_cents "
        "FROM users ORDER BY id ASC;");

    while (stmt.stepRow())
    {
        int id = stmt.columnInt(0);
        std::string username = stmt.columnText(1);
        std::string pwdHash = stmt.columnText(2);
        std::string roleStr = stmt.columnText(3);
        std::int64_t balanceCents = stmt.columnInt64(4);
        int statCount = stmt.columnInt(5);
        std::int64_t salesCents = stmt.columnInt64(6);

        if (roleStr == "BUYER")
        {
            result.push_back(std::make_shared<Buyer>(
                id, username, pwdHash, Money(balanceCents), statCount));
        }
        else if (roleStr == "SELLER")
        {
            result.push_back(std::make_shared<Seller>(
                id, username, pwdHash, statCount, Money(salesCents)));
        }
        else
        {
            throw PersistenceException("Corrupted user role in database: " + roleStr);
        }
    }
    return result;
}

int DatabaseManager::getMaxUserId()
{
    std::lock_guard<std::recursive_mutex> lock(this->dbMutex_);
    Statement stmt(this->db_, "SELECT COALESCE(MAX(id), 1000) FROM users;");
    if (stmt.stepRow())
    {
        return stmt.columnInt(0);
    }
    return 1000;
}

void DatabaseManager::insertAuction(const Auction& auction)
{
    std::lock_guard<std::recursive_mutex> lock(this->dbMutex_);
    try
    {
        Transaction tx(*this);
        Statement stmt(
            this->db_,
            "INSERT INTO auctions "
            "(id, seller_id, title, description, type, starting_price_cents, "
            "reserve_price_cents, min_increment_cents, current_price_cents, "
            "status, winner_id, start_time, end_time) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);");

        stmt.bindInt(1, auction.getAuctionId());
        stmt.bindInt(2, auction.getSellerId());
        stmt.bindText(3, auction.getTitle());
        stmt.bindText(4, auction.getDescription());
        stmt.bindText(5, auction.getTypeName());
        stmt.bindInt64(6, auction.getStartingPrice().minorUnits());
        stmt.bindInt64(7, auction.getReservePrice().minorUnits());
        stmt.bindInt64(8, auction.getMinIncrement().minorUnits());
        stmt.bindInt64(9, auction.getCurrentPrice().minorUnits());
        stmt.bindText(10, auction.getStatusName());
        if (auction.getWinnerId() > 0)
        {
            stmt.bindInt(11, auction.getWinnerId());
        }
        else
        {
            stmt.bindNull(11);
        }
        stmt.bindInt64(12, static_cast<std::int64_t>(auction.getTimer().getStartTime()));
        stmt.bindInt64(13, static_cast<std::int64_t>(auction.getTimer().getEndTime()));
        stmt.stepDone();
        tx.commit();
    }
    catch (const PersistenceException&)
    {
        throw;
    }
}

void DatabaseManager::insertAuctionAndUpdateSeller(const Auction& auction,
                                                       const Seller& seller,
                                                       int newListingCount)
{
    if (newListingCount < 0)
    {
        throw PersistenceException("Invalid seller listing count.");
    }

    std::lock_guard<std::recursive_mutex> stateLock(seller.stateMutex_);
    std::lock_guard<std::recursive_mutex> lock(this->dbMutex_);
    Transaction tx(*this);

    {
        Statement stmt(
            this->db_,
            "INSERT INTO auctions "
            "(id, seller_id, title, description, type, starting_price_cents, "
            "reserve_price_cents, min_increment_cents, current_price_cents, "
            "status, winner_id, start_time, end_time) "
            "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);");
        stmt.bindInt(1, auction.getAuctionId());
        stmt.bindInt(2, auction.getSellerId());
        stmt.bindText(3, auction.getTitle());
        stmt.bindText(4, auction.getDescription());
        stmt.bindText(5, auction.getTypeName());
        stmt.bindInt64(6, auction.getStartingPrice().minorUnits());
        stmt.bindInt64(7, auction.getReservePrice().minorUnits());
        stmt.bindInt64(8, auction.getMinIncrement().minorUnits());
        stmt.bindInt64(9, auction.getCurrentPrice().minorUnits());
        stmt.bindText(10, auction.getStatusName());
        stmt.bindNull(11);
        stmt.bindInt64(12, static_cast<std::int64_t>(auction.getTimer().getStartTime()));
        stmt.bindInt64(13, static_cast<std::int64_t>(auction.getTimer().getEndTime()));
        stmt.stepDone();
    }

    {
        Statement stmt(this->db_,
                       "UPDATE users SET stat_count = ? WHERE id = ? AND role = 'SELLER';");
        stmt.bindInt(1, newListingCount);
        stmt.bindInt(2, seller.getUserId());
        stmt.stepDone();
        if (sqlite3_changes(this->db_) != 1)
        {
            throw PersistenceException("Seller record was not updated while creating the auction.");
        }
    }

    tx.commit();
}

void DatabaseManager::recordBidAndUpdateAuction(const Bid& bid,
                                                Money newCurrentPrice,
                                                const Buyer* updatedBidder,
                                                const Buyer* refundedPreviousBidder)
{
    std::unique_lock<std::recursive_mutex> bidderStateLock;
    std::unique_lock<std::recursive_mutex> previousStateLock;
    if (updatedBidder != nullptr && refundedPreviousBidder != nullptr &&
        updatedBidder != refundedPreviousBidder)
    {
        bidderStateLock = std::unique_lock<std::recursive_mutex>(
            updatedBidder->stateMutex_, std::defer_lock);
        previousStateLock = std::unique_lock<std::recursive_mutex>(
            refundedPreviousBidder->stateMutex_, std::defer_lock);
        std::lock(bidderStateLock, previousStateLock);
    }
    else if (updatedBidder != nullptr)
    {
        bidderStateLock = std::unique_lock<std::recursive_mutex>(updatedBidder->stateMutex_);
    }
    else if (refundedPreviousBidder != nullptr)
    {
        previousStateLock = std::unique_lock<std::recursive_mutex>(
            refundedPreviousBidder->stateMutex_);
    }
    std::lock_guard<std::recursive_mutex> lock(this->dbMutex_);
    try
    {
        Transaction tx(*this);

        {
            Statement insertBidStmt(
                this->db_,
                "INSERT INTO bids (id, auction_id, bidder_id, amount_cents, created_at) "
                "VALUES (?, ?, ?, ?, ?);");
            insertBidStmt.bindInt(1, bid.getBidId());
            insertBidStmt.bindInt(2, bid.getAuctionId());
            insertBidStmt.bindInt(3, bid.getBidderId());
            insertBidStmt.bindInt64(4, bid.getAmount().minorUnits());
            insertBidStmt.bindInt64(5, static_cast<std::int64_t>(bid.getTimestamp()));
            insertBidStmt.stepDone();
        }

        {
            Statement updateAuctionStmt(
                this->db_,
                "UPDATE auctions SET current_price_cents = ? WHERE id = ?;");
            updateAuctionStmt.bindInt64(1, newCurrentPrice.minorUnits());
            updateAuctionStmt.bindInt(2, bid.getAuctionId());
            updateAuctionStmt.stepDone();
            if (sqlite3_changes(this->db_) != 1)
            {
                throw PersistenceException("Auction row disappeared while recording a bid.");
            }
        }

        if (refundedPreviousBidder != nullptr && refundedPreviousBidder != updatedBidder)
        {
            this->updateUserState(*refundedPreviousBidder);
        }

        if (updatedBidder != nullptr)
        {
            this->updateUserState(*updatedBidder);
        }

        tx.commit();
    }
    catch (const PersistenceException&)
    {
        throw; // Transaction rolls back cleanly before propagating
    }
}

void DatabaseManager::updateAuctionClosure(const Auction& auction,
                                           const Buyer* updatedWinner,
                                           const Seller* updatedSeller)
{
    std::unique_lock<std::recursive_mutex> buyerStateLock;
    std::unique_lock<std::recursive_mutex> sellerStateLock;
    if (updatedWinner != nullptr && updatedSeller != nullptr)
    {
        buyerStateLock = std::unique_lock<std::recursive_mutex>(
            updatedWinner->stateMutex_, std::defer_lock);
        sellerStateLock = std::unique_lock<std::recursive_mutex>(
            updatedSeller->stateMutex_, std::defer_lock);
        std::lock(buyerStateLock, sellerStateLock);
    }
    else if (updatedWinner != nullptr)
    {
        buyerStateLock = std::unique_lock<std::recursive_mutex>(updatedWinner->stateMutex_);
    }
    else if (updatedSeller != nullptr)
    {
        sellerStateLock = std::unique_lock<std::recursive_mutex>(updatedSeller->stateMutex_);
    }
    std::lock_guard<std::recursive_mutex> lock(this->dbMutex_);
    try
    {
        Transaction tx(*this);

        {
            Statement stmt(
                this->db_,
                "UPDATE auctions SET status = ?, winner_id = ?, current_price_cents = ? "
                "WHERE id = ?;");
            stmt.bindText(1, auction.getStatusName());
            if (auction.getWinnerId() > 0)
            {
                stmt.bindInt(2, auction.getWinnerId());
            }
            else
            {
                stmt.bindNull(2);
            }
            stmt.bindInt64(3, auction.getCurrentPrice().minorUnits());
            stmt.bindInt(4, auction.getAuctionId());
            stmt.stepDone();
            if (sqlite3_changes(this->db_) != 1)
            {
                throw PersistenceException("Auction row disappeared while closing the auction.");
            }
        }

        if (updatedWinner != nullptr)
        {
            this->updateUserState(*updatedWinner);
        }
        if (updatedSeller != nullptr)
        {
            this->updateUserState(*updatedSeller);
        }

        tx.commit();
    }
    catch (const PersistenceException&)
    {
        throw;
    }
}

std::vector<std::shared_ptr<Auction>> DatabaseManager::loadAllAuctions(
    const std::unordered_map<int, std::string>& usernamesById)
{
    std::lock_guard<std::recursive_mutex> lock(this->dbMutex_);
    std::vector<std::shared_ptr<Auction>> auctions;
    std::unordered_map<int, std::shared_ptr<Auction>> byId;

    {
        Statement stmt(
            this->db_,
            "SELECT id, seller_id, title, description, type, starting_price_cents, "
            "reserve_price_cents, min_increment_cents, current_price_cents, status, "
            "winner_id, start_time, end_time FROM auctions ORDER BY id ASC;");

        while (stmt.stepRow())
        {
            int id = stmt.columnInt(0);
            int sellerId = stmt.columnInt(1);
            std::string title = stmt.columnText(2);
            std::string desc = stmt.columnText(3);
            std::string typeStr = stmt.columnText(4);
            Money startPrice(stmt.columnInt64(5));
            Money reservePrice(stmt.columnInt64(6));
            Money minInc(stmt.columnInt64(7));
            Money currPrice(stmt.columnInt64(8));
            std::string statusStr = stmt.columnText(9);
            int winnerId = stmt.isColumnNull(10) ? 0 : stmt.columnInt(10);
            std::time_t startTime = static_cast<std::time_t>(stmt.columnInt64(11));
            std::time_t endTime = static_cast<std::time_t>(stmt.columnInt64(12));

            auto sellerIt = usernamesById.find(sellerId);
            std::string sellerName = sellerIt != usernamesById.end()
                                         ? sellerIt->second
                                         : ("Seller#" + std::to_string(sellerId));

            std::string winnerName;
            if (winnerId > 0)
            {
                auto winIt = usernamesById.find(winnerId);
                winnerName = winIt != usernamesById.end()
                                 ? winIt->second
                                 : ("Buyer#" + std::to_string(winnerId));
            }

            AuctionStatus status =
                (statusStr == "CLOSED") ? AuctionStatus::CLOSED : AuctionStatus::OPEN;
            AuctionTimer timer(startTime, endTime);

            std::shared_ptr<Auction> auction;
            if (typeStr == "ENGLISH")
            {
                auction = std::make_shared<EnglishAuction>(
                    id, sellerId, sellerName, title, desc,
                    startPrice, minInc, timer, status, currPrice, winnerId, winnerName);
            }
            else if (typeStr == "RESERVE")
            {
                auction = std::make_shared<ReserveAuction>(
                    id, sellerId, sellerName, title, desc,
                    startPrice, reservePrice, minInc, timer, status, currPrice, winnerId, winnerName);
            }
            else
            {
                throw PersistenceException("Corrupted auction type in database: " + typeStr);
            }

            auctions.push_back(auction);
            byId[id] = auction;
        }
    }

    {
        Statement bidStmt(
            this->db_,
            "SELECT id, auction_id, bidder_id, amount_cents, created_at "
            "FROM bids ORDER BY id ASC;");

        while (bidStmt.stepRow())
        {
            int bidId = bidStmt.columnInt(0);
            int auctionId = bidStmt.columnInt(1);
            int bidderId = bidStmt.columnInt(2);
            Money amount(bidStmt.columnInt64(3));
            std::time_t createdAt = static_cast<std::time_t>(bidStmt.columnInt64(4));

            auto aIt = byId.find(auctionId);
            if (aIt == byId.end())
            {
                continue;
            }
            auto bIt = usernamesById.find(bidderId);
            std::string bidderName = bIt != usernamesById.end()
                                         ? bIt->second
                                         : ("Buyer#" + std::to_string(bidderId));

            aIt->second->restoreHistoricalBid(
                Bid(bidId, auctionId, bidderId, bidderName, amount, createdAt));
        }
    }

    return auctions;
}

int DatabaseManager::getMaxAuctionId()
{
    std::lock_guard<std::recursive_mutex> lock(this->dbMutex_);
    Statement stmt(this->db_, "SELECT COALESCE(MAX(id), 0) FROM auctions;");
    if (stmt.stepRow())
    {
        return stmt.columnInt(0);
    }
    return 0;
}

int DatabaseManager::getMaxBidId()
{
    std::lock_guard<std::recursive_mutex> lock(this->dbMutex_);
    Statement stmt(this->db_, "SELECT COALESCE(MAX(id), 0) FROM bids;");
    if (stmt.stepRow())
    {
        return stmt.columnInt(0);
    }
    return 0;
}

} // namespace bidsphere
