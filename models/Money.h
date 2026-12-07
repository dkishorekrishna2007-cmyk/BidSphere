#ifndef MONEY_H
#define MONEY_H

#include <cstdint>
#include <iostream>
#include <string>

namespace bidsphere
{

/**
 * Exact monetary representation stored in integer minor units (cents)
 * to avoid floating-point rounding defects during bidding and settlement.
 */
class Money
{
private:
    std::int64_t minorUnits_;

public:
    Money() noexcept;
    explicit Money(std::int64_t minorUnits) noexcept;

    static Money fromMajorAndMinor(std::int64_t major, std::int64_t minor);
    static Money fromString(const std::string& text);

    std::int64_t minorUnits() const noexcept;
    bool isPositive() const noexcept;
    bool isNonNegative() const noexcept;

    std::string toString() const;
    std::string toDecimalString() const;

    // Arithmetic operators
    Money operator+(const Money& rhs) const;
    Money operator-(const Money& rhs) const;
    Money operator*(std::int64_t factor) const;
    Money& operator+=(const Money& rhs);
    Money& operator-=(const Money& rhs);

    // Comparison operators
    bool operator==(const Money& rhs) const noexcept;
    bool operator!=(const Money& rhs) const noexcept;
    bool operator<(const Money& rhs) const noexcept;
    bool operator<=(const Money& rhs) const noexcept;
    bool operator>(const Money& rhs) const noexcept;
    bool operator>=(const Money& rhs) const noexcept;

    // Stream insertion and extraction
    friend std::ostream& operator<<(std::ostream& os, const Money& money);
    friend std::istream& operator>>(std::istream& is, Money& money);
};

} // namespace bidsphere

#endif
