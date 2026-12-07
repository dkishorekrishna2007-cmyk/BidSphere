#include "AuctionServer.h"
#include "Protocol.h"
#include "../exceptions/BidSphereException.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <sstream>

namespace bidsphere
{

namespace
{

struct ClientSocketGuard
{
    explicit ClientSocketGuard(SOCKET value) noexcept : socket(value) {}
    ~ClientSocketGuard() noexcept
    {
        if (socket != INVALID_SOCKET)
        {
            closesocket(socket);
        }
    }
    SOCKET socket;
};

struct WsaServerRuntime
{
    WsaServerRuntime()
    {
        WSADATA wsa{};
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
        {
            throw NetworkException("WSAStartup failed in AuctionServer.");
        }
    }
    ~WsaServerRuntime() noexcept
    {
        WSACleanup();
    }
};

WsaServerRuntime& ensureWsaInitialized()
{
    static WsaServerRuntime instance;
    return instance;
}

std::string eventTypeName(EventType t)
{
    switch (t)
    {
    case EventType::USER_REGISTERED: return "USER_REGISTERED";
    case EventType::AUCTION_CREATED: return "AUCTION_CREATED";
    case EventType::BID_PLACED: return "BID_PLACED";
    case EventType::AUCTION_CLOSED: return "AUCTION_CLOSED";
    }
    return "UNKNOWN";
}

} // namespace

AuctionServer::AuctionServer(UserManager& userManager,
                             AuctionManager& auctionManager,
                             EventBus& eventBus,
                             std::uint16_t port,
                             std::string bindHost)
    : userManager_(userManager),
      auctionManager_(auctionManager),
      eventBus_(eventBus),
      bindHost_(std::move(bindHost)),
      port_(port),
      listenSocket_(static_cast<std::uintptr_t>(INVALID_SOCKET)),
      running_(false)
{
    ensureWsaInitialized();
    this->eventSubId_ = this->eventBus_.subscribe(
        [this](const AuctionEvent& ev)
        {
            std::lock_guard<std::mutex> lock(this->eventsMutex_);
            this->recentEvents_.push_back(SequencedEvent{this->nextEventSeq_++, ev});
            if (this->recentEvents_.size() > 200)
            {
                this->recentEvents_.pop_front();
            }
        });
}

AuctionServer::~AuctionServer() noexcept
{
    this->eventBus_.unsubscribe(this->eventSubId_);
    this->stop();
}

void AuctionServer::start()
{
    if (this->running_.load())
    {
        return;
    }

    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET)
    {
        throw NetworkException("Failed to create TCP listening socket.");
    }

    int opt = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(this->port_);
    if (inet_pton(AF_INET, this->bindHost_.c_str(), &addr.sin_addr) != 1)
    {
        closesocket(s);
        throw NetworkException("Invalid bind IP address: " + this->bindHost_);
    }

    if (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR)
    {
        int err = WSAGetLastError();
        closesocket(s);
        throw NetworkException("TCP bind failed on " + this->bindHost_ + ":" +
                               std::to_string(this->port_) + " (WSA " + std::to_string(err) + ")");
    }

    if (listen(s, SOMAXCONN) == SOCKET_ERROR)
    {
        int err = WSAGetLastError();
        closesocket(s);
        throw NetworkException("TCP listen failed (WSA " + std::to_string(err) + ")");
    }

    sockaddr_in actualAddr{};
    int len = sizeof(actualAddr);
    if (getsockname(s, reinterpret_cast<sockaddr*>(&actualAddr), &len) == 0)
    {
        this->port_ = ntohs(actualAddr.sin_port);
    }

    this->listenSocket_ = static_cast<std::uintptr_t>(s);
    this->running_.store(true);
    this->acceptThread_ = std::thread(&AuctionServer::acceptLoop, this);
}

void AuctionServer::stop() noexcept
{
    const bool wasRunning = this->running_.exchange(false);
    if (wasRunning)
    {
        SOCKET s = static_cast<SOCKET>(this->listenSocket_);
        if (s != INVALID_SOCKET)
        {
            closesocket(s);
            this->listenSocket_ = static_cast<std::uintptr_t>(INVALID_SOCKET);
        }
    }

    if (this->acceptThread_.joinable() &&
        this->acceptThread_.get_id() != std::this_thread::get_id())
    {
        this->acceptThread_.join();
    }
    this->reapFinishedClientThreads(true);
}

