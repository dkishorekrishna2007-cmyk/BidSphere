#include "../database/DatabaseManager.h"
#include "../exceptions/BidSphereException.h"
#include "../managers/AuctionManager.h"
#include "../managers/EventBus.h"
#include "../managers/UserManager.h"
#include "../models/User.h"

#include <QApplication>
#include <QComboBox>
#include <QColor>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QAction>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextEdit>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <QAbstractItemView>
#include <QSignalBlocker>
#include <QStringList>

#include <memory>
#include <string>
#include <vector>

namespace
{

using namespace bidsphere;

QString qstr(const std::string& value)
{
    return QString::fromUtf8(value.c_str());
}

QTableWidget* makeTable(const QStringList& headers, QWidget* parent = nullptr)
{
    auto* table = new QTableWidget(parent);
    table->setColumnCount(headers.size());
    table->setHorizontalHeaderLabels(headers);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->verticalHeader()->setVisible(false);
    table->horizontalHeader()->setStretchLastSection(true);
    table->setAlternatingRowColors(true);
    table->setShowGrid(false);
    table->setMinimumHeight(250);
    return table;
}

QTableWidgetItem* cell(const QString& text, int auctionId = 0)
{
    auto* item = new QTableWidgetItem(text);
    if (auctionId > 0)
    {
        item->setData(Qt::UserRole, auctionId);
    }
    return item;
}

QString moneyText(const Money& value)
{
    return qstr(value.toString());
}

class BidSphereWindow final : public QMainWindow
{
public:
    explicit BidSphereWindow(QWidget* parent = nullptr)
        : QMainWindow(parent),
          db_("bidsphere.db"),
          userManager_(&db_),
          auctionManager_(userManager_, eventBus_, &db_)
    {
        setWindowTitle("BidSphere | Online Auction House");
        resize(1220, 820);
        setMinimumSize(980, 680);
        setStyleSheet(themeStyle());
        buildMenus();

        auctionManager_.startTimer(250);
        buildUi();
        refreshAll();

        refreshTimer_ = new QTimer(this);
        refreshTimer_->setInterval(1500);
        connect(refreshTimer_, &QTimer::timeout, this, [this]() { refreshAll(); });
        refreshTimer_->start();
    }

    ~BidSphereWindow() override
    {
        auctionManager_.stopTimer();
    }

private:
    DatabaseManager db_;
    EventBus eventBus_;
    UserManager userManager_;
    AuctionManager auctionManager_;
    std::shared_ptr<User> currentUser_;
    QTimer* refreshTimer_{nullptr};

    QWidget* root_{nullptr};
    QLabel* sessionLabel_{nullptr};
    QStackedWidget* pages_{nullptr};

    QLineEdit* usernameEdit_{nullptr};
    QLineEdit* passwordEdit_{nullptr};
    QComboBox* roleCombo_{nullptr};
    QTableWidget* publicAuctions_{nullptr};

    QLabel* welcomeLabel_{nullptr};
    QLabel* roleStat_{nullptr};
    QLabel* balanceStat_{nullptr};
    QLabel* activityStat_{nullptr};
    QTableWidget* auctionTable_{nullptr};
    QTableWidget* historyTable_{nullptr};
    QLabel* selectedTitle_{nullptr};
    QLabel* selectedMeta_{nullptr};
    QLabel* selectedDescription_{nullptr};
    QLineEdit* bidAmountEdit_{nullptr};
    QPushButton* placeBidButton_{nullptr};

    std::vector<AuctionSummary> homeRows_;
    std::vector<AuctionSummary> dashboardRows_;
    int selectedAuctionId_{0};

