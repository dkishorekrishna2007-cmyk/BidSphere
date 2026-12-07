#include "Win32App.h"
#include "../exceptions/BidSphereException.h"
#include "../models/Money.h"

#include <commctrl.h>

#include <sstream>
#include <vector>

namespace bidsphere
{

namespace
{
const wchar_t* kWindowClassName = L"BidSphereMainWindowClass";
}

Win32App::Win32App(HINSTANCE hInstance,
                   UserManager& userManager,
                   AuctionManager& auctionManager,
                   EventBus& eventBus)
    : hInstance_(hInstance),
      userManager_(userManager),
      auctionManager_(auctionManager),
      eventBus_(eventBus)
{
    this->eventBus_.addListener(this);
}

Win32App::~Win32App() noexcept
{
    this->eventBus_.removeListener(this);
    if (this->uiFont_)
    {
        DeleteObject(this->uiFont_);
    }
    if (this->titleFont_)
    {
        DeleteObject(this->titleFont_);
    }
}

std::wstring Win32App::toWide(const std::string& utf8)
{
    if (utf8.empty())
    {
        return L"";
    }
    int len = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
    if (len <= 0)
    {
        return std::wstring(utf8.begin(), utf8.end());
    }
    std::wstring out(static_cast<std::size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, out.data(), len);
    if (!out.empty() && out.back() == L'\0')
    {
        out.pop_back();
    }
    return out;
}

std::string Win32App::toUtf8(const std::wstring& wide)
{
    if (wide.empty())
    {
        return "";
    }
    int len = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (len <= 0)
    {
        return "";
    }
    std::string out(static_cast<std::size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), -1, out.data(), len, nullptr, nullptr);
    if (!out.empty() && out.back() == '\0')
    {
        out.pop_back();
    }
    return out;
}

std::string Win32App::getControlText(HWND hwnd) const
{
    int len = GetWindowTextLengthW(hwnd);
    if (len <= 0)
    {
        return "";
    }
    std::wstring buf(static_cast<std::size_t>(len + 1), L'\0');
    GetWindowTextW(hwnd, buf.data(), len + 1);
    buf.resize(static_cast<std::size_t>(len));
    return toUtf8(buf);
}

void Win32App::setControlText(HWND hwnd, const std::string& text)
{
    std::wstring w = toWide(text);
    SetWindowTextW(hwnd, w.c_str());
}

void Win32App::setStatusText(const std::string& text)
{
    if (this->hStatusBar_)
    {
        std::wstring w = toWide(text);
        SendMessageW(this->hStatusBar_, SB_SETTEXTW, 0, reinterpret_cast<LPARAM>(w.c_str()));
    }
}

void Win32App::onAuctionEvent(const AuctionEvent& event)
{
    {
        std::lock_guard<std::mutex> lock(this->pendingEventsMutex_);
        this->pendingEvents_.push_back(event);
    }
    if (this->hwndMain_)
    {
        PostMessageW(this->hwndMain_, WM_BIDSPHERE_EVENT, 0, 0);
    }
}

bool Win32App::createMainWindow(int nCmdShow)
{
    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES;
    InitCommonControlsEx(&icc);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = Win32App::WindowProc;
    wc.hInstance = this->hInstance_;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = kWindowClassName;

    RegisterClassExW(&wc);

    this->hwndMain_ = CreateWindowExW(
        0,
        kWindowClassName,
        L"BidSphere - Online Auction Platform (Simulated Credits)",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1120, 720,
        nullptr,
        nullptr,
        this->hInstance_,
        this);

    if (!this->hwndMain_)
    {
        return false;
    }

    ShowWindow(this->hwndMain_, nCmdShow);
    UpdateWindow(this->hwndMain_);
    return true;
}

