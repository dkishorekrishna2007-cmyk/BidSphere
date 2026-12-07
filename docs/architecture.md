# BidSphere Architecture

## 1. Layered Design

BidSphere separates responsibilities across distinct layers:

1. **Exceptions & Utilities (`exceptions/`, `templates/`, `utils/` (including `TimeUtil.h`)):**
   - Custom `BidSphereException` hierarchy, generic `Repository<Key, T>` and algorithm templates, `NonCopyable`/`TimestampedRecord` mix-ins, and stream formatting/validation helpers.
2. **Domain Models (`models/`):**
   - `Money`, `User` (`Buyer`, `Seller`), `Bid`, `BidHistory`, `AuctionTimer`, `Auction` (`EnglishAuction`, `ReserveAuction`), `AuctionCatalog`, `AuditBuffer`, and `AuctionAuditor`.
3. **Persistence (`database/`):**
   - `PasswordHasher` (Windows CNG PBKDF2-HMAC-SHA256) and `DatabaseManager` (RAII SQLite3 wrapper with prepared statements and transactions).
4. **Application & Concurrency Managers (`managers/`):**
   - `UserManager`, `AuctionManager` (atomic bid engine + background timer thread), and `EventBus` (Observer pattern).
5. **Transport & Presentation (`network/`, `gui/`, `src/`):**
   - `AuctionServer` / `AuctionClient` (Winsock2 TCP), `Win32App` (native desktop UI), and `main_cli.cpp` (formatted console UI).

---

## 2. Inheritance & Class Hierarchy

```mermaid
classDiagram
    class User {
        <<abstract>>
        #int userId
        #string username
        #string passwordHash
        #Role role
        +checkPassword(rawPassword) bool
        +getRoleName()* string
        +canBid()* bool
        +canCreateAuction()* bool
        +displayDashboard(os)* void
        +serialize() string
    }
    class Buyer {
        -Money simulatedBalance_
        -int bidsPlacedCount_
        +depositSimulatedCredits(amount)
        +deductSimulatedCredits(amount)
        +canBid() bool
    }
    class Seller {
        -int listingsCreatedCount_
        -Money totalSettledSales_
        +recordListingCreated()
        +recordSettledSale(amount)
        +canCreateAuction() bool
    }
    User <|-- Buyer
    User <|-- Seller

    class Auction {
        <<abstract>>
        #int auctionId_
        #int sellerId_
        #Money startingPrice_
        #Money minIncrement_
        #Money currentPrice_
        #AuctionStatus status_
        #AuctionTimer timer_
        #BidHistory bidHistory_
        +validateBid(bid)* void
        +determineWinner(...)* bool
        +getMinimumNextBid()* Money
        +placeBid(bid) void
        +close() bool
    }
    class EnglishAuction {
        +validateBid(bid) void
        +determineWinner(...) bool
    }
    class ReserveAuction {
        -Money reservePrice_
        +validateBid(bid) void
        +determineWinner(...) bool
    }
    Auction <|-- EnglishAuction
    Auction <|-- ReserveAuction
    Auction *-- AuctionTimer
    Auction *-- BidHistory
    BidHistory *-- Bid
```

---

## 3. Exception Hierarchy

```mermaid
classDiagram
    std_runtime_error <|-- BidSphereException
    BidSphereException <|-- AuthException
    BidSphereException <|-- ValidationException
    BidSphereException <|-- AuctionException
    AuctionException <|-- InvalidBidException
    BidSphereException <|-- PersistenceException
    BidSphereException <|-- NetworkException
```

---

## 4. Database Entity-Relationship Diagram

```mermaid
erDiagram
    USERS ||--o{ AUCTIONS : "sells (seller_id)"
    USERS ||--o{ AUCTIONS : "wins (winner_id)"
    USERS ||--o{ BIDS : "places (bidder_id)"
    AUCTIONS ||--o{ BIDS : "receives (auction_id)"

    USERS {
        int id PK
        text username UK
        text password_hash
        text role
        int balance_cents
        int stat_count
        int sales_cents
        int created_at
    }
    AUCTIONS {
        int id PK
        int seller_id FK
        text title
        text description
        text type
        int starting_price_cents
        int reserve_price_cents
        int min_increment_cents
        int current_price_cents
        text status
        int winner_id FK
        int start_time
        int end_time
    }
    BIDS {
        int id PK
        int auction_id FK
        int bidder_id FK
        int amount_cents
        int created_at
    }
```

---

## 5. Threading & Event Architecture

