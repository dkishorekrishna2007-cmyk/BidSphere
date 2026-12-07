# BidSphere Linux Desktop GUI

BidSphere now includes a cross-platform Qt Widgets desktop interface for Linux. The existing native Win32 interface remains available for Windows builds, and the CLI remains available on both platforms.

## Ubuntu / VirtualBox prerequisites

```bash
sudo apt update
sudo apt install -y build-essential make pkg-config libsqlite3-dev libssl-dev qtbase5-dev
```

The Makefile detects either `Qt6Widgets` or `Qt5Widgets` using `pkg-config`.

## Build

From the `BidSphere` project directory:

```bash
make -f Makefile.wsl clean
make -f Makefile.wsl -j2 all
```

If only the GUI is needed:

```bash
make -f Makefile.wsl gui
```

## Run

```bash
./build-wsl/bidsphere_gui
```

The GUI opens `bidsphere.db` in its current working directory. Run it from the project root so the database is kept alongside the project. The app supports registration, login, role-specific buyer/seller dashboards, auction browsing, seller auction creation, buyer simulated-credit deposits, bidding, bid history, audit reports and automatic auction expiry through the existing auction engine.

## VirtualBox display note

Run this from the Ubuntu desktop terminal in the graphical session. Do not use a headless SSH terminal unless X11 forwarding is configured. If Qt reports that the `xcb` platform plugin cannot load, install the missing Ubuntu Qt/XCB runtime dependencies reported by the error; do not set `QT_QPA_PLATFORM=offscreen` for normal GUI use.
