# Independent Review Fixes

This document records the corrective pass applied after the initial BidSphere implementation.

## Correctness and consistency fixes

1. **Auction closure rollback:** `AuctionManager::closeAuctionUnlocked()` stages settlement values, updates SQLite transactionally, and restores the previous in-memory auction/user state if persistence fails.
2. **Shared account synchronization:** `User::stateMutex_` protects mutable Buyer/Seller balances and statistics. User getters/mutators, manager operations and persistence use the same per-user lock.
3. **Atomic auction creation:** The auction row and seller listing counter are committed by `DatabaseManager::insertAuctionAndUpdateSeller()` in one transaction. The staged in-memory auction is removed if the transaction fails.
4. **Deposit rollback:** `UserManager::depositBuyerCredits()` restores the previous balance when the database update fails.
5. **Bid rollback:** Bidder balance, previous-leader refund and bid count are restored after a failed database commit; bid history and current price are staged until persistence succeeds.
6. **Audit snapshots:** `AuctionManager::getAuditReport()` returns formatted text instead of exposing a mutable auditor reference.
7. **EventBus lifetime safety:** Subscription slots track callbacks in flight. Unsubscribe/remove waits for active invocations; observer exceptions are isolated from already-committed application operations.
8. **Client-worker cleanup:** The TCP accept loop periodically joins completed worker threads. Shutdown joins the remaining workers.
9. **Release-safe tests:** Tests use the always-active `REQUIRE` helper and no longer depend on side effects inside `assert()`.
10. **Numeric and credential validation:** `Money` handles the signed 64-bit minimum safely when parsing/formatting and guards multiplication overflow. Stored PBKDF2 parameters are bounded and the salt/hash lengths are checked before verification.
11. **Atomic user import:** `insertUsersAtomically()` inserts the imported batch in one SQLite transaction and acquires user-state locks in a deterministic order before taking the database mutex.

## Added verification

- `testDatabaseFailureAtomicity()` forces SQLite write failures during auction creation, deposit, bid placement and auction closure, then verifies rollback in memory and in SQLite.
- `testAtomicCreditOperationsAndImport()` checks concurrent deposits/bids and rollback of a duplicate-user import batch.
- `testEventBusListenerLifetime()` checks that listener removal waits for an in-flight callback and that an observer exception does not block later subscribers.
- Existing user, auction lifecycle, money, template, streams, exception, persistence and concurrent-bidding tests remain in place.

## Verification boundaries

The source was syntax-checked with C++17 warning flags. The platform-independent user and auction/database tests passed in Debug and Release (`-DNDEBUG`) builds in the Linux review environment.

That local core-test run used a temporary, uncommitted `PasswordHasher` test substitute because the production implementation depends on Windows CNG (`bcrypt`). Therefore those runs **do not verify PBKDF2 correctness**. The Winsock integration test was skipped on Linux, and the Win32 GUI, production password hasher, Windows server/client and complete Windows executable build still need to be built and exercised on the intended Windows/MSYS2 UCRT64 machine.

No Windows security policy was disabled or bypassed.
