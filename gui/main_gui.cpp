#include "Win32App.h"
#include "../database/DatabaseManager.h"
#include "../managers/AuctionManager.h"
#include "../managers/EventBus.h"
#include "../managers/UserManager.h"

#include <cstring>
#include <iostream>

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR pCmdLine, int nCmdShow)
{
    bool smokeTest = (pCmdLine != nullptr && std::wcsstr(pCmdLine, L"--smoke-test") != nullptr);

    try
    {
        std::string dbPath = smokeTest ? ":memory:" : "bidsphere.db";
        bidsphere::DatabaseManager db(dbPath);
        bidsphere::EventBus eventBus;
        bidsphere::UserManager userManager(&db);
        bidsphere::AuctionManager auctionManager(userManager, eventBus, &db);
        auctionManager.startTimer(250);

        // Seed demo accounts on an empty database for immediate GUI exploration
        if (userManager.getAllUsers().empty())
        {
            userManager.registerUser("seller1", "pass123", bidsphere::Role::SELLER);
            userManager.registerUser("buyer1", "pass123", bidsphere::Role::BUYER);
        }

        bidsphere::Win32App app(hInstance, userManager, auctionManager, eventBus);
        if (!app.createMainWindow(smokeTest ? SW_HIDE : nCmdShow))
        {
            return 1;
        }

        if (smokeTest)
        {
            // Verify event marshaling + clean WM_CLOSE lifecycle without hanging
            eventBus.publish(bidsphere::AuctionEvent{
                bidsphere::EventType::AUCTION_CREATED, 1, "GUI smoke event"});
            PostMessageW(app.getMainHwnd(), WM_CLOSE, 0, 0);
        }

        int code = app.runMessageLoop();
        auctionManager.stopTimer();
        return code;
    }
    catch (const std::exception& ex)
    {
        MessageBoxA(nullptr, ex.what(), "BidSphere Fatal Error", MB_ICONERROR);
        return 1;
    }
}
