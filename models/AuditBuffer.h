#ifndef AUDIT_BUFFER_H
#define AUDIT_BUFFER_H

#include "../templates/NonCopyable.h"

#include <cstddef>
#include <string>

namespace bidsphere
{

/**
 * Focused Rule-of-Five resource-owning ring buffer storing recent audit messages.
 * Also demonstrates protected inheritance from TimestampedRecord.
 */
class AuditBuffer : protected TimestampedRecord
{
private:
    std::string* entries_;
    std::size_t capacity_;
    std::size_t count_;
    std::size_t head_;

public:
    explicit AuditBuffer(std::size_t capacity = 64);

    // Rule of Five
    ~AuditBuffer() noexcept;
    AuditBuffer(const AuditBuffer& other);
    AuditBuffer& operator=(const AuditBuffer& other);
    AuditBuffer(AuditBuffer&& other) noexcept;
    AuditBuffer& operator=(AuditBuffer&& other) noexcept;

    void swap(AuditBuffer& other) noexcept;
    void append(const std::string& message);

    std::size_t size() const noexcept;
    std::size_t capacity() const noexcept;
    std::time_t initializedAt() const noexcept;

    const std::string& operator[](std::size_t index) const;
};

} // namespace bidsphere

#endif
