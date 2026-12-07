#include "../database/DatabaseManager.h"
#include "TestSupport.h"
#include "../exceptions/BidSphereException.h"
#include "../managers/AuctionManager.h"
#include "../managers/EventBus.h"
#include "../managers/UserManager.h"
#include "../models/AuditBuffer.h"
#include "../models/AuctionCatalog.h"
#include "../models/Money.h"
#include "../network/AuctionClient.h"
#include "../network/AuctionServer.h"
#include "../templates/Algorithms.h"
#include "../templates/Repository.h"
#include "../utils/StreamFormat.h"

#include <sqlite3.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <vector>

using namespace bidsphere;

namespace
{

void testMoneyAndOperatorOverloading()
{
    Money a = Money::fromString("10.50");
    Money b = Money::fromMajorAndMinor(4, 25);
    REQUIRE(a.minorUnits() == 1050);
    REQUIRE(b.minorUnits() == 425);
    REQUIRE((a + b) == Money(1475));
    REQUIRE((a - b) == Money(625));
    REQUIRE((b * 2) == Money(850));
    REQUIRE(b < a && a > b && a != b);

    Money c = a;
    c += b;
    REQUIRE(c == Money(1475));
    c -= Money(75);
    REQUIRE(c == Money(1400));

    std::ostringstream oss;
    oss << c;
    REQUIRE(oss.str() == "$14.00");

    std::istringstream issValid("$25.75");
    Money parsed;
    issValid >> parsed;
    REQUIRE(!issValid.fail());
    REQUIRE(parsed == Money(2575));

    std::istringstream issBad("abc");
    Money badParsed;
    issBad >> badParsed;
    REQUIRE(issBad.fail());

    bool threwInvalidMoney = false;
    try
    {
        Money::fromString("12.345");
    }
    catch (const ValidationException&)
    {
        threwInvalidMoney = true;
    }
    REQUIRE(threwInvalidMoney);

    // Signed 64-bit lower-bound parsing/formatting must not negate INT64_MIN.
    const Money minimumMoney = Money::fromString("-92233720368547758.08");
    REQUIRE(minimumMoney.minorUnits() == std::numeric_limits<std::int64_t>::min());
    REQUIRE(minimumMoney.toString() == "-$92233720368547758.08");
    REQUIRE(minimumMoney.toDecimalString() == "-92233720368547758.08");
    bool multiplyOverflow = false;
    try
    {
        (void)(minimumMoney * -1);
    }
    catch (const ValidationException&)
    {
        multiplyOverflow = true;
    }
    REQUIRE(multiplyOverflow);
    REQUIRE(Money::fromString("92233720368547758.07").minorUnits() ==
            std::numeric_limits<std::int64_t>::max());

    // Bid comparison & tie-break on earlier timestamp
    Bid b1(1, 10, 1001, "alice", Money(5000), 100);
    Bid b2(2, 10, 1002, "bob", Money(5000), 105);
    Bid b3(3, 10, 1003, "carol", Money(6000), 110);
    REQUIRE(b1 > b2); // Earlier timestamp wins tie
    REQUIRE(b3 > b1);

    BidHistory bh;
    bh.addBid(b2);
    bh.addBid(b1);
    bh.addBid(b3);
    REQUIRE(bh.size() == 3);
    REQUIRE(bh[0].getBidId() == 2);
    REQUIRE(bh.getHighestBid()->getBidId() == 3);

    bool threwBounds = false;
    try
    {
        (void)bh[99];
    }
    catch (const ValidationException&)
    {
        threwBounds = true;
    }
    REQUIRE(threwBounds);

    std::cout << "[PASS] testMoneyAndOperatorOverloading\n";
}

void testTemplatesAndRuleOfFive()
{
    Repository<int, Money> repo;
    repo.add(1, std::make_shared<Money>(100));
    repo.add(2, std::make_shared<Money>(500));
    repo.add(3, std::make_shared<Money>(250));

    REQUIRE(repo.size() == 3);
    REQUIRE(repo.anyMatch([](const Money& m) { return m == Money(500); }));
    REQUIRE(repo.countWhere([](const Money& m) { return m >= Money(200); }) == 2);

    auto all = repo.getAll();
    auto maxItem = findMaxElementBy(all, [](const std::shared_ptr<Money>& m) { return *m; });
    REQUIRE(maxItem.has_value() && **maxItem == Money(500));

    REQUIRE(validateRange(50, 10, 100, "testVal") == 50);
    bool threwRange = false;
    try
    {
        validateRange(200, 10, 100, "testVal");
    }
    catch (const ValidationException&)
    {
        threwRange = true;
    }
    REQUIRE(threwRange);

    // Rule-of-Five AuditBuffer test
    AuditBuffer buf1(3);
    buf1.append("e1");
    buf1.append("e2");
    buf1.append("e3");
    buf1.append("e4"); // ring wrap
    REQUIRE(buf1.size() == 3);
    REQUIRE(buf1[0] == "e2");
    REQUIRE(buf1[2] == "e4");

    AuditBuffer bufCopy(buf1);
    REQUIRE(bufCopy.size() == 3 && bufCopy[0] == "e2");

    AuditBuffer bufAssign(2);
    bufAssign = bufCopy;
    REQUIRE(bufAssign[2] == "e4");

    AuditBuffer bufMove(std::move(bufAssign));
    REQUIRE(bufMove.size() == 3 && bufMove[1] == "e3");
    REQUIRE(bufAssign.size() == 0);

    std::cout << "[PASS] testTemplatesAndRuleOfFive\n";
}

void testStreamsAndExceptions()
{
    std::istringstream badStream("not_an_int\n");
    bool caughtStreamErr = false;
    try
    {
        readIntValidated(badStream, 1, 10, "choice");
    }
    catch (const ValidationException&)
    {
        caughtStreamErr = true;
    }
    REQUIRE(caughtStreamErr);
    REQUIRE(!badStream.fail()); // failbit cleared by readIntValidated

    std::ostringstream tableOut;
    tableOut << headerCell("Item", 10) << std::right << std::setw(10) << Money(1234) << '\n'
             << tableDivider;
    REQUIRE(tableOut.str().find("$12.34") != std::string::npos);
    REQUIRE(tableOut.str().find("----") != std::string::npos);

    AuctionCatalog cat;
    auto t = AuctionTimer::fromDurationSeconds(60);
    cat.addAuction(std::make_shared<EnglishAuction>(
        1, 1001, "seller", "Camera", "DSLR", Money(5000), Money(500), t));
    std::ostringstream catOut;
    cat.formatTable(catOut);
    REQUIRE(catOut.str().find("100.00%") != std::string::npos);

    std::cout << "[PASS] testStreamsAndExceptions\n";
}

void testAuctionLifecycleAndDatabasePersistence()
{
    const std::string dbFile = "test_bidsphere_persist.db";
    std::remove(dbFile.c_str());

    int engId = 0;
    int resUnmetId = 0;
    int resMetId = 0;
    int sellerId = 0;
    int buyer1Id = 0;
    int buyer2Id = 0;

    {
        DatabaseManager db(dbFile);
        EventBus bus;
        UserManager users(&db);
        AuctionManager auctions(users, bus, &db);

        int eventCount = 0;
        bus.subscribe([&eventCount](const AuctionEvent&) { ++eventCount; });

        auto seller = users.registerUserStrict("alice_seller", "secret1", Role::SELLER);
        auto buyer1 = users.registerUserStrict("bob_buyer", "secret2", Role::BUYER);
        auto buyer2 = users.registerUserStrict("carol_buyer", "secret3", Role::BUYER);
        sellerId = seller->getUserId();
        buyer1Id = buyer1->getUserId();
        buyer2Id = buyer2->getUserId();

        // Duplicate registration throws AuthException
        bool dupThrew = false;
        try
        {
            users.registerUserStrict("alice_seller", "xyz", Role::SELLER);
        }
        catch (const AuthException&)
        {
            dupThrew = true;
        }
        REQUIRE(dupThrew);

        // Role permission checks: buyer cannot create auction, seller cannot bid
        bool buyerCreateThrew = false;
        try
        {
            auctions.createAuction(buyer1Id, AuctionType::ENGLISH, "Illegal", "desc",
                                   Money(1000), Money(0), Money(100), 60);
        }
        catch (const AuthException&)
        {
            buyerCreateThrew = true;
        }
        REQUIRE(buyerCreateThrew);

        engId = auctions.createAuction(sellerId, AuctionType::ENGLISH, "Vintage Watch",
                                       "1970 mechanical", Money(5000), Money(0), Money(500), 60);
        resUnmetId = auctions.createAuction(sellerId, AuctionType::RESERVE, "Rare Painting",
                                            "Oil canvas", Money(10000), Money(50000), Money(1000), 60);
        resMetId = auctions.createAuction(sellerId, AuctionType::RESERVE, "Laptop",
                                          "Workstation", Money(20000), Money(30000), Money(2500), 2);

        // Seller cannot bid
        bool sellerBidThrew = false;
        try
        {
            auctions.placeBid(engId, sellerId, Money(5000));
        }
        catch (const AuthException&)
        {
            sellerBidThrew = true;
        }
        REQUIRE(sellerBidThrew);

        // Below starting price rejected
        bool lowBidThrew = false;
        try
        {
            auctions.placeBid(engId, buyer1Id, Money(4900));
        }
        catch (const InvalidBidException&)
        {
            lowBidThrew = true;
        }
        REQUIRE(lowBidThrew);

        // Above simulated balance ($1000 default) rejected
        bool overBalanceThrew = false;
        try
        {
            auctions.placeBid(engId, buyer1Id, Money(200000));
        }
        catch (const InvalidBidException&)
        {
            overBalanceThrew = true;
        }
        REQUIRE(overBalanceThrew);

        // Valid bidding progression on English auction
        auctions.placeBid(engId, buyer1Id, Money(5000));
        auctions.placeBid(engId, buyer2Id, Money(6000));

        // Too small increment rejected (< 6500)
        bool incThrew = false;
        try
        {
            auctions.placeBid(engId, buyer1Id, Money(6200));
        }
        catch (const InvalidBidException&)
        {
            incThrew = true;
        }
        REQUIRE(incThrew);

        // Reserve auction unmet bid + manual close
        auctions.placeBid(resUnmetId, buyer1Id, Money(15000));
        const bool closedUnmetReserveAuction = auctions.closeAuctionById(resUnmetId, sellerId);
        // closeAuctionById reports whether the auction was closed, not whether it had a winner.
        REQUIRE(closedUnmetReserveAuction);
        auto unmetSummary = auctions.getAuctionSummary(resUnmetId);
        REQUIRE(unmetSummary.status == AuctionStatus::CLOSED);
        REQUIRE(unmetSummary.winnerId == 0);

        // Reserve auction met + background timer auto-close
        auctions.placeBid(resMetId, buyer2Id, Money(32000));
        auctions.startTimer(100);
        std::this_thread::sleep_for(std::chrono::milliseconds(2400));
        auctions.stopTimer();

        auto metSummary = auctions.getAuctionSummary(resMetId);
        REQUIRE(metSummary.status == AuctionStatus::CLOSED);
        REQUIRE(metSummary.winnerId == buyer2Id);
        REQUIRE(metSummary.winnerUsername == "carol_buyer");
        REQUIRE(metSummary.currentPrice == Money(32000));

        // Close English auction manually
        REQUIRE(auctions.closeAuctionById(engId, sellerId));
        REQUIRE(eventCount >= 6);

        // Friend auditor check
        std::string auditStr = auctions.auditAuction(resMetId);
        REQUIRE(auditStr.find("ReserveMet=YES") != std::string::npos);
    }

    // Reload from disk into fresh DatabaseManager + Managers
    {
        DatabaseManager db2(dbFile);
        EventBus bus2;
        UserManager users2(&db2);
        AuctionManager auctions2(users2, bus2, &db2);

        auto bob = std::dynamic_pointer_cast<Buyer>(users2.getUserSharedById(buyer1Id));
        REQUIRE(bob != nullptr);
        // Bob was outbid on engId and resUnmetId closed with no winner -> full $1000 refunded
        REQUIRE(bob->getBalance() == Money(100000));

        auto carol = std::dynamic_pointer_cast<Buyer>(users2.getUserSharedById(buyer2Id));
        REQUIRE(carol != nullptr);
        // Carol started with $1000 (100000), won engId ($60 = 6000) and resMetId ($320 = 32000)
        REQUIRE(carol->getBalance() == Money(100000 - 6000 - 32000));

        auto alice = std::dynamic_pointer_cast<Seller>(users2.getUserSharedById(sellerId));
        REQUIRE(alice != nullptr);
        REQUIRE(alice->getTotalSettledSales() == Money(38000));

        auto engReloaded = auctions2.getAuctionSummary(engId);
        REQUIRE(engReloaded.status == AuctionStatus::CLOSED);
        REQUIRE(engReloaded.winnerId == buyer2Id);
        REQUIRE(engReloaded.bidCount == 2);

        auto hist = auctions2.getBidHistory(engId);
        REQUIRE(hist.size() == 2);
        REQUIRE(hist[0].getAmount() == Money(5000));
        REQUIRE(hist[1].getAmount() == Money(6000));

        // Bidding on reloaded closed auction fails
        bool closedBidThrew = false;
        try
        {
            auctions2.placeBid(engId, buyer1Id, Money(7000));
        }
        catch (const AuctionException&)
        {
            closedBidThrew = true;
        }
        REQUIRE(closedBidThrew);
    }

    std::remove(dbFile.c_str());
    std::cout << "[PASS] testAuctionLifecycleAndDatabasePersistence\n";
}

void testCorruptedDataAndExceptionRethrow()
{
    // Corrupted flat file must fail cleanly without destroying existing in-memory users
    UserManager um;
    REQUIRE(um.registerUser("valid_user", "pass1", Role::BUYER));

    const std::string badFile = "test_corrupt_users.txt";
    {
        std::ofstream out(badFile);
        out << "NOT_A_NUMBER|broken|pwd|BUYER\n";
    }
    bool threwPersistence = false;
    try
    {
        um.loadUsersStrict(badFile);
    }
    catch (const PersistenceException&)
    {
        threwPersistence = true;
    }
    REQUIRE(threwPersistence);
    REQUIRE(um.usernameExists("valid_user")); // Strong exception guarantee preserved
    std::remove(badFile.c_str());

    // Corrupted DB file / invalid SQLite path check
    bool threwBadDb = false;
    try
    {
        DatabaseManager badDb("nonexistent_dir_xyz/bad.db");
    }
    catch (const PersistenceException&)
    {
        threwBadDb = true;
    }
    REQUIRE(threwBadDb);

    std::cout << "[PASS] testCorruptedDataAndExceptionRethrow\n";
}

void testConcurrentBidding()
{
    DatabaseManager db(":memory:");
    EventBus bus;
    UserManager users(&db);
    AuctionManager auctions(users, bus, &db);

    auto seller = users.registerUserStrict("conc_seller", "pwd", Role::SELLER);
    std::vector<int> buyerIds;
    for (int i = 0; i < 6; ++i)
    {
        auto b = users.registerUserStrict("conc_buyer_" + std::to_string(i), "pwd", Role::BUYER);
        buyerIds.push_back(b->getUserId());
    }

    int aid = auctions.createAuction(seller->getUserId(), AuctionType::ENGLISH,
                                     "GPU Cluster", "Concurrent Stress Item",
                                     Money(1000), Money(0), Money(100), 60);

    std::atomic<int> accepted{0};
    std::atomic<int> rejected{0};
    std::vector<std::thread> threads;

    // 6 buyers concurrently trying to place overlapping bids
    for (int i = 0; i < 6; ++i)
    {
        threads.emplace_back([&, i]()
        {
            for (int step = 0; step < 10; ++step)
            {
                Money attempt(1000 + (step * 2 + (i % 2)) * 100);
                try
                {
                    auctions.placeBid(aid, buyerIds[i], attempt);
                    ++accepted;
                }
                catch (const InvalidBidException&)
                {
                    ++rejected;
                }
            }
        });
    }

    for (auto& t : threads)
    {
        t.join();
    }

    auto summary = auctions.getAuctionSummary(aid);
    auto history = auctions.getBidHistory(aid);
    REQUIRE(accepted.load() >= 1);
    REQUIRE(accepted.load() + rejected.load() == 60);
    REQUIRE(static_cast<int>(history.size()) == accepted.load());

    // Strictly monotonic ascending amounts in committed bid history
    for (std::size_t i = 1; i < history.size(); ++i)
    {
        REQUIRE(history[i].getAmount() >= history[i - 1].getAmount() + Money(100));
    }
    REQUIRE(summary.currentPrice == history.back().getAmount());

    std::cout << "[PASS] testConcurrentBidding (accepted=" << accepted.load()
              << ", rejected=" << rejected.load() << ")\n";
}

void testAtomicCreditOperationsAndImport()
{
    DatabaseManager db(":memory:");
    EventBus bus;
    UserManager users(&db);
    AuctionManager auctions(users, bus, &db);

    auto seller = users.registerUserStrict("atomic_seller", "pass", Role::SELLER);
    auto buyerUser = users.registerUserStrict("atomic_buyer", "pass", Role::BUYER);
    auto buyer = std::dynamic_pointer_cast<Buyer>(buyerUser);
    REQUIRE(buyer != nullptr);

    const int firstAuction = auctions.createAuction(
        seller->getUserId(), AuctionType::ENGLISH, "First item", "Atomic test",
        Money(50000), Money(0), Money(100), 60);
    const int secondAuction = auctions.createAuction(
        seller->getUserId(), AuctionType::ENGLISH, "Second item", "Atomic test",
        Money(50000), Money(0), Money(100), 60);

    std::atomic<int> acceptedBids{0};
    std::vector<std::thread> workers;
    workers.emplace_back([&]()
    {
        try
        {
            auctions.placeBid(firstAuction, buyer->getUserId(), Money(50000));
            ++acceptedBids;
        }
        catch (...)
        {
        }
    });
    workers.emplace_back([&]()
    {
        try
        {
            auctions.placeBid(secondAuction, buyer->getUserId(), Money(50000));
            ++acceptedBids;
        }
        catch (...)
        {
        }
    });

    // Concurrent deposits must not be lost while the same account is bidding.
    for (int t = 0; t < 8; ++t)
    {
        workers.emplace_back([&]()
        {
            for (int i = 0; i < 100; ++i)
            {
                users.depositBuyerCredits(buyer->getUserId(), Money(1));
            }
        });
    }
    for (auto& worker : workers)
    {
        worker.join();
    }

    REQUIRE(acceptedBids.load() == 2);
    REQUIRE(buyer->getBalance() == Money(800));
    REQUIRE(buyer->getBidsPlacedCount() == 2);

    auto reloadedUsers = db.loadAllUsers();
    std::shared_ptr<Buyer> persistedBuyer;
    for (const auto& entry : reloadedUsers)
    {
        if (entry->getUserId() == buyer->getUserId())
        {
            persistedBuyer = std::dynamic_pointer_cast<Buyer>(entry);
        }
    }
    REQUIRE(persistedBuyer != nullptr);
    REQUIRE(persistedBuyer->getBalance() == Money(800));
    REQUIRE(persistedBuyer->getBidsPlacedCount() == 2);

    // Bulk import is one transaction: the first row must roll back when the
    // second row violates the database's UNIQUE(username) constraint.
    DatabaseManager importDb(":memory:");
    std::vector<std::shared_ptr<User>> duplicateImport;
    duplicateImport.push_back(std::make_shared<Buyer>(2001, "duplicate_name", "pw1"));
    duplicateImport.push_back(std::make_shared<Buyer>(2002, "duplicate_name", "pw2"));
    bool importFailed = false;
    try
    {
        importDb.insertUsersAtomically(duplicateImport);
    }
    catch (const PersistenceException&)
    {
        importFailed = true;
    }
    REQUIRE(importFailed);
    REQUIRE(importDb.loadAllUsers().empty());

    std::cout << "[PASS] testAtomicCreditOperationsAndImport\n";
}


void executeSqlOnDatabase(const std::string& databasePath, const std::string& sql)
{
    sqlite3* connection = nullptr;
    if (sqlite3_open(databasePath.c_str(), &connection) != SQLITE_OK)
    {
        const std::string error = connection ? sqlite3_errmsg(connection) : "open failed";
        if (connection) sqlite3_close(connection);
        throw std::runtime_error("Test database connection failed: " + error);
    }

    char* errorMessage = nullptr;
    const int result = sqlite3_exec(connection, sql.c_str(), nullptr, nullptr, &errorMessage);
    if (result != SQLITE_OK)
    {
        const std::string error = errorMessage ? errorMessage : sqlite3_errmsg(connection);
        if (errorMessage) sqlite3_free(errorMessage);
        sqlite3_close(connection);
        throw std::runtime_error("Test SQL failed: " + error);
    }
    sqlite3_close(connection);
}

void testDatabaseFailureAtomicity()
{
    const std::string dbFile = "test_bidsphere_atomicity.db";
    std::remove(dbFile.c_str());

    {
        DatabaseManager db(dbFile);
        EventBus bus;
        UserManager users(&db);
        AuctionManager auctions(users, bus, &db);
        auto seller = std::dynamic_pointer_cast<Seller>(
            users.registerUserStrict("atomicity_seller", "pass", Role::SELLER));
        auto buyer = std::dynamic_pointer_cast<Buyer>(
            users.registerUserStrict("atomicity_buyer", "pass", Role::BUYER));
        REQUIRE(seller != nullptr);
        REQUIRE(buyer != nullptr);

        // Auction insert + seller counter update must roll back together.
        executeSqlOnDatabase(
            dbFile,
            "CREATE TRIGGER fail_seller_listing BEFORE UPDATE OF stat_count ON users "
            "WHEN OLD.id = " + std::to_string(seller->getUserId()) + " "
            "BEGIN SELECT RAISE(ABORT, 'forced seller update failure'); END;");

        bool createFailed = false;
        try
        {
            (void)auctions.createAuction(seller->getUserId(), AuctionType::ENGLISH,
                                         "Must roll back", "test", Money(5000),
                                         Money(0), Money(100), 120);
        }
        catch (const PersistenceException&)
        {
            createFailed = true;
        }
        REQUIRE(createFailed);
        REQUIRE(seller->getListingsCreatedCount() == 0);
        REQUIRE(auctions.listAuctions(false).empty());
        REQUIRE(db.loadAllAuctions(users.getUsernamesByIdMap()).empty());
        executeSqlOnDatabase(dbFile, "DROP TRIGGER fail_seller_listing;");

        const int auctionId = auctions.createAuction(
            seller->getUserId(), AuctionType::ENGLISH, "Atomicity test item", "test",
            Money(5000), Money(0), Money(100), 120);
        REQUIRE(auctionId == 1);
        REQUIRE(seller->getListingsCreatedCount() == 1);

        // Deposit failure must restore both the live object and stored balance.
        executeSqlOnDatabase(
            dbFile,
            "CREATE TRIGGER fail_buyer_update BEFORE UPDATE ON users "
            "WHEN OLD.id = " + std::to_string(buyer->getUserId()) + " "
            "BEGIN SELECT RAISE(ABORT, 'forced buyer update failure'); END;");

        const Money initialBalance = buyer->getBalance();
        bool depositFailed = false;
        try
        {
            users.depositBuyerCredits(buyer->getUserId(), Money(500));
        }
        catch (const PersistenceException&)
        {
            depositFailed = true;
        }
        REQUIRE(depositFailed);
        REQUIRE(buyer->getBalance() == initialBalance);
        auto persistedUsers = db.loadAllUsers();
        std::shared_ptr<Buyer> persistedBuyer;
        for (const auto& item : persistedUsers)
        {
            if (item->getUserId() == buyer->getUserId())
                persistedBuyer = std::dynamic_pointer_cast<Buyer>(item);
        }
        REQUIRE(persistedBuyer != nullptr);
        REQUIRE(persistedBuyer->getBalance() == initialBalance);

        // A failed bid transaction must not alter balance, bid count, price or history.
        const int previousBidCount = buyer->getBidsPlacedCount();
        bool bidFailed = false;
        try
        {
            (void)auctions.placeBid(auctionId, buyer->getUserId(), Money(5000));
        }
        catch (const PersistenceException&)
        {
            bidFailed = true;
        }
        REQUIRE(bidFailed);
        REQUIRE(buyer->getBalance() == initialBalance);
        REQUIRE(buyer->getBidsPlacedCount() == previousBidCount);
        auto afterFailedBid = auctions.getAuctionSummary(auctionId);
        REQUIRE(afterFailedBid.currentPrice == Money(5000));
        REQUIRE(afterFailedBid.bidCount == 0);
        REQUIRE(db.loadAllAuctions(users.getUsernamesByIdMap()).front()->getBidHistory().empty());

        executeSqlOnDatabase(dbFile, "DROP TRIGGER fail_buyer_update;");
        (void)auctions.placeBid(auctionId, buyer->getUserId(), Money(5000));
        REQUIRE(buyer->getBalance() == Money(95000));
        REQUIRE(buyer->getBidsPlacedCount() == 1);

        // If seller-stat persistence fails during closure, the auction and seller
        // in-memory state must be restored and SQLite must roll back the auction row.
        executeSqlOnDatabase(
            dbFile,
            "CREATE TRIGGER fail_seller_settlement BEFORE UPDATE OF sales_cents ON users "
            "WHEN OLD.id = " + std::to_string(seller->getUserId()) + " "
            "BEGIN SELECT RAISE(ABORT, 'forced seller settlement failure'); END;");

        bool closeFailed = false;
        try
        {
            (void)auctions.closeAuctionById(auctionId, seller->getUserId());
        }
        catch (const PersistenceException&)
        {
            closeFailed = true;
        }
        REQUIRE(closeFailed);
        auto stillOpen = auctions.getAuctionSummary(auctionId);
        REQUIRE(stillOpen.status == AuctionStatus::OPEN);
        REQUIRE(stillOpen.winnerId == 0);
        REQUIRE(seller->getTotalSettledSales() == Money(0));
        REQUIRE(buyer->getBalance() == Money(95000));
        auto persistedAuction = db.loadAllAuctions(users.getUsernamesByIdMap()).front();
        REQUIRE(persistedAuction->isOpen());
        REQUIRE(persistedAuction->getWinnerId() == 0);
        executeSqlOnDatabase(dbFile, "DROP TRIGGER fail_seller_settlement;");

        REQUIRE(auctions.closeAuctionById(auctionId, seller->getUserId()));
        REQUIRE(seller->getTotalSettledSales() == Money(5000));
        REQUIRE(auctions.getAuctionSummary(auctionId).status == AuctionStatus::CLOSED);
    }

    std::remove(dbFile.c_str());
    std::remove((dbFile + "-wal").c_str());
    std::remove((dbFile + "-shm").c_str());
    std::cout << "[PASS] testDatabaseFailureAtomicity\n";
}

class BlockingEventListener final : public IEventListener
{
private:
    std::mutex mutex_;
    std::condition_variable condition_;
    bool entered_{false};
    bool release_{false};

public:
    void onAuctionEvent(const AuctionEvent&) override
    {
        std::unique_lock<std::mutex> lock(mutex_);
        entered_ = true;
        condition_.notify_all();
        condition_.wait(lock, [this]() { return release_; });
    }