int Win32App::runMessageLoop()
{
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        if (!IsDialogMessageW(this->hwndMain_, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return static_cast<int>(msg.wParam);
}

HWND Win32App::getMainHwnd() const noexcept
{
    return this->hwndMain_;
}

LRESULT CALLBACK Win32App::WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    Win32App* self = nullptr;
    if (msg == WM_NCCREATE)
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<Win32App*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwndMain_ = hwnd;
    }
    else
    {
        self = reinterpret_cast<Win32App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self)
    {
        return self->handleMessage(msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void Win32App::createMenus()
{
    HMENU hMenuBar = CreateMenu();

    HMENU hFile = CreatePopupMenu();
    AppendMenuW(hFile, MF_STRING, IDM_FILE_REFRESH, L"&Refresh Listings");
    AppendMenuW(hFile, MF_STRING, IDM_FILE_EXPORT_USERS, L"&Export Users (users_export.txt)");
    AppendMenuW(hFile, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hFile, MF_STRING, IDM_FILE_LOGOUT, L"&Logout");
    AppendMenuW(hFile, MF_STRING, IDM_FILE_EXIT, L"E&xit");

    HMENU hView = CreatePopupMenu();
    AppendMenuW(hView, MF_STRING, IDM_VIEW_ALL, L"Show &All Auctions");
    AppendMenuW(hView, MF_STRING, IDM_VIEW_OPEN, L"Show &Open Only");
    AppendMenuW(hView, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hView, MF_STRING, IDM_VIEW_AUDIT, L"Auction &Audit Log");

    HMENU hHelp = CreatePopupMenu();
    AppendMenuW(hHelp, MF_STRING, IDM_HELP_ABOUT, L"&About BidSphere");

    AppendMenuW(hMenuBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hFile), L"&File");
    AppendMenuW(hMenuBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hView), L"&View");
    AppendMenuW(hMenuBar, MF_POPUP, reinterpret_cast<UINT_PTR>(hHelp), L"&Help");

    SetMenu(this->hwndMain_, hMenuBar);
}

void Win32App::createControls()
{
    this->uiFont_ = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    this->titleFont_ = CreateFontW(-22, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                   DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                   CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

    auto makeCtrl = [&](const wchar_t* cls, const wchar_t* text, DWORD style, int id) -> HWND
    {
        HWND h = CreateWindowExW(0, cls, text, WS_CHILD | style, 0, 0, 100, 24,
                                 this->hwndMain_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                 this->hInstance_, nullptr);
        SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(this->uiFont_), TRUE);
        return h;
    };

    // Auth controls
    this->hLblAuthHeader_ = makeCtrl(L"STATIC", L"BidSphere Account Sign-In / Registration", SS_CENTER, 0);
    SendMessageW(this->hLblAuthHeader_, WM_SETFONT, reinterpret_cast<WPARAM>(this->titleFont_), TRUE);
    this->hLblUser_ = makeCtrl(L"STATIC", L"Username:", 0, 0);
    this->hEditUsername_ = makeCtrl(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, IDC_AUTH_USERNAME);
    this->hLblPass_ = makeCtrl(L"STATIC", L"Password:", 0, 0);
    this->hEditPassword_ = makeCtrl(L"EDIT", L"", WS_BORDER | ES_PASSWORD | ES_AUTOHSCROLL | WS_TABSTOP, IDC_AUTH_PASSWORD);
    this->hLblRole_ = makeCtrl(L"STATIC", L"Role (for Register):", 0, 0);
    this->hComboRole_ = makeCtrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, IDC_AUTH_ROLE);
    SendMessageW(this->hComboRole_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"BUYER"));
    SendMessageW(this->hComboRole_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"SELLER"));
    SendMessageW(this->hComboRole_, CB_SETCURSEL, 0, 0);

    this->hBtnLogin_ = makeCtrl(L"BUTTON", L"Login", BS_DEFPUSHBUTTON | WS_TABSTOP, IDC_AUTH_LOGIN_BTN);
    this->hBtnRegister_ = makeCtrl(L"BUTTON", L"Register", BS_PUSHBUTTON | WS_TABSTOP, IDC_AUTH_REGISTER_BTN);
    this->hLblAuthStatus_ = makeCtrl(L"STATIC", L"Enter credentials or register a new Buyer / Seller.", SS_CENTER, IDC_AUTH_STATUS);

    // Dashboard controls
    this->hLblBanner_ = makeCtrl(L"STATIC", L"Dashboard", 0, IDC_DASH_BANNER);
    this->hBtnDeposit_ = makeCtrl(L"BUTTON", L"+$100 Credits", BS_PUSHBUTTON, IDC_DASH_DEPOSIT_BTN);
    this->hComboFilter_ = makeCtrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST, IDC_DASH_FILTER_COMBO);
    SendMessageW(this->hComboFilter_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"All Auctions"));
    SendMessageW(this->hComboFilter_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Open Only"));
    SendMessageW(this->hComboFilter_, CB_SETCURSEL, 0, 0);
    this->hBtnRefresh_ = makeCtrl(L"BUTTON", L"Refresh", BS_PUSHBUTTON, IDC_DASH_REFRESH_BTN);
    this->hBtnLogout_ = makeCtrl(L"BUTTON", L"Logout", BS_PUSHBUTTON, IDC_DASH_LOGOUT_BTN);

    this->hListAuctions_ = CreateWindowExW(
        WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
        WS_CHILD | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
        0, 0, 500, 400,
        this->hwndMain_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_LIST_AUCTIONS)),
        this->hInstance_, nullptr);
    SendMessageW(this->hListAuctions_, WM_SETFONT, reinterpret_cast<WPARAM>(this->uiFont_), TRUE);
    ListView_SetExtendedListViewStyle(this->hListAuctions_, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);

    auto addCol = [](HWND lv, int idx, const wchar_t* title, int width)
    {
        LVCOLUMNW col{};
        col.mask = LVCF_TEXT | LVCF_WIDTH;
        col.pszText = const_cast<wchar_t*>(title);
        col.cx = width;
        ListView_InsertColumn(lv, idx, &col);
    };
    addCol(this->hListAuctions_, 0, L"ID", 45);
    addCol(this->hListAuctions_, 1, L"Title", 160);
    addCol(this->hListAuctions_, 2, L"Type", 75);
    addCol(this->hListAuctions_, 3, L"Current", 80);
    addCol(this->hListAuctions_, 4, L"Min Next", 80);
    addCol(this->hListAuctions_, 5, L"Status", 65);
    addCol(this->hListAuctions_, 6, L"Left", 65);
    addCol(this->hListAuctions_, 7, L"Winner", 85);

    this->hEditDetails_ = makeCtrl(L"EDIT", L"Select an auction to view details...",
                                   WS_BORDER | ES_MULTILINE | ES_READONLY | WS_VSCROLL, IDC_EDIT_DETAILS);

    this->hListBids_ = CreateWindowExW(
        WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
        WS_CHILD | LVS_REPORT | LVS_SINGLESEL,
        0, 0, 400, 150,
        this->hwndMain_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_LIST_BIDS)),
        this->hInstance_, nullptr);
    SendMessageW(this->hListBids_, WM_SETFONT, reinterpret_cast<WPARAM>(this->uiFont_), TRUE);
    ListView_SetExtendedListViewStyle(this->hListBids_, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES);
    addCol(this->hListBids_, 0, L"Bid", 45);
    addCol(this->hListBids_, 1, L"Bidder", 110);
    addCol(this->hListBids_, 2, L"Amount", 85);
    addCol(this->hListBids_, 3, L"Timestamp", 145);

    this->hLblBidAmt_ = makeCtrl(L"STATIC", L"Bid ($):", 0, 0);
    this->hEditBidAmount_ = makeCtrl(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, IDC_EDIT_BID_AMOUNT);
    this->hBtnPlaceBid_ = makeCtrl(L"BUTTON", L"Place Bid", BS_PUSHBUTTON, IDC_BTN_PLACE_BID);

    this->hLblCreateHdr_ = makeCtrl(L"STATIC", L"Create New Auction (Sellers)", 0, 0);
    this->hLblCreateTitle_ = makeCtrl(L"STATIC", L"Title:", 0, 0);
    this->hEditCreateTitle_ = makeCtrl(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, IDC_EDIT_CREATE_TITLE);
    this->hLblCreateDesc_ = makeCtrl(L"STATIC", L"Desc:", 0, 0);
    this->hEditCreateDesc_ = makeCtrl(L"EDIT", L"", WS_BORDER | ES_AUTOHSCROLL, IDC_EDIT_CREATE_DESC);
    this->hLblCreateType_ = makeCtrl(L"STATIC", L"Type:", 0, 0);
    this->hComboCreateType_ = makeCtrl(L"COMBOBOX", L"", CBS_DROPDOWNLIST, IDC_COMBO_CREATE_TYPE);
    SendMessageW(this->hComboCreateType_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"ENGLISH"));
    SendMessageW(this->hComboCreateType_, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"RESERVE"));
    SendMessageW(this->hComboCreateType_, CB_SETCURSEL, 0, 0);
    this->hLblCreateStart_ = makeCtrl(L"STATIC", L"Start ($):", 0, 0);
    this->hEditCreateStart_ = makeCtrl(L"EDIT", L"25.00", WS_BORDER | ES_AUTOHSCROLL, IDC_EDIT_CREATE_START);
    this->hLblCreateReserve_ = makeCtrl(L"STATIC", L"Reserve ($):", 0, 0);
    this->hEditCreateReserve_ = makeCtrl(L"EDIT", L"0.00", WS_BORDER | ES_AUTOHSCROLL, IDC_EDIT_CREATE_RESERVE);
    this->hLblCreateInc_ = makeCtrl(L"STATIC", L"Inc ($):", 0, 0);
    this->hEditCreateInc_ = makeCtrl(L"EDIT", L"5.00", WS_BORDER | ES_AUTOHSCROLL, IDC_EDIT_CREATE_INC);
    this->hLblCreateDur_ = makeCtrl(L"STATIC", L"Duration (s):", 0, 0);
    this->hEditCreateDur_ = makeCtrl(L"EDIT", L"120", WS_BORDER | ES_AUTOHSCROLL, IDC_EDIT_CREATE_DUR);
    this->hBtnCreateAuction_ = makeCtrl(L"BUTTON", L"Create Auction", BS_PUSHBUTTON, IDC_BTN_CREATE_AUCTION);
    this->hBtnCloseAuction_ = makeCtrl(L"BUTTON", L"Close Selected", BS_PUSHBUTTON, IDC_BTN_CLOSE_AUCTION);

    this->hStatusBar_ = CreateWindowExW(
        0, STATUSCLASSNAMEW, L"Ready",
        WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
        0, 0, 0, 0,
        this->hwndMain_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_STATUS_BAR)),
        this->hInstance_, nullptr);
}

