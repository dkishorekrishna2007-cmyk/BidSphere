#include "AuditBuffer.h"
#include "../exceptions/BidSphereException.h"

#include <algorithm>
#include <utility>

namespace bidsphere
{

AuditBuffer::AuditBuffer(std::size_t capacity)
    : TimestampedRecord(),
      entries_(nullptr),
      capacity_(capacity == 0 ? 1 : capacity),
      count_(0),
      head_(0)
{
    this->entries_ = new std::string[this->capacity_];
}

AuditBuffer::~AuditBuffer() noexcept
{
    delete[] this->entries_;
    this->entries_ = nullptr;
}

AuditBuffer::AuditBuffer(const AuditBuffer& other)
    : TimestampedRecord(other.createdAt_),
      entries_(new std::string[other.capacity_]),
      capacity_(other.capacity_),
      count_(other.count_),
      head_(other.head_)
{
    for (std::size_t i = 0; i < this->capacity_; ++i)
    {
        this->entries_[i] = other.entries_[i];
    }
}

AuditBuffer& AuditBuffer::operator=(const AuditBuffer& other)
{
    if (this != &other)
    {
        AuditBuffer copy(other);
        this->swap(copy);
    }
    return *this;
}

AuditBuffer::AuditBuffer(AuditBuffer&& other) noexcept
    : TimestampedRecord(other.createdAt_),
      entries_(other.entries_),
      capacity_(other.capacity_),
      count_(other.count_),
      head_(other.head_)
{
    other.entries_ = nullptr;
    other.capacity_ = 0;
    other.count_ = 0;
    other.head_ = 0;
}

AuditBuffer& AuditBuffer::operator=(AuditBuffer&& other) noexcept
{
    if (this != &other)
    {
        delete[] this->entries_;
        this->entries_ = other.entries_;
        this->capacity_ = other.capacity_;
        this->count_ = other.count_;
        this->head_ = other.head_;
        this->createdAt_ = other.createdAt_;

        other.entries_ = nullptr;
        other.capacity_ = 0;
        other.count_ = 0;
        other.head_ = 0;
    }
    return *this;
}

void AuditBuffer::swap(AuditBuffer& other) noexcept
{
    using std::swap;
    swap(this->entries_, other.entries_);
    swap(this->capacity_, other.capacity_);
    swap(this->count_, other.count_);
    swap(this->head_, other.head_);
    swap(this->createdAt_, other.createdAt_);
}

void AuditBuffer::append(const std::string& message)
{
    if (this->capacity_ == 0 || this->entries_ == nullptr)
    {
        throw ValidationException("AuditBuffer is uninitialized.");
    }
    if (this->count_ < this->capacity_)
    {
        std::size_t writePos = (this->head_ + this->count_) % this->capacity_;
        this->entries_[writePos] = message;
        ++this->count_;
    }
    else
    {
        this->entries_[this->head_] = message;
        this->head_ = (this->head_ + 1) % this->capacity_;
    }
}

std::size_t AuditBuffer::size() const noexcept
{
    return this->count_;
}

std::size_t AuditBuffer::capacity() const noexcept
{
    return this->capacity_;
}

std::time_t AuditBuffer::initializedAt() const noexcept
{
    return this->getCreatedAtInternal();
}

const std::string& AuditBuffer::operator[](std::size_t index) const
{
    if (index >= this->count_)
    {
        throw ValidationException("AuditBuffer index out of range.");
    }
    std::size_t physical = (this->head_ + index) % this->capacity_;
    return this->entries_[physical];
}

} // namespace bidsphere
