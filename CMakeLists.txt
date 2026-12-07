cmake_minimum_required(VERSION 3.16)
project(BidSphere LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (MINGW OR MSVC)
    add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()

set(BIDSPHERE_CORE_SOURCES
    database/PasswordHasher.cpp
    database/DatabaseManager.cpp
    models/Money.cpp
    models/AuditBuffer.cpp
    models/User.cpp
    models/Bid.cpp
    models/BidHistory.cpp
    models/Auction.cpp
    models/AuctionCatalog.cpp
    models/AuctionAuditor.cpp
    managers/UserManager.cpp
    managers/AuctionManager.cpp
    network/AuctionServer.cpp
    network/AuctionClient.cpp
)

add_library(bidsphere_core STATIC ${BIDSPHERE_CORE_SOURCES})
target_include_directories(bidsphere_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

if (MINGW)
    target_compile_options(bidsphere_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

target_link_libraries(bidsphere_core PUBLIC sqlite3 bcrypt ws2_32)

# Console CLI application (local mode + TCP client mode)
add_executable(bidsphere_cli src/main_cli.cpp)
target_link_libraries(bidsphere_cli PRIVATE bidsphere_core)

# Standalone localhost TCP Auction Server
add_executable(bidsphere_server network/server_main.cpp)
target_link_libraries(bidsphere_server PRIVATE bidsphere_core)

# Native Win32 GUI Application
add_executable(bidsphere_gui WIN32 gui/main_gui.cpp gui/Win32App.cpp)
target_link_libraries(bidsphere_gui PRIVATE bidsphere_core comctl32 gdi32 user32)
if (MINGW)
    target_link_options(bidsphere_gui PRIVATE -municode)
endif()

# Automated Test Suites
enable_testing()

add_executable(test_user tests/test_user.cpp)
target_link_libraries(test_user PRIVATE bidsphere_core)
add_test(NAME UserLegacyAndCompatTest COMMAND test_user)

add_executable(test_bidsphere tests/test_bidsphere.cpp)
target_link_libraries(test_bidsphere PRIVATE bidsphere_core)
add_test(NAME BidSphereFullSuite COMMAND test_bidsphere)
