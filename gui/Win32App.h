#ifndef WIN32_APP_H
#define WIN32_APP_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "../managers/AuctionManager.h"
#include "../managers/EventBus.h"
#include "../managers/UserManager.h"

#include <deque>
#include <memory>
#include <mutex>
#include <string>

namespace bidsphere
{

/**
 * Native Win32 GUI frame for BidSphere.
 * Subscribes to EventBus and safely marshals background events onto the UI thread
 * via PostMessageW, never touching Win32 controls from worker threads.
 */
class Win32App : public IEventListener
{
private:
    static constexpr UINT WM_BIDSPHERE_EVENT = WM_APP + 1;
    static constexpr UINT_PTR IDT_UI_REFRESH = 101;

    HINSTANCE hInstance_;
    HWND hwndMain_{nullptr};
    HFONT uiFont_{nullptr};
    HFONT titleFont_{nullptr};

    UserManager& userManager_;
    AuctionManager& auctionManager_;
    EventBus& eventBus_;

    std::shared_ptr<User> currentUser_;
    int selectedAuctionId_{0};
    bool filterOpenOnly_{false};
    bool suppressSelectionNotify_{false};

    mutable std::mutex pendingEventsMutex_;
    std::deque<AuctionEvent> pendingEvents_;

    // Menu & control IDs
    enum ControlId : int
    {
        IDM_FILE_REFRESH = 1001,
        IDM_FILE_EXPORT_USERS,
        IDM_FILE_LOGOUT,
        IDM_FILE_EXIT,
        IDM_VIEW_ALL,
        IDM_VIEW_OPEN,
        IDM_VIEW_AUDIT,
        IDM_HELP_ABOUT,

        IDC_AUTH_USERNAME = 2001,
        IDC_AUTH_PASSWORD,
        IDC_AUTH_ROLE,
        IDC_AUTH_LOGIN_BTN,
        IDC_AUTH_REGISTER_BTN,
        IDC_AUTH_STATUS,

        IDC_DASH_BANNER = 3001,
        IDC_DASH_DEPOSIT_BTN,
        IDC_DASH_FILTER_COMBO,
        IDC_DASH_REFRESH_BTN,
        IDC_DASH_LOGOUT_BTN,
        IDC_LIST_AUCTIONS,
        IDC_EDIT_DETAILS,
        IDC_LIST_BIDS,
        IDC_EDIT_BID_AMOUNT,
        IDC_BTN_PLACE_BID,
        IDC_EDIT_CREATE_TITLE,
        IDC_EDIT_CREATE_DESC,
        IDC_COMBO_CREATE_TYPE,
        IDC_EDIT_CREATE_START,
        IDC_EDIT_CREATE_RESERVE,
        IDC_EDIT_CREATE_INC,
        IDC_EDIT_CREATE_DUR,
        IDC_BTN_CREATE_AUCTION,
        IDC_BTN_CLOSE_AUCTION,
        IDC_STATUS_BAR
    };

    // Auth controls
    HWND hLblAuthHeader_{nullptr};
    HWND hLblUser_{nullptr};
    HWND hEditUsername_{nullptr};
    HWND hLblPass_{nullptr};
    HWND hEditPassword_{nullptr};
    HWND hLblRole_{nullptr};
    HWND hComboRole_{nullptr};
    HWND hBtnLogin_{nullptr};
    HWND hBtnRegister_{nullptr};
    HWND hLblAuthStatus_{nullptr};

    // Dashboard controls
    HWND hLblBanner_{nullptr};
    HWND hBtnDeposit_{nullptr};
    HWND hComboFilter_{nullptr};
    HWND hBtnRefresh_{nullptr};
    HWND hBtnLogout_{nullptr};
    HWND hListAuctions_{nullptr};
    HWND hEditDetails_{nullptr};
    HWND hListBids_{nullptr};
    HWND hLblBidAmt_{nullptr};
    HWND hEditBidAmount_{nullptr};
    HWND hBtnPlaceBid_{nullptr};

    HWND hLblCreateHdr_{nullptr};
    HWND hLblCreateTitle_{nullptr};
    HWND hEditCreateTitle_{nullptr};
    HWND hLblCreateDesc_{nullptr};
    HWND hEditCreateDesc_{nullptr};
    HWND hLblCreateType_{nullptr};
    HWND hComboCreateType_{nullptr};
    HWND hLblCreateStart_{nullptr};
    HWND hEditCreateStart_{nullptr};
    HWND hLblCreateReserve_{nullptr};
    HWND hEditCreateReserve_{nullptr};
    HWND hLblCreateInc_{nullptr};
    HWND hEditCreateInc_{nullptr};
    HWND hLblCreateDur_{nullptr};
    HWND hEditCreateDur_{nullptr};
    HWND hBtnCreateAuction_{nullptr};
    HWND hBtnCloseAuction_{nullptr};
    HWND hStatusBar_{nullptr};

    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT handleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    void createMenus();
    void createControls();
    void layoutControls(int width, int height);
    void updateModeVisibility();

    void handleLogin();
    void handleRegister();
    void handleLogout();
    void handleDeposit();
    void handlePlaceBid();
    void handleCreateAuction();
    void handleCloseSelectedAuction();
    void handleExportUsers();
    void handleShowAuditLog();

    void refreshDashboard();
    void refreshAuctionList();
    void refreshSelectedAuctionDetails();
    void setStatusText(const std::string& text);

    static std::wstring toWide(const std::string& utf8);
    static std::string toUtf8(const std::wstring& wide);
    std::string getControlText(HWND hwnd) const;
    void setControlText(HWND hwnd, const std::string& text);

public:
    Win32App(HINSTANCE hInstance,
             UserManager& userManager,
             AuctionManager& auctionManager,
             EventBus& eventBus);
    ~Win32App() noexcept override;

    bool createMainWindow(int nCmdShow);
    int runMessageLoop();
    HWND getMainHwnd() const noexcept;

    // IEventListener (called from background/engine threads)
    void onAuctionEvent(const AuctionEvent& event) override;
};

} // namespace bidsphere

#endif
