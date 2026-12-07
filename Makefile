CXX := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -O2 -I. -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -DNOMINMAX
CORE_LIBS := -lsqlite3 -lbcrypt -lws2_32
GUI_LIBS := -lcomctl32 -lgdi32 -luser32

BUILD_DIR := build

CORE_SRCS := \
	database/PasswordHasher.cpp \
	database/DatabaseManager.cpp \
	models/Money.cpp \
	models/AuditBuffer.cpp \
	models/User.cpp \
	models/Bid.cpp \
	models/BidHistory.cpp \
	models/Auction.cpp \
	models/AuctionCatalog.cpp \
	models/AuctionAuditor.cpp \
	managers/UserManager.cpp \
	managers/AuctionManager.cpp \
	network/AuctionServer.cpp \
	network/AuctionClient.cpp

CORE_OBJS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(CORE_SRCS))

.PHONY: all clean test dirs

all: dirs \
	$(BUILD_DIR)/bidsphere_cli.exe \
	$(BUILD_DIR)/bidsphere_server.exe \
	$(BUILD_DIR)/bidsphere_gui.exe \
	$(BUILD_DIR)/test_user.exe \
	$(BUILD_DIR)/test_bidsphere.exe

dirs:
	@if not exist "$(BUILD_DIR)" mkdir "$(BUILD_DIR)"
	@if not exist "$(BUILD_DIR)\database" mkdir "$(BUILD_DIR)\database"
	@if not exist "$(BUILD_DIR)\models" mkdir "$(BUILD_DIR)\models"
	@if not exist "$(BUILD_DIR)\managers" mkdir "$(BUILD_DIR)\managers"
	@if not exist "$(BUILD_DIR)\network" mkdir "$(BUILD_DIR)\network"
	@if not exist "$(BUILD_DIR)\gui" mkdir "$(BUILD_DIR)\gui"
	@if not exist "$(BUILD_DIR)\src" mkdir "$(BUILD_DIR)\src"
	@if not exist "$(BUILD_DIR)\tests" mkdir "$(BUILD_DIR)\tests"

$(BUILD_DIR)/%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/bidsphere_cli.exe: $(CORE_OBJS) src/main_cli.cpp
	$(CXX) $(CXXFLAGS) src/main_cli.cpp $(CORE_OBJS) $(CORE_LIBS) -o $@

$(BUILD_DIR)/bidsphere_server.exe: $(CORE_OBJS) network/server_main.cpp
	$(CXX) $(CXXFLAGS) network/server_main.cpp $(CORE_OBJS) $(CORE_LIBS) -o $@

$(BUILD_DIR)/bidsphere_gui.exe: $(CORE_OBJS) gui/Win32App.cpp gui/main_gui.cpp
	$(CXX) $(CXXFLAGS) -municode -mwindows gui/Win32App.cpp gui/main_gui.cpp $(CORE_OBJS) $(CORE_LIBS) $(GUI_LIBS) -o $@

$(BUILD_DIR)/test_user.exe: $(CORE_OBJS) tests/test_user.cpp
	$(CXX) $(CXXFLAGS) tests/test_user.cpp $(CORE_OBJS) $(CORE_LIBS) -o $@

$(BUILD_DIR)/test_bidsphere.exe: $(CORE_OBJS) tests/test_bidsphere.cpp
	$(CXX) $(CXXFLAGS) tests/test_bidsphere.cpp $(CORE_OBJS) $(CORE_LIBS) -o $@

test: all
	.\$(BUILD_DIR)\test_user.exe
	.\$(BUILD_DIR)\test_bidsphere.exe
	.\$(BUILD_DIR)\bidsphere_gui.exe --smoke-test

clean:
	@if exist "$(BUILD_DIR)" rmdir /s /q "$(BUILD_DIR)"
