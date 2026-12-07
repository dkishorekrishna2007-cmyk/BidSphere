#ifndef AUCTION_TIMER_H
#define AUCTION_TIMER_H

#include "../utils/TimeUtil.h"

#include "../exceptions/BidSphereException.h"

#include <ctime>
#include <iomanip>
#include <sstream>
#include <string>

namespace bidsphere
{

/**
 * Value object managing auction start/end timestamps and expiration checks.
 * Composed inside Auction.
 */
class AuctionTimer
{
private:
    std::time_t startTime_;
    std::time_t endTime_;

public:
    AuctionTimer() noexcept
        : startTime_(std::time(nullptr)),
          endTime_(startTime_ + 300)
    {
    }

    AuctionTimer(std::time_t startTime, std::time_t endTime)
        : startTime_(startTime),
          endTime_(endTime)
    {
        if (endTime <= startTime)
        {
            throw ValidationException("Auction end time must be after start time.");
        }
    }

    static AuctionTimer fromDurationSeconds(long long durationSeconds)
    {
        if (durationSeconds <= 0)
        {
            throw ValidationException("Auction duration must be positive seconds.");
        }
        std::time_t now = std::time(nullptr);
        return AuctionTimer(now, now + static_cast<std::time_t>(durationSeconds));
    }

    std::time_t getStartTime() const noexcept
    {
        return this->startTime_;
    }

    std::time_t getEndTime() const noexcept
    {
        return this->endTime_;
    }

    bool isExpired(std::time_t now = std::time(nullptr)) const noexcept
    {
        return now >= this->endTime_;
    }

    long long remainingSeconds(std::time_t now = std::time(nullptr)) const noexcept
    {
        if (now >= this->endTime_)
        {
            return 0;
        }
        return static_cast<long long>(this->endTime_ - now);
    }

    std::string formattedRemaining(std::time_t now = std::time(nullptr)) const
    {
        long long rem = this->remainingSeconds(now);
        if (rem <= 0)
        {
            return "EXPIRED";
        }
        long long mins = rem / 60;
        long long secs = rem % 60;
        std::ostringstream oss;
        if (mins > 0)
        {
            oss << mins << "m " << secs << "s";
        }
        else
        {
            oss << secs << "s";
        }
        return oss.str();
    }

    std::string formattedEndTime() const
    {
        std::tm tmBuf{};
        safeLocalTime(this->endTime_, tmBuf);
        std::ostringstream oss;
        oss << std::put_time(&tmBuf, "%Y-%m-%d %H:%M:%S");
        return oss.str();
    }
};

} // namespace bidsphere

#endif
