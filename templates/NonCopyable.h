#ifndef NONCOPYABLE_H
#define NONCOPYABLE_H

#include <ctime>

namespace bidsphere
{

/**
 * Utility mix-in intended for private inheritance by resource managers
 * (such as DatabaseManager and AuctionServer) that own unique OS handles.
 */
class NonCopyable
{
protected:
    NonCopyable() noexcept = default;
    ~NonCopyable() noexcept = default;

public:
    NonCopyable(const NonCopyable&) = delete;
    NonCopyable& operator=(const NonCopyable&) = delete;
};

/**
 * Utility base class demonstrating protected inheritance / protected members
 * for internal audit timestamp tracking.
 */
class TimestampedRecord
{
protected:
    std::time_t createdAt_;

    TimestampedRecord() noexcept
        : createdAt_(std::time(nullptr))
    {
    }

    explicit TimestampedRecord(std::time_t createdAt) noexcept
        : createdAt_(createdAt)
    {
    }

    ~TimestampedRecord() noexcept = default;

    std::time_t getCreatedAtInternal() const noexcept
    {
        return this->createdAt_;
    }
};

} // namespace bidsphere

#endif
