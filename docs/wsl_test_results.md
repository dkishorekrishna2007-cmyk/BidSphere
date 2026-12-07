# WSL2 / Linux Core Test Build

BidSphere provides `Makefile.wsl` for validating the platform-independent C++ core under WSL2/Linux.

## Dependencies

```bash
sudo apt update
sudo apt install -y build-essential make libsqlite3-dev libssl-dev
```

## Debug-style build and tests

```bash
make -f Makefile.wsl clean
make -f Makefile.wsl -j2 all
make -f Makefile.wsl test
```

## Release-style build and tests

```bash
make -f Makefile.wsl BUILD_DIR=build-wsl-release \
  CXXFLAGS='-std=c++17 -Wall -Wextra -Wpedantic -O2 -DNDEBUG -I.' -j2 test
```

## Verified in the packaging environment

- GNU C++ 14.2.0
- OpenSSL 3.5.7
- SQLite 3.46.1
- User compatibility tests: passed
- Core BidSphere tests: passed
- Release (`NDEBUG`) tests: passed
- Money/operator, templates/Rule-of-Five, streams/exceptions, auction lifecycle, persistence, corrupted-data handling, concurrent bidding, atomic credit/import, database failure atomicity, and EventBus listener lifetime: passed
- TCP integration: skipped because it is implemented with Windows Winsock2
- Native Win32 GUI: not built or tested under Linux

This verifies the portable core in the packaging environment. Run the commands above in the user's own WSL distribution to verify that machine's installed dependencies and filesystem.
