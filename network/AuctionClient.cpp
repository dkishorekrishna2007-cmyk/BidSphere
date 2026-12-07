#include "AuctionClient.h"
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

#include <sstream>

namespace bidsphere
{

namespace
{

struct WsaClientRuntime
{
    WsaClientRuntime()
    {
        WSADATA wsa{};
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0)
        {
            throw NetworkException("WSAStartup failed in AuctionClient.");
        }
    }
    ~WsaClientRuntime() noexcept
    {
        WSACleanup();
    }
};

void ensureClientWsa()
{
    static WsaClientRuntime instance;
    (void)instance;
}

} // namespace

AuctionClient::AuctionClient()
    : socket_(static_cast<std::uintptr_t>(INVALID_SOCKET)),
      connected_(false)
{
    ensureClientWsa();
}

AuctionClient::~AuctionClient() noexcept
{
    this->disconnect();
}

void AuctionClient::connectTo(const std::string& host, std::uint16_t port)
{
    this->disconnect();

    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET)
    {
        throw NetworkException("Failed to create client TCP socket.");
    }

    DWORD timeoutMs = 5000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));

    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(port);
    if (inet_pton(AF_INET, host.c_str(), &serverAddr.sin_addr) != 1)
    {
        closesocket(s);
        throw NetworkException("Invalid server IP address: " + host);
    }

    if (connect(s, reinterpret_cast<sockaddr*>(&serverAddr), sizeof(serverAddr)) == SOCKET_ERROR)
    {
        int err = WSAGetLastError();
        closesocket(s);
        throw NetworkException("Failed to connect to " + host + ":" +
                               std::to_string(port) + " (WSA " + std::to_string(err) + ")");
    }

    this->socket_ = static_cast<std::uintptr_t>(s);
    this->connected_ = true;
}

void AuctionClient::disconnect() noexcept
{
    if (this->connected_)
    {
        SOCKET s = static_cast<SOCKET>(this->socket_);
        if (s != INVALID_SOCKET)
        {
            try
            {
                writeAll(this->socket_, "QUIT\n");
            }
            catch (...)
            {
            }
            closesocket(s);
        }
        this->socket_ = static_cast<std::uintptr_t>(INVALID_SOCKET);
        this->connected_ = false;
    }
}

bool AuctionClient::isConnected() const noexcept
{
    return this->connected_;
}

bool AuctionClient::writeAll(std::uintptr_t sockVal, const std::string& data)
{
    SOCKET s = static_cast<SOCKET>(sockVal);
    std::size_t total = 0;
    while (total < data.size())
    {
        int n = send(s, data.data() + total, static_cast<int>(data.size() - total), 0);
        if (n <= 0)
        {
            return false;
        }
        total += static_cast<std::size_t>(n);
    }
    return true;
}

std::string AuctionClient::readLine(std::uintptr_t sockVal)
{
    SOCKET s = static_cast<SOCKET>(sockVal);
    std::string line;
    while (true)
    {
        char ch = '\0';
        int n = recv(s, &ch, 1, 0);
        if (n <= 0)
        {
            throw NetworkException("Connection closed or timed out while reading from server.");
        }
        if (ch == '\n')
        {
            if (!line.empty() && line.back() == '\r')
            {
                line.pop_back();
            }
            return line;
        }
        line.push_back(ch);
        if (line.size() > 16384)
        {
            throw NetworkException("Server response line exceeded maximum frame size.");
        }
    }
}

std::string AuctionClient::sendSingleCommand(const std::string& commandLine)
{
    if (!this->connected_)
    {
        throw NetworkException("Client is not connected to server.");
    }
    if (!writeAll(this->socket_, commandLine + "\n"))
    {
        this->disconnect();
        throw NetworkException("Failed to send command to server.");
    }

    std::string response = readLine(this->socket_);
    if (response.rfind("OK ", 0) == 0)
    {
        return response.substr(3);
    }
    if (response == "OK")
    {
        return "";
    }
    if (response.rfind("ERR ", 0) == 0)
    {
        throw AuctionException(response.substr(4));
    }
    throw NetworkException("Malformed server response: " + response);
}

std::vector<std::string> AuctionClient::sendMultiLineCommand(const std::string& commandLine)
{
    std::string header = this->sendSingleCommand(commandLine);
    int count = 0;
    try
    {
        count = std::stoi(header);
    }
    catch (...)
    {
        throw NetworkException("Invalid multi-line response count: " + header);
    }

    std::vector<std::string> rows;
    rows.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i)
    {
        rows.push_back(readLine(this->socket_));
    }
    std::string footer = readLine(this->socket_);
    if (footer != "END")
    {
        throw NetworkException("Expected END terminator in multi-line response.");
    }
    return rows;
}

std::string AuctionClient::ping()
{
    return this->sendSingleCommand("PING");
}

