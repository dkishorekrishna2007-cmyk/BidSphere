# BidSphere — C++17 Online Auction Platform

BidSphere is a modular C++17 online auction platform built with SQLite3 persistence, salted PBKDF2-HMAC-SHA256 authentication, a multithreaded background auction-closure engine, a Winsock2 localhost TCP client-server protocol, a console CLI, and a native Win32 desktop GUI.

> **Simulation Notice:** All balances, deposits, bids, and settled sales inside BidSphere use **simulated in-memory/database credits only**. BidSphere does not process real payments or represent real financial transactions.

> **Security Notice:** The TCP server (`bidsphere_server.exe`) binds to `127.0.0.1` (localhost) by default and uses an unencrypted prototype framing protocol. Do not expose it on public networks without TLS transport security and signed session authentication.

---

## Technology Stack

- **Language:** C++17 (`-std=c++17`)
- **Compiler & Build Tools:** MSYS2 UCRT64 `g++` (GCC), `mingw32-make`, CMake (`CMakeLists.txt`)
- **Database:** SQLite3 (`sqlite3.h`, `-lsqlite3`)
- **Password Hashing:** Windows CNG PBKDF2-HMAC-SHA256 (`bcrypt.h`, `-lbcrypt`)
- **Networking:** Winsock2 TCP (`winsock2.h`, `ws2tcpip.h`, `-lws2_32`)
- **Desktop GUI:** Native Win32 API & Common Controls (`windows.h`, `commctrl.h`, `-lcomctl32 -lgdi32 -luser32`)

---

## Features

- **User Management & Security:** Buyer and Seller registration/login, unique ID assignment (`1001+`), duplicate username validation, PBKDF2-HMAC-SHA256 salted password hashing, and backward-compatible pipe-delimited flat-file import/export.
- **Role-Based Capabilities:**
  - **Buyers:** Browse auctions, track bid history, manage simulated credits, and place bids.
  - **Sellers:** Create English and Reserve auctions, monitor incoming bids, close listings, and track simulated sales.
- **Auction Types:**
  - **English Auction (`EnglishAuction`):** Ascending-price auction where the highest bidder wins upon closure.
  - **Reserve Auction (`ReserveAuction`):** Ascending-price auction where a winner is declared only if the highest bid meets or exceeds the seller's reserve price.
- **Exact Monetary Arithmetic:** `Money` value type backed by 64-bit integer minor units (cents), preventing floating-point rounding bugs.
- **Multithreaded Engine:** Thread-safe bid validation/commit, per-user state synchronization, database transaction rollback, and a background timer worker that automatically closes expired auctions and settles winners. Concurrent deposits, bids, refunds and settlement share the same per-user lock.
- **Event-Driven Updates:** Thread-safe `EventBus` subscriptions. Unsubscription waits for in-flight callbacks, protecting listener lifetimes; the Win32 GUI marshals updates with `PostMessageW`.
- **Multiple Interfaces:** Native Win32 GUI (`bidsphere_gui.exe`), interactive CLI (`bidsphere_cli.exe` in local or `--connect` TCP client mode), and standalone TCP server (`bidsphere_server.exe`). The server periodically joins completed client workers to avoid retaining finished thread handles indefinitely.

---

## Project Structure

```text
BidSphere/
├── CMakeLists.txt
├── Makefile
├── README.md
├── database/
│   ├── DatabaseManager.h / .cpp
│   └── PasswordHasher.h / .cpp
├── docs/
│   ├── architecture.md
│   ├── database.md
│   ├── oop_mapping.md
│   ├── review_fixes.md
│   ├── testing.md
│   └── user_guide.md
├── exceptions/
│   └── BidSphereException.h
├── gui/
│   ├── Win32App.h / .cpp
│   └── main_gui.cpp
├── managers/
│   ├── AuctionManager.h / .cpp
│   ├── EventBus.h
│   └── UserManager.h / .cpp
├── models/
│   ├── Auction.h / .cpp
│   ├── AuctionAuditor.h / .cpp
│   ├── AuctionCatalog.h / .cpp
│   ├── AuctionTimer.h
│   ├── AuditBuffer.h / .cpp
│   ├── Bid.h / .cpp
│   ├── BidHistory.h / .cpp
│   ├── Money.h / .cpp
│   └── User.h / .cpp
├── network/
│   ├── AuctionClient.h / .cpp
│   ├── AuctionServer.h / .cpp
│   ├── Protocol.h
│   └── server_main.cpp
├── src/
│   └── main_cli.cpp
├── templates/
│   ├── Algorithms.h
│   ├── NonCopyable.h
│   └── Repository.h
├── tests/
│   ├── TestSupport.h
│   ├── test_bidsphere.cpp
│   └── test_user.cpp
└── utils/
    └── StreamFormat.h
```