- **Shared User-State Synchronization:** Each `User` has a `stateMutex_` protecting mutable buyer/seller fields. `Buyer` balance/bid-count and `Seller` listing/sales getters and mutators also take this lock. `UserManager::depositBuyerCredits`, `AuctionManager` bid/settlement operations and `DatabaseManager` persistence use the same lock, preventing a deposit from racing with an escrow debit or settlement.
- **Auction Operation Locking:** `AuctionManager::mutex_` serializes changes to auction state and bid history. When a bid affects two buyers, their state mutexes are acquired together with `std::lock`; this avoids lock-order inversion between the bidder and the previously leading bidder. User repository lookups release `UserManager::mutex_` before the user state locks are acquired.
- **Database Locking & Atomicity:** User state locks are held while corresponding SQLite transactions persist changes. Multi-row operations use `BEGIN IMMEDIATE` and RAII rollback. Creation commits the auction row and seller listing count together; bid placement commits bid, auction price, bidder escrow and outbid refund together; closure commits auction status/winner and seller settlement or reserve-failure refund together. If persistence throws, `AuctionManager` restores its prior in-memory snapshot before propagating the exception.
- **Background Timer Thread:** `AuctionManager::startTimer()` launches `timerThread_` using `std::condition_variable::wait_for` and `std::atomic<bool> timerRunning_`. Every tick calls `closeExpiredAuctions()`, settling winning simulated credits inside SQLite transactions and publishing `AUCTION_CLOSED` events **after** releasing manager locks.
- **EventBus Listener Lifetime:** Each subscription owns a shared callback slot with an in-flight counter. `unsubscribe()` and `removeListener()` deactivate the slot and wait for callbacks already in progress before returning. Exceptions from individual observers are isolated so one listener cannot make an already-committed auction operation appear to fail or block later listeners. Do not call the blocking removal method from inside that same subscription's callback.
- **GUI Thread Safety (`Win32App`):** Background threads never invoke Win32 UI APIs directly. Instead, `Win32App::onAuctionEvent` pushes events into a mutex-protected `pendingEvents_` deque and calls `PostMessageW(hwndMain_, WM_BIDSPHERE_EVENT, 0, 0)` so the UI thread performs all control updates.
- **TCP Server Threading (`AuctionServer`):** `acceptLoop()` polls with `select()` (200 ms timeout), periodically reaps completed client workers and joins them outside the worker-list mutex. `stop()` joins the accept loop and remaining client workers; active client handlers poll the running flag and socket with bounded waits.

---

## 6. TCP Networking Protocol (`network/Protocol.h`)

- **Transport:** TCP over IPv4 (`127.0.0.1`, default port `8080`).
- **Framing:** Newline-delimited (`\n`) UTF-8 commands; multi-line responses return `OK <count>\n` followed by `<count>` pipe-delimited rows and `END\n`. Errors return `ERR [<category>] <message>\n`.
- **Commands:**
  - `PING` -> `OK PONG`
  - `REGISTER <username> <password> <BUYER|SELLER>` -> `OK <userId>|<role>`
  - `LOGIN <username> <password>` -> `OK <userId>|<username>|<role>|<balanceCents>`
  - `DEPOSIT <amountCents>` -> `OK <newBalanceCents>`
  - `LIST` -> `OK <count>\n<auctionId>|<seller>|<title>|<type>|<start>|<reserve>|<inc>|<curr>|<minNext>|<status>|<remSec>|<winner>|<bidCount>\n...\nEND`
  - `CREATE <ENGLISH|RESERVE>|<startCents>|<reserveCents>|<minIncCents>|<durationSec>|<title>|<description>` -> `OK <auctionId>`
  - `BID <auctionId> <amountCents>` -> `OK <bidId>|<amountCents>`
  - `HISTORY <auctionId>` -> `OK <count>\n<bidId>|<bidder>|<amountCents>|<timestamp>\n...\nEND`
  - `CLOSE_EXPIRED` -> `OK <closedCount>`
  - `POLL_EVENTS <sinceSeq>` -> `OK <count>\n<seq>|<type>|<entityId>|<summary>\n...\nEND`
  - `QUIT` -> `OK BYE`

## Linux GUI

The Linux desktop frontend is implemented in `gui/QtApp.cpp` using Qt Widgets. It consumes the same `UserManager`, `AuctionManager`, `DatabaseManager`, and domain models as the CLI and Win32 frontend. A `QTimer` refreshes auction snapshots and remaining-time displays; all auction mutations are sent through the existing managers rather than duplicating domain logic in the UI. The Windows-specific Win32 frontend remains separate.