void Win32App::layoutControls(int width, int height)
{
    if (this->hStatusBar_)
    {
        SendMessageW(this->hStatusBar_, WM_SIZE, 0, 0);
    }

    RECT sbRect{};
    int statusH = 24;
    if (this->hStatusBar_ && GetWindowRect(this->hStatusBar_, &sbRect))
    {
        statusH = sbRect.bottom - sbRect.top;
    }
    int usableH = height - statusH;

    // Auth layout (centered)
    int cardW = 420;
    int cx = (width - cardW) / 2;
    if (cx < 20) cx = 20;
    int cy = (usableH - 270) / 2;
    if (cy < 20) cy = 20;

    MoveWindow(this->hLblAuthHeader_, cx, cy, cardW, 32, TRUE);
    MoveWindow(this->hLblUser_, cx, cy + 50, 120, 24, TRUE);
    MoveWindow(this->hEditUsername_, cx + 130, cy + 48, cardW - 130, 26, TRUE);
    MoveWindow(this->hLblPass_, cx, cy + 90, 120, 24, TRUE);
    MoveWindow(this->hEditPassword_, cx + 130, cy + 88, cardW - 130, 26, TRUE);
    MoveWindow(this->hLblRole_, cx, cy + 130, 120, 24, TRUE);
    MoveWindow(this->hComboRole_, cx + 130, cy + 128, cardW - 130, 100, TRUE);
    MoveWindow(this->hBtnLogin_, cx + 130, cy + 174, 130, 32, TRUE);
    MoveWindow(this->hBtnRegister_, cx + 275, cy + 174, 145, 32, TRUE);
    MoveWindow(this->hLblAuthStatus_, cx, cy + 224, cardW, 44, TRUE);

    // Dashboard layout
    int pad = 12;
    int topBarH = 32;
    MoveWindow(this->hLblBanner_, pad, pad + 4, width - 460, 24, TRUE);
    MoveWindow(this->hBtnDeposit_, width - 440, pad, 110, 28, TRUE);
    MoveWindow(this->hComboFilter_, width - 320, pad, 120, 120, TRUE);
    MoveWindow(this->hBtnRefresh_, width - 190, pad, 85, 28, TRUE);
    MoveWindow(this->hBtnLogout_, width - 95, pad, 83, 28, TRUE);

    int bodyTop = pad * 2 + topBarH;
    int bodyH = usableH - bodyTop - pad;
    if (bodyH < 200) bodyH = 200;

    int leftW = static_cast<int>(width * 0.56) - pad;
    if (leftW < 360) leftW = 360;
    int rightX = pad + leftW + pad;
    int rightW = width - rightX - pad;
    if (rightW < 320) rightW = 320;

    MoveWindow(this->hListAuctions_, pad, bodyTop, leftW, bodyH, TRUE);

    int y = bodyTop;
    int detailsH = 105;
    MoveWindow(this->hEditDetails_, rightX, y, rightW, detailsH, TRUE);
    y += detailsH + 8;

    int bidsH = bodyH - detailsH - 255;
    if (bidsH < 90) bidsH = 90;
    MoveWindow(this->hListBids_, rightX, y, rightW, bidsH, TRUE);
    y += bidsH + 8;

    // Bid controls
    MoveWindow(this->hLblBidAmt_, rightX, y + 4, 55, 22, TRUE);
    MoveWindow(this->hEditBidAmount_, rightX + 60, y, 115, 26, TRUE);
    MoveWindow(this->hBtnPlaceBid_, rightX + 185, y, 105, 28, TRUE);
    MoveWindow(this->hBtnCloseAuction_, rightX + 300, y, rightW - 300, 28, TRUE);
    y += 38;

    // Seller create form
    MoveWindow(this->hLblCreateHdr_, rightX, y, rightW, 22, TRUE);
    y += 24;
    MoveWindow(this->hLblCreateTitle_, rightX, y + 3, 45, 22, TRUE);
    MoveWindow(this->hEditCreateTitle_, rightX + 50, y, rightW - 50, 24, TRUE);
    y += 28;
    MoveWindow(this->hLblCreateDesc_, rightX, y + 3, 45, 22, TRUE);
    MoveWindow(this->hEditCreateDesc_, rightX + 50, y, rightW - 50, 24, TRUE);
    y += 28;

    int halfW = (rightW - 10) / 2;
    MoveWindow(this->hLblCreateType_, rightX, y + 3, 45, 22, TRUE);
    MoveWindow(this->hComboCreateType_, rightX + 50, y, halfW - 50, 100, TRUE);
    MoveWindow(this->hLblCreateDur_, rightX + halfW + 10, y + 3, 85, 22, TRUE);
    MoveWindow(this->hEditCreateDur_, rightX + halfW + 95, y, halfW - 95, 24, TRUE);
    y += 28;

    int thirdW = (rightW - 16) / 3;
    MoveWindow(this->hLblCreateStart_, rightX, y + 3, 60, 22, TRUE);
    MoveWindow(this->hEditCreateStart_, rightX + 62, y, thirdW - 62, 24, TRUE);
    MoveWindow(this->hLblCreateReserve_, rightX + thirdW + 8, y + 3, 72, 22, TRUE);
    MoveWindow(this->hEditCreateReserve_, rightX + thirdW + 82, y, thirdW - 82, 24, TRUE);
    MoveWindow(this->hLblCreateInc_, rightX + thirdW * 2 + 16, y + 3, 48, 22, TRUE);
    MoveWindow(this->hEditCreateInc_, rightX + thirdW * 2 + 66, y, thirdW - 66, 24, TRUE);
    y += 30;

    MoveWindow(this->hBtnCreateAuction_, rightX, y, rightW, 28, TRUE);
}

