# BidSphere Test Plan & Verification

## Test targets

| Target | Purpose |
|---|---|
| `test_user` | Registration, duplicate-name validation, login, role lookup, hashed-password persistence, legacy import/export and next-ID recovery |
| `test_bidsphere` | Money/operator edge cases, templates, streams, auction lifecycle, SQLite reload, validation/exception paths, concurrent bidding, atomic credit updates, transaction rollback, listener lifetime and (on Windows) TCP integration |
| `bidsphere_gui.exe --smoke-test` | Win32 GUI startup/control smoke check; run on Windows |

## Failure-injection and concurrency coverage

`tests/test_bidsphere.cpp` includes the following additional checks:

- `testAtomicCreditOperationsAndImport()` races deposits against bids for one buyer and verifies the final balance/bid count in memory and after a database reload. It also uses a duplicate username to verify all-or-nothing bulk user import.
- `testDatabaseFailureAtomicity()` installs temporary SQLite triggers that force failures while creating an auction, depositing credits, placing a bid and closing an auction. After each failure it verifies that the in-memory objects and SQLite rows retain their pre-operation state.
- `testEventBusListenerLifetime()` blocks a listener callback while another thread removes the listener, then verifies removal waits until the callback completes.
- `testConcurrentBidding()` starts competing bid threads and verifies bid history contains only valid, monotonically increasing committed bids.
- `testTcpNetworkingAndDisconnections()` is compiled on Windows and exercises server/client commands and repeated short-lived client connections.

All tests use `tests/TestSupport.h` (`REQUIRE`) rather than `assert()`. The expression is evaluated in both Debug and Release builds, including builds defining `NDEBUG`.

## Windows build and test commands

From the project root in an MSYS2 UCRT64 terminal:

```powershell
mingw32-make clean
mingw32-make all
mingw32-make test
```

For CMake-based builds:

```powershell
cmake -S . -B build-cmake -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build-cmake --parallel
ctest --test-dir build-cmake --output-on-failure
```

Run a separate Release configuration to confirm test expressions remain active:

```powershell
cmake -S . -B build-release -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --parallel
ctest --test-dir build-release --output-on-failure
```

The GUI smoke test and Winsock TCP integration test require Windows. The password hasher uses Windows CNG (`bcrypt`) and must be tested with the real implementation on Windows. A non-Windows core-only test build may use a temporary test substitute for `PasswordHasher`; such a run verifies the auction/database/domain logic but **does not verify cryptographic hashing**.


## WSL2 / Linux core tests

The project also provides `Makefile.wsl`, which builds the platform-independent core and both test suites using SQLite3 and OpenSSL. This target excludes the Windows-only Winsock server/client and Win32 GUI. Password hashing is implemented with OpenSSL PBKDF2-HMAC-SHA256 on Linux and Windows CNG on Windows; both use the same stored hash format.

```bash
sudo apt update
sudo apt install -y build-essential make libsqlite3-dev libssl-dev
make -f Makefile.wsl clean
make -f Makefile.wsl -j2 all
make -f Makefile.wsl test
```

## Running the local CLI under WSL/Linux

The WSL makefile also builds `build-wsl/bidsphere_cli`, which starts the local SQLite-backed interactive CLI. It intentionally excludes the Windows-only Winsock TCP client mode and Win32 GUI. Start it with `./build-wsl/bidsphere_cli` from the project directory.