void AuctionServer::reapFinishedClientThreads(bool joinAll) noexcept
{
    // Move and join one worker at a time so cleanup itself does not need an
    // allocation. This matters in noexcept shutdown paths under memory pressure.
    for (;;)
    {
        std::thread workerToJoin;
        {
            std::lock_guard<std::mutex> lock(this->clientThreadsMutex_);
            auto it = std::find_if(
                this->clientThreads_.begin(), this->clientThreads_.end(),
                [joinAll](const ClientWorker& worker)
                {
                    return joinAll || (worker.finished && worker.finished->load());
                });
            if (it == this->clientThreads_.end())
            {
                break;
            }
            workerToJoin = std::move(it->thread);
            this->clientThreads_.erase(it);
        }

        if (workerToJoin.joinable())
        {
            try
            {
                if (workerToJoin.get_id() == std::this_thread::get_id())
                {
                    workerToJoin.detach();
                }
                else
                {
                    workerToJoin.join();
                }
            }
            catch (...)
            {
                // A join failure must not let a joinable std::thread destructor
                // terminate the process during best-effort cleanup.
                if (workerToJoin.joinable())
                {
                    try { workerToJoin.detach(); } catch (...) {}
                }
            }
        }
    }
}

bool AuctionServer::isRunning() const noexcept
{
    return this->running_.load();
}

std::uint16_t AuctionServer::getBoundPort() const noexcept
{
    return this->port_;
}

bool AuctionServer::sendAll(std::uintptr_t sockVal, const std::string& data)
{
    SOCKET s = static_cast<SOCKET>(sockVal);
    std::size_t sentTotal = 0;
    while (sentTotal < data.size())
    {
        int sent = send(s, data.data() + sentTotal,
                        static_cast<int>(data.size() - sentTotal), 0);
        if (sent <= 0)
        {
            return false;
        }
        sentTotal += static_cast<std::size_t>(sent);
    }
    return true;
}

bool AuctionServer::recvLine(std::uintptr_t sockVal, std::string& outLine, int timeoutMs)
{
    SOCKET s = static_cast<SOCKET>(sockVal);
    outLine.clear();

    while (true)
    {
        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(s, &readSet);

        timeval tv{};
        tv.tv_sec = timeoutMs / 1000;
        tv.tv_usec = (timeoutMs % 1000) * 1000;

        int ready = select(0, &readSet, nullptr, nullptr, &tv);
        if (ready == 0)
        {
            // Timeout without closing: return true with special empty? No, distinguish timeout vs disconnect
            // Keep waiting unless caller checks running_ via separate loop
            return false;
        }
        if (ready < 0)
        {
            return false;
        }

        char ch = '\0';
        int n = recv(s, &ch, 1, 0);
        if (n <= 0)
        {
            return false;
        }
        if (ch == '\n')
        {
            if (!outLine.empty() && outLine.back() == '\r')
            {
                outLine.pop_back();
            }
            return true;
        }
        outLine.push_back(ch);
        if (outLine.size() > 8192)
        {
            return false;
        }
    }
}

void AuctionServer::acceptLoop()
{
    const SOCKET listenSock = static_cast<SOCKET>(this->listenSocket_);
    while (this->running_.load())
    {
        this->reapFinishedClientThreads(false);

        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(listenSock, &readSet);

        timeval tv{};
        tv.tv_sec = 0;
        tv.tv_usec = 200000; // 200 ms poll for clean shutdown and worker reaping

        int ready = select(0, &readSet, nullptr, nullptr, &tv);
        if (ready <= 0)
        {
            continue;
        }

        sockaddr_in clientAddr{};
        int addrLen = sizeof(clientAddr);
        SOCKET clientSock = accept(listenSock, reinterpret_cast<sockaddr*>(&clientAddr), &addrLen);
        if (clientSock == INVALID_SOCKET)
        {
            continue;
        }

        ClientWorker worker;
        try
        {
            worker.finished = std::make_shared<std::atomic<bool>>(false);
            const auto finished = worker.finished;
            worker.thread = std::thread(
                [this, socketValue = static_cast<std::uintptr_t>(clientSock), finished]()
                {
                    try
                    {
                        this->handleClient(socketValue);
                    }
                    catch (...)
                    {
                        // A client-specific failure must not terminate the server process.
                    }
                    finished->store(true);
                });

            std::lock_guard<std::mutex> lock(this->clientThreadsMutex_);
            this->clientThreads_.push_back(std::move(worker));
        }
        catch (...)
        {
            if (worker.thread.joinable())
            {
                shutdown(clientSock, SD_BOTH);
                try
                {
                    worker.thread.join();
                }
                catch (...)
                {
                }
            }
            else
            {
                closesocket(clientSock);
            }
        }
    }
}