void Win32App::updateModeVisibility()
{
    bool loggedIn = (this->currentUser_ != nullptr);
    int authShow = loggedIn ? SW_HIDE : SW_SHOW;
    int dashShow = loggedIn ? SW_SHOW : SW_HIDE;

    HWND authCtrls[] = {
        this->hLblAuthHeader_, this->hLblUser_, this->hEditUsername_,
        this->hLblPass_, this->hEditPassword_, this->hLblRole_,
        this->hComboRole_, this->hBtnLogin_, this->hBtnRegister_, this->hLblAuthStatus_
    };
    for (HWND h : authCtrls)
    {
        ShowWindow(h, authShow);
    }

    HWND dashCtrls[] = {
        this->hLblBanner_, this->hBtnDeposit_, this->hComboFilter_,
        this->hBtnRefresh_, this->hBtnLogout_, this->hListAuctions_,
        this->hEditDetails_, this->hListBids_, this->hLblBidAmt_,
        this->hEditBidAmount_, this->hBtnPlaceBid_, this->hLblCreateHdr_,
        this->hLblCreateTitle_, this->hEditCreateTitle_, this->hLblCreateDesc_,
        this->hEditCreateDesc_, this->hLblCreateType_, this->hComboCreateType_,
        this->hLblCreateStart_, this->hEditCreateStart_, this->hLblCreateReserve_,
        this->hEditCreateReserve_, this->hLblCreateInc_, this->hEditCreateInc_,
        this->hLblCreateDur_, this->hEditCreateDur_, this->hBtnCreateAuction_,
        this->hBtnCloseAuction_
    };
    for (HWND h : dashCtrls)
    {
        ShowWindow(h, dashShow);
    }

    if (loggedIn)
    {
        bool isBuyer = this->currentUser_->canBid();
        bool isSeller = this->currentUser_->canCreateAuction();

        EnableWindow(this->hBtnDeposit_, isBuyer ? TRUE : FALSE);
        EnableWindow(this->hEditBidAmount_, isBuyer ? TRUE : FALSE);
        EnableWindow(this->hBtnPlaceBid_, isBuyer ? TRUE : FALSE);

        EnableWindow(this->hEditCreateTitle_, isSeller ? TRUE : FALSE);
        EnableWindow(this->hEditCreateDesc_, isSeller ? TRUE : FALSE);
        EnableWindow(this->hComboCreateType_, isSeller ? TRUE : FALSE);
        EnableWindow(this->hEditCreateStart_, isSeller ? TRUE : FALSE);
        EnableWindow(this->hEditCreateReserve_, isSeller ? TRUE : FALSE);
        EnableWindow(this->hEditCreateInc_, isSeller ? TRUE : FALSE);
        EnableWindow(this->hEditCreateDur_, isSeller ? TRUE : FALSE);
        EnableWindow(this->hBtnCreateAuction_, isSeller ? TRUE : FALSE);
        EnableWindow(this->hBtnCloseAuction_, isSeller ? TRUE : FALSE);
    }
}