std::pair<int, Role> AuctionClient::registerUser(const std::string& username,
                                                 const std::string& password,
                                                 Role role)
{
    if (username.empty() || password.empty() ||
        username.find_first_of(" \t\r\n|") != std::string::npos ||
        password.find_first_of(" \t\r\n") != std::string::npos)
    {
        throw ValidationException("Username and password must be non-empty and contain no spaces.");
    }
    std::string roleStr = (role == Role::SELLER) ? "SELLER" : "BUYER";
    std::string payload = this->sendSingleCommand(
        "REGISTER " + username + " " + password + " " + roleStr);
    auto parts = protocol::splitPipe(payload);
    if (parts.size() < 2)
    {
        throw NetworkException("Malformed REGISTER response.");
    }
    return {std::stoi(parts[0]), parts[1] == "SELLER" ? Role::SELLER : Role::BUYER};
}

RemoteUserSession AuctionClient::login(const std::string& username, const std::string& password)
{
    if (username.empty() || password.empty() ||
        username.find_first_of(" \t\r\n|") != std::string::npos ||
        password.find_first_of(" \t\r\n") != std::string::npos)
    {
        throw ValidationException("Username and password must be non-empty and contain no spaces.");
    }
    std::string payload = this->sendSingleCommand("LOGIN " + username + " " + password);
    auto parts = protocol::splitPipe(payload);
    if (parts.size() < 4)
    {
        throw NetworkException("Malformed LOGIN response.");
    }
    RemoteUserSession session;
    session.userId = std::stoi(parts[0]);
    session.username = parts[1];
    session.role = (parts[2] == "SELLER") ? Role::SELLER : Role::BUYER;
    session.balance = Money(std::stoll(parts[3]));
    return session;
}

Money AuctionClient::depositCredits(Money amount)
{
    std::string payload = this->sendSingleCommand(
        "DEPOSIT " + std::to_string(amount.minorUnits()));
    return Money(std::stoll(payload));
}

std::vector<AuctionSummary> AuctionClient::listAuctions()
{
    auto rows = this->sendMultiLineCommand("LIST");
    std::vector<AuctionSummary> list;
    list.reserve(rows.size());
    for (const auto& row : rows)
    {
        auto p = protocol::splitPipe(row);
        if (p.size() < 13)
        {
            continue;
        }
        AuctionSummary s;
        s.auctionId = std::stoi(p[0]);
        s.sellerUsername = p[1];
        s.title = p[2];
        s.typeName = p[3];
        s.type = (p[3] == "RESERVE") ? AuctionType::RESERVE : AuctionType::ENGLISH;
        s.startingPrice = Money(std::stoll(p[4]));
        s.reservePrice = Money(std::stoll(p[5]));
        s.minIncrement = Money(std::stoll(p[6]));
        s.currentPrice = Money(std::stoll(p[7]));
        s.minimumNextBid = Money(std::stoll(p[8]));
        s.statusName = p[9];
        s.status = (p[9] == "CLOSED") ? AuctionStatus::CLOSED : AuctionStatus::OPEN;
        s.remainingSeconds = std::stoll(p[10]);
        s.winnerUsername = p[11];
        s.bidCount = static_cast<std::size_t>(std::stoull(p[12]));
        list.push_back(std::move(s));
    }
    return list;
}

int AuctionClient::createAuction(AuctionType type,
                                 const std::string& title,
                                 const std::string& description,
                                 Money startingPrice,
                                 Money reservePrice,
                                 Money minIncrement,
                                 long long durationSeconds)
{
    std::ostringstream oss;
    oss << "CREATE "
        << (type == AuctionType::RESERVE ? "RESERVE" : "ENGLISH") << "|"
        << startingPrice.minorUnits() << "|"
        << reservePrice.minorUnits() << "|"
        << minIncrement.minorUnits() << "|"
        << durationSeconds << "|"
        << protocol::sanitizeField(title) << "|"
        << protocol::sanitizeField(description);
    std::string payload = this->sendSingleCommand(oss.str());
    return std::stoi(payload);
}

std::pair<int, Money> AuctionClient::placeBid(int auctionId, Money amount)
{
    std::string payload = this->sendSingleCommand(
        "BID " + std::to_string(auctionId) + " " + std::to_string(amount.minorUnits()));
    auto p = protocol::splitPipe(payload);
    if (p.size() < 2)
    {
        throw NetworkException("Malformed BID response.");
    }
    return {std::stoi(p[0]), Money(std::stoll(p[1]))};
}

std::vector<RemoteBidInfo> AuctionClient::getBidHistory(int auctionId)
{
    auto rows = this->sendMultiLineCommand("HISTORY " + std::to_string(auctionId));
    std::vector<RemoteBidInfo> history;
    history.reserve(rows.size());
    for (const auto& row : rows)
    {
        auto p = protocol::splitPipe(row);
        if (p.size() < 4)
        {
            continue;
        }
        RemoteBidInfo info;
        info.bidId = std::stoi(p[0]);
        info.bidderUsername = p[1];
        info.amount = Money(std::stoll(p[2]));
        info.timestamp = p[3];
        history.push_back(std::move(info));
    }
    return history;
}

} // namespace bidsphere