void AuctionServer::handleClient(std::uintptr_t clientSockVal)
{
    SOCKET clientSock = static_cast<SOCKET>(clientSockVal);
    ClientSocketGuard socketGuard(clientSock);
    int sessionUserId = 0;

    while (this->running_.load())
    {
        // Wait up to 250ms per poll so server shutdown doesn't block
        fd_set readSet;
        FD_ZERO(&readSet);
        FD_SET(clientSock, &readSet);

        timeval tv{};
        tv.tv_sec = 0;
        tv.tv_usec = 250000;
        int ready = select(0, &readSet, nullptr, nullptr, &tv);
        if (ready == 0)
        {
            continue;
        }
        if (ready < 0)
        {
            break;
        }

        std::string line;
        if (!recvLine(clientSockVal, line, 2000))
        {
            break;
        }
        if (line.empty())
        {
            continue;
        }

        std::string response = this->processCommand(line, sessionUserId);
        if (!sendAll(clientSockVal, response))
        {
            break;
        }
        if (line == "QUIT")
        {
            break;
        }
    }

}

std::string AuctionServer::processCommand(const std::string& line, int& sessionUserId)
{
    try
    {
        std::istringstream iss(line);
        std::string cmd;
        iss >> cmd;

        if (cmd == "PING")
        {
            return "OK PONG\n";
        }
        if (cmd == "QUIT")
        {
            return "OK BYE\n";
        }
        if (cmd == "REGISTER")
        {
            std::string username;
            std::string password;
            std::string roleStr;
            if (!(iss >> username >> password >> roleStr))
            {
                return "ERR Usage: REGISTER <username> <password> <BUYER|SELLER>\n";
            }
            Role role = (roleStr == "SELLER") ? Role::SELLER : Role::BUYER;
            if (roleStr != "BUYER" && roleStr != "SELLER")
            {
                return "ERR Role must be BUYER or SELLER\n";
            }
            auto user = this->userManager_.registerUserStrict(username, password, role);
            this->eventBus_.publish(AuctionEvent{
                EventType::USER_REGISTERED,
                user->getUserId(),
                "Registered " + user->getRoleName() + " " + user->getUsername()});
            return "OK " + std::to_string(user->getUserId()) + "|" + user->getRoleName() + "\n";
        }
        if (cmd == "LOGIN")
        {
            std::string username;
            std::string password;
            if (!(iss >> username >> password))
            {
                return "ERR Usage: LOGIN <username> <password>\n";
            }
            auto user = this->userManager_.authenticate(username, password);
            sessionUserId = user->getUserId();
            std::int64_t balanceCents = 0;
            if (auto buyer = std::dynamic_pointer_cast<Buyer>(user))
            {
                balanceCents = buyer->getBalance().minorUnits();
            }
            return "OK " + std::to_string(user->getUserId()) + "|" +
                   user->getUsername() + "|" + user->getRoleName() + "|" +
                   std::to_string(balanceCents) + "\n";
        }
        if (cmd == "DEPOSIT")
        {
            if (sessionUserId <= 0)
            {
                return "ERR Not authenticated\n";
            }
            std::int64_t cents = 0;
            if (!(iss >> cents))
            {
                return "ERR Usage: DEPOSIT <amountCents>\n";
            }
            this->userManager_.depositBuyerCredits(sessionUserId, Money(cents));
            auto buyer = std::dynamic_pointer_cast<Buyer>(
                this->userManager_.getUserSharedById(sessionUserId));
            return "OK " + std::to_string(buyer->getBalance().minorUnits()) + "\n";
        }
        if (cmd == "LIST")
        {
            auto list = this->auctionManager_.listAuctions(false);
            std::ostringstream oss;
            oss << "OK " << list.size() << "\n";
            for (const auto& a : list)
            {
                oss << a.auctionId << "|"
                    << protocol::sanitizeField(a.sellerUsername) << "|"
                    << protocol::sanitizeField(a.title) << "|"
                    << a.typeName << "|"
                    << a.startingPrice.minorUnits() << "|"
                    << a.reservePrice.minorUnits() << "|"
                    << a.minIncrement.minorUnits() << "|"
                    << a.currentPrice.minorUnits() << "|"
                    << a.minimumNextBid.minorUnits() << "|"
                    << a.statusName << "|"
                    << a.remainingSeconds << "|"
                    << protocol::sanitizeField(a.winnerUsername) << "|"
                    << a.bidCount << "\n";
            }
            oss << "END\n";
            return oss.str();
        }
        if (cmd == "CREATE")
        {
            if (sessionUserId <= 0)
            {
                return "ERR Not authenticated\n";
            }
            std::string rest;
            std::getline(iss, rest);
            if (!rest.empty() && rest.front() == ' ')
            {
                rest.erase(rest.begin());
            }
            auto parts = protocol::splitPipe(rest);
            if (parts.size() < 7)
            {
                return "ERR Usage: CREATE <ENGLISH|RESERVE>|<startCents>|<reserveCents>|<minIncCents>|<durationSec>|<title>|<description>\n";
            }
            AuctionType type = (parts[0] == "RESERVE") ? AuctionType::RESERVE : AuctionType::ENGLISH;
            if (parts[0] != "ENGLISH" && parts[0] != "RESERVE")
            {
                return "ERR Auction type must be ENGLISH or RESERVE\n";
            }
            Money startPrice(std::stoll(parts[1]));
            Money reservePrice(std::stoll(parts[2]));
            Money minInc(std::stoll(parts[3]));
            long long durationSec = std::stoll(parts[4]);
            int id = this->auctionManager_.createAuction(
                sessionUserId, type, parts[5], parts[6],
                startPrice, reservePrice, minInc, durationSec);
            return "OK " + std::to_string(id) + "\n";
        }
        if (cmd == "BID")
        {
            if (sessionUserId <= 0)
            {
                return "ERR Not authenticated\n";
            }
            int auctionId = 0;
            std::int64_t amountCents = 0;
            if (!(iss >> auctionId >> amountCents))
            {
                return "ERR Usage: BID <auctionId> <amountCents>\n";
            }
            Bid b = this->auctionManager_.placeBid(auctionId, sessionUserId, Money(amountCents));
            return "OK " + std::to_string(b.getBidId()) + "|" +
                   std::to_string(b.getAmount().minorUnits()) + "\n";
        }
        if (cmd == "HISTORY")
        {
            int auctionId = 0;
            if (!(iss >> auctionId))
            {
                return "ERR Usage: HISTORY <auctionId>\n";
            }
            auto bids = this->auctionManager_.getBidHistory(auctionId);
            std::ostringstream oss;
            oss << "OK " << bids.size() << "\n";
            for (const auto& b : bids)
            {
                oss << b.getBidId() << "|"
                    << protocol::sanitizeField(b.getBidderUsername()) << "|"
                    << b.getAmount().minorUnits() << "|"
                    << b.formattedTimestamp() << "\n";
            }
            oss << "END\n";
            return oss.str();
        }
        if (cmd == "CLOSE_EXPIRED")
        {
            int closed = this->auctionManager_.closeExpiredAuctions();
            return "OK " + std::to_string(closed) + "\n";
        }
        if (cmd == "POLL_EVENTS")
        {
            std::uint64_t sinceSeq = 0;
            iss >> sinceSeq;
            std::lock_guard<std::mutex> lock(this->eventsMutex_);
            std::vector<SequencedEvent> matching;
            for (const auto& ev : this->recentEvents_)
            {
                if (ev.seq > sinceSeq)
                {
                    matching.push_back(ev);
                }
            }
            std::ostringstream oss;
            oss << "OK " << matching.size() << "\n";
            for (const auto& item : matching)
            {
                oss << item.seq << "|"
                    << eventTypeName(item.event.type) << "|"
                    << item.event.entityId << "|"
                    << protocol::sanitizeField(item.event.summary) << "\n";
            }
            oss << "END\n";
            return oss.str();
        }

        return "ERR Unknown command '" + cmd + "'\n";
    }
    catch (const BidSphereException& ex)
    {
        return std::string("ERR [") + ex.category() + "] " + ex.what() + "\n";
    }
    catch (const std::exception& ex)
    {
        return std::string("ERR ") + ex.what() + "\n";
    }
}

} // namespace bidsphere