void Win32App::handleLogin()
{
    try
    {
        std::string username = this->getControlText(this->hEditUsername_);
        std::string password = this->getControlText(this->hEditPassword_);
        auto user = this->userManager_.authenticate(username, password);
        this->currentUser_ = user;
        this->setControlText(this->hEditPassword_, "");
        this->updateModeVisibility();
        this->refreshDashboard();
        this->setStatusText("Logged in as " + user->getUsername() + " (" + user->getRoleName() + ").");
    }
    catch (const BidSphereException& ex)
    {
        this->setControlText(this->hLblAuthStatus_, std::string("Login error: ") + ex.what());
    }
}

void Win32App::handleRegister()
{
    try
    {
        std::string username = this->getControlText(this->hEditUsername_);
        std::string password = this->getControlText(this->hEditPassword_);
        int sel = static_cast<int>(SendMessageW(this->hComboRole_, CB_GETCURSEL, 0, 0));
        Role role = (sel == 1) ? Role::SELLER : Role::BUYER;

        auto created = this->userManager_.registerUserStrict(username, password, role);
        this->eventBus_.publish(AuctionEvent{
            EventType::USER_REGISTERED,
            created->getUserId(),
            "Registered " + created->getRoleName() + " " + created->getUsername()});
        this->setControlText(
            this->hLblAuthStatus_,
            "Registered " + created->getUsername() + " (ID #" +
            std::to_string(created->getUserId()) + "). You can now Login.");
    }
    catch (const BidSphereException& ex)
    {
        this->setControlText(this->hLblAuthStatus_, std::string("Register error: ") + ex.what());
    }
}

