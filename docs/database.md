# BidSphere Database Design & Persistence

## 1. Engine & Connectivity

- **Database Engine:** SQLite3 (`sqlite3.h`, `libsqlite3`)
- **Wrapper Class:** `bidsphere::DatabaseManager` ([database/DatabaseManager.h](file:///c:/Users/dkish/Downloads/BidSphere/database/DatabaseManager.h))
- **RAII Resource Management:**
  - `DatabaseManager` opens `sqlite3*` in its constructor (with `SQLITE_OPEN_FULLMUTEX` and 3000 ms busy timeout) and closes it in `~DatabaseManager() noexcept`.
  - `DatabaseManager::Statement` wraps `sqlite3_stmt*` (`sqlite3_prepare_v2`, typed `sqlite3_bind_*`, `sqlite3_step`, and `sqlite3_finalize` in destructor).
  - `DatabaseManager::Transaction` wraps `BEGIN IMMEDIATE;` / `COMMIT;` with automatic `ROLLBACK;` in `~Transaction() noexcept` if an exception occurs before `commit()`.
- **Pragmas:** `PRAGMA foreign_keys = ON;` and `PRAGMA journal_mode = WAL;` (for file-backed databases).

---

## 2. Relational Schema

### `users`
| Column | Type | Constraints | Description |
|---|---|---|---|
| `id` | `INTEGER` | `PRIMARY KEY` | Sequential user ID (`1001+`) |
| `username` | `TEXT` | `NOT NULL UNIQUE` | Unique login name |
| `password_hash` | `TEXT` | `NOT NULL` | `pbkdf2_sha256$<iter>$<saltHex>$<hashHex>` |
| `role` | `TEXT` | `NOT NULL CHECK(role IN ('BUYER', 'SELLER'))` | Account role |
| `balance_cents` | `INTEGER` | `NOT NULL DEFAULT 0` | Simulated buyer credits (minor units) |
| `stat_count` | `INTEGER` | `NOT NULL DEFAULT 0` | Bids placed (Buyer) or listings created (Seller) |
| `sales_cents` | `INTEGER` | `NOT NULL DEFAULT 0` | Total simulated settled sales (Seller) |
| `created_at` | `INTEGER` | `NOT NULL` | Unix epoch seconds |

### `auctions`
| Column | Type | Constraints | Description |
|---|---|---|---|
| `id` | `INTEGER` | `PRIMARY KEY` | Auction ID |
| `seller_id` | `INTEGER` | `NOT NULL REFERENCES users(id)` | Owning seller |
| `title` | `TEXT` | `NOT NULL` | Listing title |
| `description` | `TEXT` | `NOT NULL` | Item description |
| `type` | `TEXT` | `NOT NULL CHECK(type IN ('ENGLISH', 'RESERVE'))` | Polymorphic auction type |
| `starting_price_cents` | `INTEGER` | `NOT NULL CHECK(starting_price_cents > 0)` | Initial minimum bid |
| `reserve_price_cents` | `INTEGER` | `NOT NULL DEFAULT 0 CHECK(reserve_price_cents >= 0)` | Reserve threshold (0 for English) |
| `min_increment_cents` | `INTEGER` | `NOT NULL CHECK(min_increment_cents > 0)` | Minimum bid step |
| `current_price_cents` | `INTEGER` | `NOT NULL CHECK(current_price_cents > 0)` | Current highest price or starting price |
| `status` | `TEXT` | `NOT NULL CHECK(status IN ('OPEN', 'CLOSED'))` | Lifecycle status |
| `winner_id` | `INTEGER` | `REFERENCES users(id)` (nullable) | Winning buyer ID if settled |
| `start_time` | `INTEGER` | `NOT NULL` | Unix epoch seconds |
| `end_time` | `INTEGER` | `NOT NULL` | Expiration Unix epoch seconds |

### `bids`
| Column | Type | Constraints | Description |
|---|---|---|---|
| `id` | `INTEGER` | `PRIMARY KEY` | Bid ID |
| `auction_id` | `INTEGER` | `NOT NULL REFERENCES auctions(id) ON DELETE CASCADE` | Target auction |
| `bidder_id` | `INTEGER` | `NOT NULL REFERENCES users(id)` | Bidding buyer |
| `amount_cents` | `INTEGER` | `NOT NULL CHECK(amount_cents > 0)` | Bid amount in minor units |
| `created_at` | `INTEGER` | `NOT NULL` | Bid timestamp (Unix epoch seconds) |

### Indexes
- `idx_users_username` on `users(username)`
- `idx_auctions_status_end` on `auctions(status, end_time)`
- `idx_auctions_seller` on `auctions(seller_id)`
- `idx_bids_auction_amount` on `bids(auction_id, amount_cents DESC)`

---

## 3. Persistence & Backward-Compatible Flat-File Migration

1. **Startup Reload:** `UserManager::loadFromDatabase()` loads all `users` rows into `Repository<int, User>`. `AuctionManager::loadFromDatabase()` loads all `auctions`, instantiating `EnglishAuction` or `ReserveAuction`, and replays historical `bids` in ascending `id` order via `Auction::restoreHistoricalBid()`.
2. **Atomic Bid & Escrow Commit:** `DatabaseManager::recordBidAndUpdateAuction()` inserts into `bids`, updates `auctions.current_price_cents`, deducts the bidder's escrowed `balance_cents` (incrementing `stat_count`), and refunds any outbid previous leader's `balance_cents` inside a single `BEGIN IMMEDIATE` transaction.
3. **Atomic Closure & Settlement:** `DatabaseManager::updateAuctionClosure()` updates `auctions.status`, `auctions.winner_id`, `auctions.current_price_cents`, credits the seller's `sales_cents` (if won), or refunds the escrowed highest bid if a reserve auction closed unmet, all inside one transaction.
4. **Flat-File Export/Import (`UserManager::saveUsers` / `loadUsers`):** Preserves the pipe-delimited `users.txt` workflow while never writing plaintext passwords; legacy 4-field lines containing plaintext passwords are automatically hashed with PBKDF2-HMAC-SHA256 during import.


## 4. Transaction Failure Handling & Shared-State Consistency

- **Auction creation:** `DatabaseManager::insertAuctionAndUpdateSeller()` inserts the auction and updates the seller listing counter in one SQLite transaction. `AuctionManager::createAuction()` stages the auction in its repository while holding the auction-manager mutex, removes that staged entry if the transaction fails, and changes the in-memory seller counter only after commit.
- **Bid placement:** `DatabaseManager::recordBidAndUpdateAuction()` writes the bid, current auction price, new bidder state and any previous-leader refund in one transaction. `AuctionManager::placeBid()` stages a copy of bid history and snapshots the affected account state; if persistence fails it restores the buyer balances and bid counter and leaves the auction history/price unchanged.
- **Auction closure:** `DatabaseManager::updateAuctionClosure()` writes the closed status/winner and the associated seller-sale update or reserve-failure refund in one transaction. `AuctionManager::closeAuctionUnlocked()` snapshots the auction and affected user state and restores that snapshot if the SQLite transaction fails.
- **Deposits:** `UserManager::depositBuyerCredits()` holds the buyer's shared state mutex while it applies the deposit and persists the row. A failed write restores the old in-memory balance.
- **Bulk flat-file import:** `DatabaseManager::insertUsersAtomically()` locks supplied user objects in a deterministic ID order before taking the database mutex, then inserts all new users from a single import in one transaction. A conflict or invalid row rolls back the complete batch rather than leaving a partial import.
- **Shared mutable account state:** `User::stateMutex_` is the common lock used by user getters/mutators, the auction and user managers, and database persistence for mutable buyer/seller values. Auction operations that touch two buyers acquire both user locks with `std::lock` before writing.

The full test suite includes SQLite trigger-based failure injection in `testDatabaseFailureAtomicity()`. It deliberately forces seller/buyer update failures and checks that both in-memory and database state remain unchanged. The same suite includes concurrent bidding/deposit tests and atomic bulk-import rollback tests.