---

## Installation & Dependencies (Windows / MSYS2 UCRT64)

Required MSYS2 UCRT64 packages:
- `mingw-w64-ucrt-x86_64-gcc`
- `mingw-w64-ucrt-x86_64-make`
- `mingw-w64-ucrt-x86_64-sqlite3`
- Windows SDK / MinGW system libraries (`bcrypt`, `ws2_32`, `comctl32`, `gdi32`, `user32`)

---

## Build & Run Instructions

> **Prototype Note:** The original single-folder prototype files inside `BidSphere/` (`User.h`, `User.cpp`, `UserManger.h`, `UserManger.cpp`, `test_user.cpp`) were left intact to avoid deleting existing files; all active refactored modules live at the workspace root (`models/`, `managers/`, `tests/`, etc.) with the `UserManger` -> `UserManager` naming mismatch resolved.

The automated tests use an always-active `REQUIRE` helper rather than `assert`, so expressions are still evaluated in Release builds. The full Windows test target includes Winsock integration tests.

### Using `mingw32-make` (recommended for MSYS2 UCRT64)

```powershell
# Build all targets (CLI, Server, GUI, and Test Suites)
mingw32-make all

# Run all automated tests and GUI smoke check
mingw32-make test
```

### Using `CMake` (when installed)

```powershell
cmake -B build-cmake -G "MinGW Makefiles"
cmake --build build-cmake
ctest --test-dir build-cmake --output-on-failure
```

### Running the Applications

- **Win32 Desktop GUI:**
  ```powershell
  .\build\bidsphere_gui.exe
  ```
  *(Note: On a fresh database `bidsphere.db`, two demo accounts are seeded automatically: `seller1` / `pass123` and `buyer1` / `pass123`.)*
- **Interactive CLI (Local Mode):**
  ```powershell
  .\build\bidsphere_cli.exe
  ```
- **Local TCP Server + Remote TCP CLI Client:**
  ```powershell
  # Terminal 1: Start localhost TCP server on port 8080
  .\build\bidsphere_server.exe 8080 bidsphere.db

  # Terminal 2: Connect CLI client
  .\build\bidsphere_cli.exe --connect 127.0.0.1 8080
  ```

---

## Documentation Index

- [Architecture & Protocols](docs/architecture.md)
- [Database Schema & Persistence](docs/database.md)
- [OOP Syllabus Concept Mapping](docs/oop_mapping.md)
- [Independent Review Fixes](docs/review_fixes.md)
- [Test Plan & Verification](docs/testing.md)
- [User Guide](docs/user_guide.md)


## WSL2 / Linux core testing

The native Win32 GUI and Winsock2 server/client are Windows-only. On WSL2, use the separate `Makefile.wsl` target to build and run the portable core test suites (user management, auction/domain logic, SQLite persistence, concurrency and password hashing). The WSL build uses OpenSSL's PBKDF2-HMAC-SHA256 and secure random generator; it uses the same `pbkdf2_sha256$...` credential format as the Windows CNG implementation.

Install dependencies in Ubuntu/WSL2:

```bash
sudo apt update
sudo apt install -y build-essential make libsqlite3-dev libssl-dev
```

From the project root:

```bash
make -f Makefile.wsl clean
make -f Makefile.wsl -j2 all
make -f Makefile.wsl test
```

The WSL test build deliberately excludes the Win32 GUI and Winsock integration test. Those remain to be built and tested on Windows.

### WSL / Linux local CLI

The WSL makefile builds the portable local-mode CLI in addition to the automated tests. The Win32 GUI and Winsock server/client remain Windows-only.

```bash
sudo apt update
sudo apt install -y build-essential make libsqlite3-dev libssl-dev
make -f Makefile.wsl clean
make -f Makefile.wsl -j2 all
make -f Makefile.wsl test
./build-wsl/bidsphere_cli
```

On Linux, `bidsphere_cli` runs in local SQLite mode. TCP client mode is currently available only in the Windows build.

## Linux desktop GUI (Ubuntu / VirtualBox)

A cross-platform Qt Widgets desktop client is available in `gui/QtApp.cpp`. The existing Win32 GUI is retained for Windows. On Ubuntu, install `qtbase5-dev` (or Qt 6 Widgets development packages), then build and launch:

```bash
sudo apt update
sudo apt install -y build-essential make pkg-config libsqlite3-dev libssl-dev qtbase5-dev
make -f Makefile.wsl -j2 all
./build-wsl/bidsphere_gui
```

See [`docs/linux_gui.md`](docs/linux_gui.md) for details.