void Win32App::handleLogout()
{
    this->currentUser_.reset();
    this->selectedAuctionId_ = 0;
    this->setControlText(this->hLblAuthStatus_, "Logged out.");
    this->updateModeVisibility();
    this->setStatusText("Logged out.");
}

void Win32App::handleDeposit()
{
    if (!this->currentUser_)
    {
        return;
    }
    try
    {
        this->userManager_.depositBuyerCredits(this->currentUser_->getUserId(), Money(10000));
        this->currentUser_ = this->userManager_.getUserSharedById(this->currentUser_->getUserId());
        this->refreshDashboard();
        this->setStatusText("Added $100.00 simulated credits.");
    }
    catch (const BidSphereException& ex)
    {
        MessageBoxW(this->hwndMain_, toWide(ex.what()).c_str(), L"Deposit Error", MB_ICONERROR);
    }
}

void Win32App::handlePlaceBid()
{
    if (!this->currentUser_ || this->selectedAuctionId_ <= 0)
    {
        MessageBoxW(this->hwndMain_, L"Select an open auction first.", L"BidSphere", MB_ICONINFORMATION);
        return;
    }
    try
    {
        Money amount = Money::fromString(this->getControlText(this->hEditBidAmount_));
        Bid placed = this->auctionManager_.placeBid(
            this->selectedAuctionId_, this->currentUser_->getUserId(), amount);
        this->setControlText(this->hEditBidAmount_, "");
        this->refreshDashboard();
        this->setStatusText("Placed bid #" + std::to_string(placed.getBidId()) +
                            " for " + placed.getAmount().toString());
    }
    catch (const BidSphereException& ex)
    {
        MessageBoxW(this->hwndMain_, toWide(ex.what()).c_str(), L"Bid Rejected", MB_ICONWARNING);
    }
}

void Win32App::handleCreateAuction()
{
    if (!this->currentUser_)
    {
        return;
    }
    try
    {
        std::string title = this->getControlText(this->hEditCreateTitle_);
        std::string desc = this->getControlText(this->hEditCreateDesc_);
        int typeSel = static_cast<int>(SendMessageW(this->hComboCreateType_, CB_GETCURSEL, 0, 0));
        AuctionType type = (typeSel == 1) ? AuctionType::RESERVE : AuctionType::ENGLISH;

        Money startPrice = Money::fromString(this->getControlText(this->hEditCreateStart_));
        Money reservePrice = Money::fromString(this->getControlText(this->hEditCreateReserve_));
        Money minInc = Money::fromString(this->getControlText(this->hEditCreateInc_));
        long long durSec = std::stoll(this->getControlText(this->hEditCreateDur_));

        int newId = this->auctionManager_.createAuction(
            this->currentUser_->getUserId(),
            type, title, desc, startPrice, reservePrice, minInc, durSec);

        this->selectedAuctionId_ = newId;
        this->setControlText(this->hEditCreateTitle_, "");
        this->setControlText(this->hEditCreateDesc_, "");
        this->refreshDashboard();
        this->setStatusText("Created Auction #" + std::to_string(newId));
    }
    catch (const std::exception& ex)
    {
        MessageBoxW(this->hwndMain_, toWide(ex.what()).c_str(), L"Create Auction Error", MB_ICONWARNING);
    }
}

void Win32App::handleCloseSelectedAuction()
{
    if (!this->currentUser_ || this->selectedAuctionId_ <= 0)
    {
        return;
    }
    try
    {
        this->auctionManager_.closeAuctionById(
            this->selectedAuctionId_, this->currentUser_->getUserId());
        this->refreshDashboard();
    }
    catch (const BidSphereException& ex)
    {
        MessageBoxW(this->hwndMain_, toWide(ex.what()).c_str(), L"Close Auction", MB_ICONWARNING);
    }
}

void Win32App::handleExportUsers()
{
    try
    {
        this->userManager_.saveUsers("users_export.txt");
        this->setStatusText("Exported users to users_export.txt");
    }
    catch (const BidSphereException& ex)
    {
        MessageBoxW(this->hwndMain_, toWide(ex.what()).c_str(), L"Export Error", MB_ICONERROR);
    }
}

void Win32App::handleShowAuditLog()
{
    std::ostringstream oss;
    oss << this->auctionManager_.getAuditReport();
    MessageBoxW(this->hwndMain_, toWide(oss.str()).c_str(), L"BidSphere Audit Log", MB_OK);
}