    static QString themeStyle()
    {
        return R"(
            QMainWindow, QWidget { background: #0b1220; color: #e5edf8; font-family: 'Segoe UI', 'Ubuntu', sans-serif; font-size: 10pt; }
            QLabel#brand { color: #f8fafc; font-size: 21pt; font-weight: 800; letter-spacing: 1px; }
            QLabel#eyebrow { color: #60a5fa; font-size: 9pt; font-weight: 700; letter-spacing: 2px; }
            QLabel#hero { color: #f8fafc; font-size: 25pt; font-weight: 750; }
            QLabel#muted { color: #93a4bb; }
            QLabel#statValue { color: #f8fafc; font-size: 17pt; font-weight: 750; }
            QLabel#panelTitle { color: #f8fafc; font-size: 13pt; font-weight: 700; }
            QFrame#panel, QGroupBox { background: #111c2e; border: 1px solid #26364d; border-radius: 14px; }
            QGroupBox { margin-top: 12px; padding: 16px 12px 12px 12px; font-weight: 700; }
            QGroupBox::title { subcontrol-origin: margin; left: 14px; padding: 0 6px; color: #c7d5e8; }
            QLineEdit, QComboBox, QSpinBox { background: #0b1526; border: 1px solid #34465f; border-radius: 8px; padding: 9px 10px; color: #f8fafc; selection-background-color: #2563eb; }
            QLineEdit:focus, QComboBox:focus, QSpinBox:focus { border: 1px solid #60a5fa; }
            QPushButton { background: #1d2b40; color: #eaf2ff; border: 1px solid #3a4e69; border-radius: 9px; padding: 9px 15px; font-weight: 650; }
            QPushButton:hover { background: #293d59; border-color: #6485af; }
            QPushButton:disabled { color: #718096; background: #172235; }
            QPushButton#primary { background: #2563eb; border-color: #3b82f6; color: white; }
            QPushButton#primary:hover { background: #1d4ed8; }
            QPushButton#success { background: #0f766e; border-color: #0d9488; color: white; }
            QPushButton#danger { background: #7f1d1d; border-color: #991b1b; color: white; }
            QTableWidget { background: #0f1a2b; alternate-background-color: #132137; border: 1px solid #283a53; border-radius: 9px; padding: 5px; selection-background-color: #1e40af; selection-color: white; }
            QHeaderView::section { background: #1a2a40; color: #9fb4ce; padding: 9px; border: none; font-weight: 700; }
            QTableWidget::item { padding: 7px; border: none; }
            QStatusBar { background: #080f1b; color: #8da2bd; }
            QDialog { background: #0b1220; }
            QTextEdit { background: #08111e; border: 1px solid #293b54; border-radius: 8px; padding: 8px; }
        )";
    }

    static QLabel* makeLabel(const QString& text, const QString& objectName = {})
    {
        auto* label = new QLabel(text);
        if (!objectName.isEmpty()) label->setObjectName(objectName);
        return label;
    }

    static QFrame* makePanel()
    {
        auto* panel = new QFrame;
        panel->setObjectName("panel");
        return panel;
    }

    void buildMenus()
    {
        QMenu* fileMenu = menuBar()->addMenu("&File");
        QAction* refreshAction = fileMenu->addAction("&Refresh marketplace");
        QAction* logoutAction = fileMenu->addAction("Log &out");
        fileMenu->addSeparator();
        QAction* exitAction = fileMenu->addAction("E&xit");
        QMenu* helpMenu = menuBar()->addMenu("&Help");
        QAction* aboutAction = helpMenu->addAction("&About BidSphere");

        connect(refreshAction, &QAction::triggered, this, [this]() { refreshAll(); });
        connect(logoutAction, &QAction::triggered, this, [this]() { logoutUser(); });
        connect(exitAction, &QAction::triggered, this, &QWidget::close);
        connect(aboutAction, &QAction::triggered, this, [this]()
        {
            QMessageBox::about(this, "About BidSphere",
                "BidSphere is a C++17 desktop auction prototype.\n\n"
                "It demonstrates buyer/seller roles, auction inheritance and polymorphism, "
                "SQLite persistence, concurrent auction expiry, and event-driven GUI actions.\n\n"
                "All credits are simulated; no real payments are processed.");
        });
    }

    void buildUi()
    {
        root_ = new QWidget(this);
        auto* outer = new QVBoxLayout(root_);
        outer->setContentsMargins(26, 18, 26, 16);
        outer->setSpacing(16);

        auto* header = new QHBoxLayout;
        auto* brandColumn = new QVBoxLayout;
        brandColumn->setSpacing(0);
        brandColumn->addWidget(makeLabel("BIDSPHERE", "brand"));
        brandColumn->addWidget(makeLabel("LIVE AUCTION HOUSE  /  LOCAL EDITION", "eyebrow"));
        header->addLayout(brandColumn);
        header->addStretch();
        sessionLabel_ = makeLabel("GUEST SESSION", "muted");
        header->addWidget(sessionLabel_, 0, Qt::AlignVCenter);
        outer->addLayout(header);

        auto* separator = new QFrame;
        separator->setFrameShape(QFrame::HLine);
        separator->setStyleSheet("color: #26364d; background: #26364d; max-height: 1px;");
        outer->addWidget(separator);

        pages_ = new QStackedWidget;
        pages_->addWidget(buildHomePage());
        pages_->addWidget(buildDashboardPage());
        outer->addWidget(pages_, 1);
        setCentralWidget(root_);
        statusBar()->showMessage("Ready · SQLite local database");
    }

    QWidget* buildHomePage()
    {
        auto* page = new QWidget;
        auto* layout = new QVBoxLayout(page);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(14);

        auto* hero = new QHBoxLayout;
        auto* intro = new QVBoxLayout;
        intro->addWidget(makeLabel("Discover. Bid. Win.", "hero"));
        intro->addWidget(makeLabel("A desktop auction workspace powered by your C++ auction engine.", "muted"));
        hero->addLayout(intro, 1);

        auto* auth = makePanel();
        auth->setMaximumWidth(410);
        auto* authLayout = new QVBoxLayout(auth);
        authLayout->setContentsMargins(20, 18, 20, 18);
        authLayout->addWidget(makeLabel("Your account", "panelTitle"));
        usernameEdit_ = new QLineEdit;
        usernameEdit_->setPlaceholderText("Username");
        passwordEdit_ = new QLineEdit;
        passwordEdit_->setPlaceholderText("Password");
        passwordEdit_->setEchoMode(QLineEdit::Password);
        roleCombo_ = new QComboBox;
        roleCombo_->addItem("Buyer account", static_cast<int>(Role::BUYER));
        roleCombo_->addItem("Seller account", static_cast<int>(Role::SELLER));
        authLayout->addWidget(usernameEdit_);
        authLayout->addWidget(passwordEdit_);
        authLayout->addWidget(roleCombo_);
        auto* authButtons = new QHBoxLayout;
        auto* login = new QPushButton("Login");
        login->setObjectName("primary");
        auto* registerButton = new QPushButton("Create account");
        authButtons->addWidget(login);
        authButtons->addWidget(registerButton);
        authLayout->addLayout(authButtons);
        hero->addWidget(auth);
        layout->addLayout(hero);

        auto* listingsPanel = makePanel();
        auto* listingsLayout = new QVBoxLayout(listingsPanel);
        auto* listingsHead = new QHBoxLayout;
        listingsHead->addWidget(makeLabel("Open marketplace", "panelTitle"));
        listingsHead->addStretch();
        auto* refresh = new QPushButton("Refresh listings");
        listingsHead->addWidget(refresh);
        listingsLayout->addLayout(listingsHead);
        publicAuctions_ = makeTable({"ID", "Auction", "Seller", "Type", "Current bid", "Status", "Time left"});
        listingsLayout->addWidget(publicAuctions_);
        layout->addWidget(listingsPanel, 1);

        connect(login, &QPushButton::clicked, this, [this]() { loginUser(); });
        connect(registerButton, &QPushButton::clicked, this, [this]() { registerUser(); });
        connect(refresh, &QPushButton::clicked, this, [this]() { refreshAll(); });
        return page;
    }

    QWidget* buildDashboardPage()
    {
        auto* page = new QWidget;
        auto* layout = new QVBoxLayout(page);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(13);

        auto* heading = new QHBoxLayout;
        auto* headingText = new QVBoxLayout;
        welcomeLabel_ = makeLabel("Welcome", "hero");
        headingText->addWidget(welcomeLabel_);
        headingText->addWidget(makeLabel("Manage your listings and follow live bidding activity.", "muted"));
        heading->addLayout(headingText, 1);

        auto* actions = new QHBoxLayout;
        auto* refresh = new QPushButton("Refresh");
        auto* deposit = new QPushButton("+$100 credits");
        deposit->setObjectName("success");
        auto* create = new QPushButton("Create auction");
        create->setObjectName("primary");
        auto* audit = new QPushButton("Audit report");
        auto* logout = new QPushButton("Logout");
        logout->setObjectName("danger");
        actions->addWidget(refresh);
        actions->addWidget(deposit);
        actions->addWidget(create);
        actions->addWidget(audit);
        actions->addWidget(logout);
        heading->addLayout(actions);
        layout->addLayout(heading);

        auto* stats = new QHBoxLayout;
        roleStat_ = addStatCard(stats, "ACCOUNT TYPE", "—");
        balanceStat_ = addStatCard(stats, "SIMULATED CREDITS", "—");
        activityStat_ = addStatCard(stats, "ACTIVITY", "—");
        layout->addLayout(stats);

        auto* content = new QHBoxLayout;
        auto* market = makePanel();
        auto* marketLayout = new QVBoxLayout(market);
        marketLayout->addWidget(makeLabel("Marketplace", "panelTitle"));
        auctionTable_ = makeTable({"ID", "Auction", "Seller", "Type", "Current", "Next bid", "Status", "Remaining"});
        marketLayout->addWidget(auctionTable_);
        content->addWidget(market, 3);

        auto* detail = makePanel();
        detail->setMinimumWidth(315);
        auto* detailLayout = new QVBoxLayout(detail);
        detailLayout->addWidget(makeLabel("Selected auction", "panelTitle"));
        selectedTitle_ = makeLabel("Select an auction", "statValue");
        selectedTitle_->setWordWrap(true);
        selectedMeta_ = makeLabel("Auction details will appear here.", "muted");
        selectedMeta_->setWordWrap(true);
        selectedDescription_ = makeLabel("", "muted");
        selectedDescription_->setWordWrap(true);
        detailLayout->addWidget(selectedTitle_);
        detailLayout->addWidget(selectedMeta_);
        detailLayout->addWidget(selectedDescription_);
        detailLayout->addSpacing(6);
        detailLayout->addWidget(makeLabel("Place a bid", "panelTitle"));
        bidAmountEdit_ = new QLineEdit;
        bidAmountEdit_->setPlaceholderText("Amount, e.g. 125.00");
        placeBidButton_ = new QPushButton("Place bid");
        placeBidButton_->setObjectName("primary");
        detailLayout->addWidget(bidAmountEdit_);
        detailLayout->addWidget(placeBidButton_);
        detailLayout->addSpacing(6);
        detailLayout->addWidget(makeLabel("Bid history", "panelTitle"));
        historyTable_ = makeTable({"Bidder", "Amount", "Time"});
        historyTable_->setMinimumHeight(170);
        detailLayout->addWidget(historyTable_, 1);
        content->addWidget(detail, 1);
        layout->addLayout(content, 1);

        connect(refresh, &QPushButton::clicked, this, [this]() { refreshAll(); });
        connect(deposit, &QPushButton::clicked, this, [this]() { depositCredits(); });
        connect(create, &QPushButton::clicked, this, [this]() { createAuction(); });
        connect(audit, &QPushButton::clicked, this, [this]() { showAuditReport(); });
        connect(logout, &QPushButton::clicked, this, [this]() { logoutUser(); });
        connect(placeBidButton_, &QPushButton::clicked, this, [this]() { placeBid(); });
        connect(auctionTable_, &QTableWidget::itemSelectionChanged, this, [this]() { selectionChanged(); });
        connect(publicAuctions_, &QTableWidget::itemSelectionChanged, this, [this]() { /* guest listing only */ });
        return page;
    }

    QLabel* addStatCard(QHBoxLayout* parent, const QString& title, const QString& value)
    {
        auto* frame = makePanel();
        auto* layout = new QVBoxLayout(frame);
        layout->setContentsMargins(16, 12, 16, 12);
        layout->addWidget(makeLabel(title, "eyebrow"));
        auto* valueLabel = makeLabel(value, "statValue");
        layout->addWidget(valueLabel);
        parent->addWidget(frame, 1);
        return valueLabel;
    }

    void loginUser()
    {
        try
        {
            currentUser_ = userManager_.authenticate(usernameEdit_->text().trimmed().toStdString(),
                                                     passwordEdit_->text().toStdString());
            pages_->setCurrentIndex(1);
            passwordEdit_->clear();
            statusBar()->showMessage("Signed in successfully.", 4000);
            refreshAll();
        }
        catch (const std::exception& ex)
        {
            QMessageBox::warning(this, "Login failed", QString::fromUtf8(ex.what()));
        }
    }

    void registerUser()
    {
        try
        {
            const auto role = static_cast<Role>(roleCombo_->currentData().toInt());
            auto created = userManager_.registerUserStrict(usernameEdit_->text().trimmed().toStdString(),
                                                           passwordEdit_->text().toStdString(), role);
            passwordEdit_->clear();
            QMessageBox::information(this, "Account created",
                QString("Created %1 account for %2 (ID %3). You can now log in.")
                    .arg(qstr(created->getRoleName()))
                    .arg(qstr(created->getUsername()))
                    .arg(created->getUserId()));
            statusBar()->showMessage("Account registered.", 4000);
            refreshAll();
        }
        catch (const std::exception& ex)
        {
            QMessageBox::warning(this, "Registration failed", QString::fromUtf8(ex.what()));
        }
    }

    void logoutUser()
    {
        currentUser_.reset();
        pages_->setCurrentIndex(0);
        sessionLabel_->setText("GUEST SESSION");
        statusBar()->showMessage("You have been logged out.", 3500);
        refreshAll();
    }

    void depositCredits()
    {
        if (!currentUser_ || currentUser_->getRole() != Role::BUYER) return;
        try
        {
            userManager_.depositBuyerCredits(currentUser_->getUserId(), Money(10000));
            statusBar()->showMessage("Added $100.00 in simulated credits.", 4000);
            refreshAll();
        }
        catch (const std::exception& ex)
        {
            QMessageBox::warning(this, "Deposit failed", QString::fromUtf8(ex.what()));
        }
    }

    void createAuction()
    {
        if (!currentUser_ || !currentUser_->canCreateAuction()) return;

        QDialog dialog(this);
        dialog.setWindowTitle("Create auction listing");
        dialog.resize(480, 390);
        auto* form = new QFormLayout(&dialog);
        auto* title = new QLineEdit;
        auto* description = new QTextEdit;
        description->setMaximumHeight(85);
        auto* type = new QComboBox;
        type->addItem("English auction", static_cast<int>(AuctionType::ENGLISH));
        type->addItem("Reserve-price auction", static_cast<int>(AuctionType::RESERVE));
        auto* start = new QLineEdit("100.00");
        auto* reserve = new QLineEdit("150.00");
        auto* increment = new QLineEdit("5.00");
        auto* duration = new QSpinBox;
        duration->setRange(5, 86400);
        duration->setValue(300);
        duration->setSuffix(" seconds");
        form->addRow("Title", title);
        form->addRow("Description", description);
        form->addRow("Auction type", type);
        form->addRow("Starting price ($)", start);
        form->addRow("Reserve price ($)", reserve);
        form->addRow("Minimum increment ($)", increment);
        form->addRow("Duration", duration);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        form->addRow(buttons);
        connect(type, QOverload<int>::of(&QComboBox::currentIndexChanged), &dialog,
                [reserve](int index) { reserve->setEnabled(index == 1); });
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        if (dialog.exec() != QDialog::Accepted) return;

        try
        {
            const auto auctionType = static_cast<AuctionType>(type->currentData().toInt());
            const Money starting = Money::fromString(start->text().toStdString());
            const Money reservePrice = auctionType == AuctionType::RESERVE
                ? Money::fromString(reserve->text().toStdString()) : Money(0);
            const Money minIncrement = Money::fromString(increment->text().toStdString());
            const int id = auctionManager_.createAuction(currentUser_->getUserId(), auctionType,
                title->text().trimmed().toStdString(), description->toPlainText().toStdString(),
                starting, reservePrice, minIncrement, duration->value());
            statusBar()->showMessage(QString("Auction #%1 created.").arg(id), 5000);
            refreshAll();
        }
        catch (const std::exception& ex)
        {
            QMessageBox::warning(this, "Auction creation failed", QString::fromUtf8(ex.what()));
        }
    }

    void placeBid()
    {
        if (!currentUser_ || !currentUser_->canBid())
        {
            QMessageBox::information(this, "Buyer account required", "Log in with a buyer account to place bids.");
            return;
        }
        if (selectedAuctionId_ <= 0)
        {
            QMessageBox::information(this, "Select an auction", "Select an auction from the marketplace first.");
            return;
        }
        try
        {
            const Money amount = Money::fromString(bidAmountEdit_->text().trimmed().toStdString());
            const Bid bid = auctionManager_.placeBid(selectedAuctionId_, currentUser_->getUserId(), amount);
            bidAmountEdit_->clear();
            statusBar()->showMessage(QString("Bid #%1 accepted at %2.").arg(bid.getBidId()).arg(moneyText(bid.getAmount())), 5000);
            refreshAll();
        }
        catch (const std::exception& ex)
        {
            QMessageBox::warning(this, "Bid not accepted", QString::fromUtf8(ex.what()));
        }
    }

    void showAuditReport()
    {
        QDialog dialog(this);
        dialog.setWindowTitle("BidSphere audit report");
        dialog.resize(720, 520);
        auto* layout = new QVBoxLayout(&dialog);
        auto* report = new QTextEdit;
        report->setReadOnly(true);
        report->setPlainText(qstr(auctionManager_.getAuditReport()));
        layout->addWidget(report);
        auto* close = new QPushButton("Close");
        layout->addWidget(close, 0, Qt::AlignRight);
        connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
        dialog.exec();
    }

    void fillAuctionTable(QTableWidget* table, const std::vector<AuctionSummary>& rows, bool dashboard)
    {
        const int previousId = dashboard ? selectedAuctionId_ : 0;
        const QSignalBlocker blocker(table);
        table->setRowCount(static_cast<int>(rows.size()));
        for (int r = 0; r < static_cast<int>(rows.size()); ++r)
        {
            const auto& a = rows[static_cast<std::size_t>(r)];
            const QString remaining = a.status == AuctionStatus::OPEN
                ? QString("%1s").arg(a.remainingSeconds) : "—";
            if (dashboard)
            {
                table->setItem(r, 0, cell(QString::number(a.auctionId), a.auctionId));
                table->setItem(r, 1, cell(qstr(a.title)));
                table->setItem(r, 2, cell(qstr(a.sellerUsername)));
                table->setItem(r, 3, cell(qstr(a.typeName)));
                table->setItem(r, 4, cell(moneyText(a.currentPrice)));
                table->setItem(r, 5, cell(moneyText(a.minimumNextBid)));
                table->setItem(r, 6, cell(qstr(a.statusName)));
                table->setItem(r, 7, cell(remaining));
            }
            else
            {
                table->setItem(r, 0, cell(QString::number(a.auctionId), a.auctionId));
                table->setItem(r, 1, cell(qstr(a.title)));
                table->setItem(r, 2, cell(qstr(a.sellerUsername)));
                table->setItem(r, 3, cell(qstr(a.typeName)));
                table->setItem(r, 4, cell(moneyText(a.currentPrice)));
                table->setItem(r, 5, cell(qstr(a.statusName)));
                table->setItem(r, 6, cell(remaining));
            }
            if (a.status == AuctionStatus::CLOSED)
            {
                for (int c = 0; c < table->columnCount(); ++c)
                    table->item(r, c)->setForeground(QColor("#91a1b7"));
            }
        }
        table->resizeColumnsToContents();
        table->horizontalHeader()->setStretchLastSection(true);

        if (dashboard && previousId > 0)
        {
            for (int r = 0; r < table->rowCount(); ++r)
            {
                if (table->item(r, 0)->data(Qt::UserRole).toInt() == previousId)
                {
                    table->selectRow(r);
                    break;
                }
            }
        }
    }

    void refreshAll()
    {
        try
        {
            homeRows_ = auctionManager_.listAuctions(false);
            fillAuctionTable(publicAuctions_, homeRows_, false);
            if (!currentUser_)
            {
                pages_->setCurrentIndex(0);
                return;
            }

            currentUser_ = userManager_.getUserSharedById(currentUser_->getUserId());
            if (!currentUser_)
            {
                logoutUser();
                return;
            }
            sessionLabel_->setText(QString("SIGNED IN  ·  %1").arg(qstr(currentUser_->getUsername())));
            welcomeLabel_->setText(QString("Welcome, %1").arg(qstr(currentUser_->getUsername())));
            roleStat_->setText(qstr(currentUser_->getRoleName()));
            if (auto buyer = std::dynamic_pointer_cast<Buyer>(currentUser_))
            {
                balanceStat_->setText(moneyText(buyer->getBalance()));
                activityStat_->setText(QString("%1 bids placed").arg(buyer->getBidsPlacedCount()));
            }
            else if (auto seller = std::dynamic_pointer_cast<Seller>(currentUser_))
            {
                balanceStat_->setText(moneyText(seller->getTotalSettledSales()));
                activityStat_->setText(QString("%1 listings created").arg(seller->getListingsCreatedCount()));
            }

            dashboardRows_ = auctionManager_.listAuctions(false);
            fillAuctionTable(auctionTable_, dashboardRows_, true);
            const bool buyerMode = currentUser_->canBid();
            depositButtonVisible(buyerMode);
            createButtonVisible(currentUser_->canCreateAuction());
            placeBidButton_->setEnabled(buyerMode && selectedAuctionId_ > 0);
            pages_->setCurrentIndex(1);
            if (selectedAuctionId_ > 0) refreshSelectedAuction();
        }
        catch (const std::exception& ex)
        {
            statusBar()->showMessage(QString("Refresh error: %1").arg(QString::fromUtf8(ex.what())), 5000);
        }
    }

    void depositButtonVisible(bool visible)
    {
        const QList<QPushButton*> buttons = findChildren<QPushButton*>();
        for (auto* button : buttons)
            if (button->text() == "+$100 credits") button->setVisible(visible);
    }

    void createButtonVisible(bool visible)
    {
        const QList<QPushButton*> buttons = findChildren<QPushButton*>();
        for (auto* button : buttons)
            if (button->text() == "Create auction") button->setVisible(visible);
    }

    void selectionChanged()
    {
        const int row = auctionTable_->currentRow();
        if (row < 0 || !auctionTable_->item(row, 0)) return;
        selectedAuctionId_ = auctionTable_->item(row, 0)->data(Qt::UserRole).toInt();
        placeBidButton_->setEnabled(currentUser_ && currentUser_->canBid());
        refreshSelectedAuction();
    }

    void refreshSelectedAuction()
    {
        if (selectedAuctionId_ <= 0) return;
        try
        {
            const auto summary = auctionManager_.getAuctionSummary(selectedAuctionId_);
            selectedTitle_->setText(qstr(summary.title));
            selectedMeta_->setText(QString("#%1 · %2 · %3\nSeller: %4\nCurrent: %5 · Next bid: %6\nStatus: %7 · %8s remaining")
                .arg(summary.auctionId).arg(qstr(summary.typeName)).arg(qstr(summary.statusName))
                .arg(qstr(summary.sellerUsername)).arg(moneyText(summary.currentPrice))
                .arg(moneyText(summary.minimumNextBid)).arg(qstr(summary.statusName))
                .arg(summary.remainingSeconds));
            selectedDescription_->setText(qstr(summary.description));
            const auto bids = auctionManager_.getBidHistory(selectedAuctionId_);
            historyTable_->setRowCount(static_cast<int>(bids.size()));
            for (int r = 0; r < static_cast<int>(bids.size()); ++r)
            {
                const auto& bid = bids[static_cast<std::size_t>(r)];
                historyTable_->setItem(r, 0, cell(qstr(bid.getBidderUsername())));
                historyTable_->setItem(r, 1, cell(moneyText(bid.getAmount())));
                historyTable_->setItem(r, 2, cell(qstr(bid.formattedTimestamp())));
            }
            historyTable_->resizeColumnsToContents();
        }
        catch (const std::exception& ex)
        {
            selectedTitle_->setText("Auction unavailable");
            selectedMeta_->setText(QString::fromUtf8(ex.what()));
            historyTable_->setRowCount(0);
        }
    }
};

} // namespace

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName("BidSphere");
    QApplication::setOrganizationName("BidSphere Project");

    try
    {
        BidSphereWindow window;
        window.show();
        return app.exec();
    }
    catch (const std::exception& ex)
    {
        QMessageBox::critical(nullptr, "BidSphere startup failed", QString::fromUtf8(ex.what()));
        return 1;
    }
}
