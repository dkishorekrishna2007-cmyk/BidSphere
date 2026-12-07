#ifndef BIDSPHERE_EXCEPTION_H
#define BIDSPHERE_EXCEPTION_H

#include <stdexcept>
#include <string>
#include <utility>

namespace bidsphere
{

/**
 * Base exception for all domain, persistence, networking, and validation errors.
 */
class BidSphereException : public std::runtime_error
{
private:
    std::string category_;

public:
    explicit BidSphereException(const std::string& message,
                                std::string category = "General")
        : std::runtime_error(message), category_(std::move(category))
    {
    }

    ~BidSphereException() noexcept override = default;

    const std::string& category() const noexcept
    {
        return this->category_;
    }
};

class AuthException : public BidSphereException
{
public:
    explicit AuthException(const std::string& message)
        : BidSphereException(message, "Auth")
    {
    }
};

class ValidationException : public BidSphereException
{
public:
    explicit ValidationException(const std::string& message)
        : BidSphereException(message, "Validation")
    {
    }
};

class AuctionException : public BidSphereException
{
public:
    explicit AuctionException(const std::string& message,
                              std::string category = "Auction")
        : BidSphereException(message, std::move(category))
    {
    }
};

class InvalidBidException : public AuctionException
{
public:
    explicit InvalidBidException(const std::string& message)
        : AuctionException(message, "InvalidBid")
    {
    }
};

class PersistenceException : public BidSphereException
{
public:
    explicit PersistenceException(const std::string& message)
        : BidSphereException(message, "Persistence")
    {
    }
};

class NetworkException : public BidSphereException
{
public:
    explicit NetworkException(const std::string& message)
        : BidSphereException(message, "Network")
    {
    }
};

} // namespace bidsphere

#endif