void Win32App::refreshDashboard()
{
    if (!this->currentUser_)
    {
        return;
    }
    this->currentUser_ = this->userManager_.getUserSharedById(this->currentUser_->getUserId());
    std::ostringstream banner;
    banner << this->currentUser_->getUsername() << " [" << this->currentUser_->getRoleName() << "]";
    if (auto buyer = std::dynamic_pointer_cast<Buyer>(this->currentUser_))
    {
        banner << " | Simulated Balance: " << buyer->getBalance().toString()
               << " | Bids: " << buyer->getBidsPlacedCount();
    }
    else if (auto seller = std::dynamic_pointer_cast<Seller>(this->currentUser_))
    {
        banner << " | Listings: " << seller->getListingsCreatedCount()
               << " | Simulated Sales: " << seller->getTotalSettledSales().toString();
    }
    this->setControlText(this->hLblBanner_, banner.str());

    this->refreshAuctionList();
    this->refreshSelectedAuctionDetails();
}

void Win32App::refreshAuctionList()
{
    auto auctions = this->auctionManager_.listAuctions(this->filterOpenOnly_);
    this->suppressSelectionNotify_ = true;

    int existingCount = ListView_GetItemCount(this->hListAuctions_);
    bool sameStructure = (existingCount == static_cast<int>(auctions.size()));
    if (sameStructure)
    {
        for (int i = 0; i < existingCount; ++i)
        {
            LVITEMW probe{};
            probe.mask = LVIF_PARAM;
            probe.iItem = i;
            if (!ListView_GetItem(this->hListAuctions_, &probe) ||
                static_cast<int>(probe.lParam) != auctions[static_cast<std::size_t>(i)].auctionId)
            {
                sameStructure = false;
                break;
            }
        }
    }

    if (!sameStructure)
    {
        ListView_DeleteAllItems(this->hListAuctions_);
        for (std::size_t i = 0; i < auctions.size(); ++i)
        {
            const auto& a = auctions[i];
            std::wstring idStr = toWide(std::to_string(a.auctionId));

            LVITEMW item{};
            item.mask = LVIF_TEXT | LVIF_PARAM;
            item.iItem = static_cast<int>(i);
            item.lParam = a.auctionId;
            item.pszText = idStr.data();
            ListView_InsertItem(this->hListAuctions_, &item);
        }
    }

    for (std::size_t i = 0; i < auctions.size(); ++i)
    {
        const auto& a = auctions[i];
        int row = static_cast<int>(i);
        auto setSub = [&](int col, const std::string& val)
        {
            std::wstring w = toWide(val);
            ListView_SetItemText(this->hListAuctions_, row, col, w.data());
        };
        setSub(1, a.title);
        setSub(2, a.typeName);
        setSub(3, a.currentPrice.toString());
        setSub(4, a.minimumNextBid.toString());
        setSub(5, a.statusName);
        setSub(6, a.status == AuctionStatus::OPEN ? (std::to_string(a.remainingSeconds) + "s") : "-");
        setSub(7, a.winnerUsername.empty() ? "-" : a.winnerUsername);

        if (!sameStructure && a.auctionId == this->selectedAuctionId_)
        {
            ListView_SetItemState(this->hListAuctions_, row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        }
    }

    this->suppressSelectionNotify_ = false;
}

void Win32App::refreshSelectedAuctionDetails()
{
    ListView_DeleteAllItems(this->hListBids_);
    if (this->selectedAuctionId_ <= 0)
    {
        this->setControlText(this->hEditDetails_, "Select an auction from the table to view details and bid history.");
        return;
    }

    try
    {
        AuctionSummary s = this->auctionManager_.getAuctionSummary(this->selectedAuctionId_);
        std::ostringstream oss;
        oss << "Auction #" << s.auctionId << ": " << s.title << "\r\n"
            << "Seller: " << s.sellerUsername << " | Type: " << s.typeName
            << " | Status: " << s.statusName << "\r\n"
            << "Current: " << s.currentPrice.toString()
            << " | Min Next Bid: " << s.minimumNextBid.toString();
        if (s.type == AuctionType::RESERVE)
        {
            oss << " | Reserve: " << s.reservePrice.toString()
                << (s.reserveMet ? " (MET)" : " (UNMET)");
        }
        oss << "\r\nWinner: " << (s.winnerUsername.empty() ? "None" : s.winnerUsername)
            << " | Description: " << s.description;
        this->setControlText(this->hEditDetails_, oss.str());

        auto bids = this->auctionManager_.getBidHistory(this->selectedAuctionId_);
        for (std::size_t i = 0; i < bids.size(); ++i)
        {
            const auto& b = bids[i];
            std::wstring idW = toWide(std::to_string(b.getBidId()));
            LVITEMW item{};
            item.mask = LVIF_TEXT;
            item.iItem = static_cast<int>(i);
            item.pszText = idW.data();
            int row = ListView_InsertItem(this->hListBids_, &item);

            std::wstring userW = toWide(b.getBidderUsername());
            std::wstring amtW = toWide(b.getAmount().toString());
            std::wstring tsW = toWide(b.formattedTimestamp());
            ListView_SetItemText(this->hListBids_, row, 1, userW.data());
            ListView_SetItemText(this->hListBids_, row, 2, amtW.data());
            ListView_SetItemText(this->hListBids_, row, 3, tsW.data());
        }
    }
    catch (const BidSphereException&)
    {
        this->setControlText(this->hEditDetails_, "Selected auction unavailable.");
    }
}

LRESULT Win32App::handleMessage(UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_CREATE:
        this->createMenus();
        this->createControls();
        this->updateModeVisibility();
        SetTimer(this->hwndMain_, IDT_UI_REFRESH, 1000, nullptr);
        return 0;

    case WM_GETMINMAXINFO:
    {
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
        mmi->ptMinTrackSize.x = 860;
        mmi->ptMinTrackSize.y = 580;
        return 0;
    }

    case WM_SIZE:
        this->layoutControls(LOWORD(lParam), HIWORD(lParam));
        return 0;

    case WM_TIMER:
        if (wParam == IDT_UI_REFRESH && this->currentUser_)
        {
            this->refreshAuctionList();
        }
        return 0;

    case WM_BIDSPHERE_EVENT:
    {
        std::deque<AuctionEvent> events;
        {
            std::lock_guard<std::mutex> lock(this->pendingEventsMutex_);
            events.swap(this->pendingEvents_);
        }
        if (!events.empty())
        {
            this->setStatusText(events.back().summary);
            if (this->currentUser_)
            {
                this->refreshDashboard();
            }
        }
        return 0;
    }

    case WM_NOTIFY:
    {
        auto* hdr = reinterpret_cast<LPNMHDR>(lParam);
        if (!this->suppressSelectionNotify_ && hdr &&
            hdr->idFrom == IDC_LIST_AUCTIONS && hdr->code == LVN_ITEMCHANGED)
        {
            auto* nmlv = reinterpret_cast<LPNMLISTVIEW>(lParam);
            if ((nmlv->uNewState & LVIS_SELECTED) != 0)
            {
                this->selectedAuctionId_ = static_cast<int>(nmlv->lParam);
                this->refreshSelectedAuctionDetails();
            }
        }
        return 0;
    }

    case WM_COMMAND:
    {
        int id = LOWORD(wParam);
        int code = HIWORD(wParam);
        switch (id)
        {
        case IDC_AUTH_LOGIN_BTN:
            this->handleLogin();
            break;
        case IDC_AUTH_REGISTER_BTN:
            this->handleRegister();
            break;
        case IDC_DASH_LOGOUT_BTN:
        case IDM_FILE_LOGOUT:
            this->handleLogout();
            break;
        case IDC_DASH_DEPOSIT_BTN:
            this->handleDeposit();
            break;
        case IDC_DASH_REFRESH_BTN:
        case IDM_FILE_REFRESH:
            this->refreshDashboard();
            break;
        case IDC_DASH_FILTER_COMBO:
            if (code == CBN_SELCHANGE)
            {
                int sel = static_cast<int>(SendMessageW(this->hComboFilter_, CB_GETCURSEL, 0, 0));
                this->filterOpenOnly_ = (sel == 1);
                this->refreshAuctionList();
            }
            break;
        case IDC_BTN_PLACE_BID:
            this->handlePlaceBid();
            break;
        case IDC_BTN_CREATE_AUCTION:
            this->handleCreateAuction();
            break;
        case IDC_BTN_CLOSE_AUCTION:
            this->handleCloseSelectedAuction();
            break;
        case IDM_VIEW_ALL:
            this->filterOpenOnly_ = false;
            SendMessageW(this->hComboFilter_, CB_SETCURSEL, 0, 0);
            this->refreshAuctionList();
            break;
        case IDM_VIEW_OPEN:
            this->filterOpenOnly_ = true;
            SendMessageW(this->hComboFilter_, CB_SETCURSEL, 1, 0);
            this->refreshAuctionList();
            break;
        case IDM_VIEW_AUDIT:
            this->handleShowAuditLog();
            break;
        case IDM_FILE_EXPORT_USERS:
            this->handleExportUsers();
            break;
        case IDM_HELP_ABOUT:
            MessageBoxW(
                this->hwndMain_,
                L"BidSphere C++17 OOP Auction Platform\n"
                L"SQLite3 + PBKDF2-HMAC-SHA256 + Multithreaded Timer + Win32 GUI\n"
                L"Note: Uses simulated credits only (no real financial transactions).",
                L"About BidSphere",
                MB_OK | MB_ICONINFORMATION);
            break;
        case IDM_FILE_EXIT:
            DestroyWindow(this->hwndMain_);
            break;
        default:
            break;
        }
        return 0;
    }

    case WM_DESTROY:
        KillTimer(this->hwndMain_, IDT_UI_REFRESH);
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(this->hwndMain_, msg, wParam, lParam);
}

} // namespace bidsphere