    void waitUntilEntered()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        condition_.wait(lock, [this]() { return entered_; });
    }

    void allowReturn()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        release_ = true;
        condition_.notify_all();
    }
};

void testEventBusListenerLifetime()
{
    EventBus bus;
    auto listener = std::make_unique<BlockingEventListener>();
    bus.addListener(listener.get());

    std::thread publisher([&]()
    {
        bus.publish(AuctionEvent{EventType::BID_PLACED, 1, "lifetime test"});
    });
    listener->waitUntilEntered();

    std::atomic<bool> removed{false};
    std::thread remover([&]()
    {
        bus.removeListener(listener.get());
        removed.store(true);
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    const bool removalWaitedForCallback = !removed.load();
    listener->allowReturn();
    remover.join();
    publisher.join();
    listener.reset();

    REQUIRE(removalWaitedForCallback);
    REQUIRE(removed.load());
    bus.publish(AuctionEvent{EventType::BID_PLACED, 2, "after removal"});

    // One faulty subscriber must not propagate a post-commit exception or block
    // the other subscribers from receiving the same event.
    std::atomic<int> laterSubscriberCalls{0};
    const int throwingSubscription = bus.subscribe(
        [](const AuctionEvent&) { throw std::runtime_error("observer failure"); });
    const int laterSubscription = bus.subscribe(
        [&](const AuctionEvent&) { ++laterSubscriberCalls; });
    bus.publish(AuctionEvent{EventType::BID_PLACED, 3, "observer isolation"});
    REQUIRE(laterSubscriberCalls.load() == 1);
    bus.unsubscribe(throwingSubscription);
    bus.unsubscribe(laterSubscription);
    std::cout << "[PASS] testEventBusListenerLifetime\n";
}

#ifdef _WIN32
void testTcpNetworkingAndDisconnections()
{
    DatabaseManager db(":memory:");
    EventBus bus;
    UserManager users(&db);
    AuctionManager auctions(users, bus, &db);
    auctions.startTimer(200);

    AuctionServer server(users, auctions, bus, 0, "127.0.0.1");
    server.start();
    REQUIRE(server.isRunning());
    std::uint16_t port = server.getBoundPort();
    REQUIRE(port > 0);

    // Client 1: Seller creates auction
    AuctionClient sellerClient;
    sellerClient.connectTo("127.0.0.1", port);
    REQUIRE(sellerClient.ping() == "PONG");
    sellerClient.registerUser("net_seller", "pass123", Role::SELLER);
    auto sellerSession = sellerClient.login("net_seller", "pass123");
    REQUIRE(sellerSession.role == Role::SELLER);
    int aid = sellerClient.createAuction(
        AuctionType::ENGLISH, "Mechanical Keyboard", "Custom aluminum",
        Money(4000), Money(0), Money(500), 60);
    REQUIRE(aid > 0);

    // Client 2: Buyer connects concurrently, lists, bids, checks history
    AuctionClient buyerClient;
    buyerClient.connectTo("127.0.0.1", port);
    buyerClient.registerUser("net_buyer", "pass123", Role::BUYER);
    auto buyerSession = buyerClient.login("net_buyer", "pass123");
    REQUIRE(buyerSession.role == Role::BUYER);

    auto list = buyerClient.listAuctions();
    REQUIRE(list.size() == 1 && list[0].auctionId == aid);

    auto bidRes = buyerClient.placeBid(aid, Money(4500));
    REQUIRE(bidRes.second == Money(4500));

    auto hist = buyerClient.getBidHistory(aid);
    REQUIRE(hist.size() == 1 && hist[0].bidderUsername == "net_buyer");

    // Repeated short-lived clients exercise completed-worker reaping.
    for (int i = 0; i < 20; ++i)
    {
        AuctionClient transientClient;
        transientClient.connectTo("127.0.0.1", port);
        REQUIRE(transientClient.ping() == "PONG");
    }

    REQUIRE(sellerClient.ping() == "PONG");
    sellerClient.disconnect();
    buyerClient.disconnect();

    server.stop();
    auctions.stopTimer();
    REQUIRE(!server.isRunning());

    std::cout << "[PASS] testTcpNetworkingAndDisconnections\n";
}
#endif

} // namespace

int main()
{
    std::cout << "Running BidSphere Automated Test Suite...\n";
    testMoneyAndOperatorOverloading();
    testTemplatesAndRuleOfFive();
    testStreamsAndExceptions();
    testAuctionLifecycleAndDatabasePersistence();
    testCorruptedDataAndExceptionRethrow();
    testConcurrentBidding();
    testAtomicCreditOperationsAndImport();
    testDatabaseFailureAtomicity();
    testEventBusListenerLifetime();
#ifdef _WIN32
    testTcpNetworkingAndDisconnections();
#else
    std::cout << "[SKIP] TCP integration test (Windows Winsock target)\n";
#endif
    std::cout << "ALL BIDSPHERE TESTS PASSED SUCCESSFULLY.\n";
    return 0;
}
