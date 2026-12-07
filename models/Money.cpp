#include "Money.h"
#include "../exceptions/BidSphereException.h"
#include "../utils/StreamFormat.h"

#include <cctype>
#include <cstdlib>
#include <iomanip>
#include <limits>
#include <sstream>

namespace bidsphere
{

namespace
{
std::uint64_t magnitudeOf(std::int64_t value) noexcept
{
    return value >= 0
               ? static_cast<std::uint64_t>(value)
               : static_cast<std::uint64_t>(-(value + 1)) + 1U;
}
} // namespace

Money::Money() noexcept
    : minorUnits_(0)
{
}

Money::Money(std::int64_t minorUnits) noexcept
    : minorUnits_(minorUnits)
{
}

Money Money::fromMajorAndMinor(std::int64_t major, std::int64_t minor)
{
    if (minor < 0 || minor >= 100 || major < 0)
    {
        throw ValidationException("Invalid major/minor currency components.");
    }
    if (major > (std::numeric_limits<std::int64_t>::max() - minor) / 100)
    {
        throw ValidationException("Money amount overflows integer minor units.");
    }
    return Money(major * 100 + minor);
}

Money Money::fromString(const std::string& text)
{
    std::string s = text;
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())))
    {
        s.erase(s.begin());
    }
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())))
    {
        s.pop_back();
    }
    if (!s.empty() && s.front() == '$')
    {
        s.erase(s.begin());
    }
    if (s.empty())
    {
        throw ValidationException("Empty money string.");
    }

    bool negative = false;
    if (s.front() == '-')
    {
        negative = true;
        s.erase(s.begin());
    }
    else if (s.front() == '+')
    {
        s.erase(s.begin());
    }

    if (s.empty())
    {
        throw ValidationException("Invalid money format: '" + text + "'.");
    }

    std::size_t dotPos = s.find('.');
    std::string wholePart = (dotPos == std::string::npos) ? s : s.substr(0, dotPos);
    std::string fracPart = (dotPos == std::string::npos) ? "" : s.substr(dotPos + 1);

    if (dotPos != std::string::npos && wholePart.empty() && fracPart.empty())
    {
        throw ValidationException("Invalid money format: '" + text + "'.");
    }
    if (wholePart.empty())
    {
        wholePart = "0";
    }
    if (fracPart.size() > 2)
    {
        throw ValidationException("Money amount supports at most 2 decimal places: '" + text + "'.");
    }
    for (char c : wholePart)
    {
        if (!std::isdigit(static_cast<unsigned char>(c)))
        {
            throw ValidationException("Invalid digit in money amount: '" + text + "'.");
        }
    }
    for (char c : fracPart)
    {
        if (!std::isdigit(static_cast<unsigned char>(c)))
        {
            throw ValidationException("Invalid decimal digit in money amount: '" + text + "'.");
        }
    }

    while (fracPart.size() < 2)
    {
        fracPart.push_back('0');
    }

    std::uint64_t major = 0;
    try
    {
        std::size_t consumed = 0;
        major = std::stoull(wholePart, &consumed);
        if (consumed != wholePart.size())
        {
            throw ValidationException("Invalid whole-number component.");
        }
    }
    catch (const ValidationException&)
    {
        throw;
    }
    catch (...)
    {
        throw ValidationException("Money amount out of range: '" + text + "'.");
    }
    const std::uint64_t minor = static_cast<std::uint64_t>(std::stoul(fracPart));
    const std::uint64_t signedLimit =
        static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) +
        (negative ? 1U : 0U);
    if (major > (signedLimit - minor) / 100U)
    {
        throw ValidationException("Money amount overflows 64-bit cents.");
    }

    const std::uint64_t magnitude = major * 100U + minor;
    if (!negative)
    {
        return Money(static_cast<std::int64_t>(magnitude));
    }
    if (magnitude == signedLimit)
    {
        return Money(std::numeric_limits<std::int64_t>::min());
    }
    return Money(-static_cast<std::int64_t>(magnitude));
}

std::int64_t Money::minorUnits() const noexcept
{
    return this->minorUnits_;
}

bool Money::isPositive() const noexcept
{
    return this->minorUnits_ > 0;
}

bool Money::isNonNegative() const noexcept
{
    return this->minorUnits_ >= 0;
}

std::string Money::toDecimalString() const
{
    std::ostringstream oss;
    const std::uint64_t absUnits = magnitudeOf(this->minorUnits_);
    if (this->minorUnits_ < 0)
    {
        oss << '-';
    }
    oss << (absUnits / 100U) << '.' << std::setw(2) << std::setfill('0') << (absUnits % 100U);
    return oss.str();
}

std::string Money::toString() const
{
    if (this->minorUnits_ < 0)
    {
        const std::uint64_t absUnits = magnitudeOf(this->minorUnits_);
        std::ostringstream oss;
        oss << "-$" << (absUnits / 100U) << '.'
            << std::setw(2) << std::setfill('0') << (absUnits % 100U);
        return oss.str();
    }
    return "$" + this->toDecimalString();
}

Money Money::operator+(const Money& rhs) const
{
    if ((rhs.minorUnits_ > 0 &&
         this->minorUnits_ > std::numeric_limits<std::int64_t>::max() - rhs.minorUnits_) ||
        (rhs.minorUnits_ < 0 &&
         this->minorUnits_ < std::numeric_limits<std::int64_t>::min() - rhs.minorUnits_))
    {
        throw ValidationException("Money addition overflow.");
    }
    return Money(this->minorUnits_ + rhs.minorUnits_);
}

Money Money::operator-(const Money& rhs) const
{
    if ((rhs.minorUnits_ < 0 &&
         this->minorUnits_ > std::numeric_limits<std::int64_t>::max() + rhs.minorUnits_) ||
        (rhs.minorUnits_ > 0 &&
         this->minorUnits_ < std::numeric_limits<std::int64_t>::min() + rhs.minorUnits_))
    {
        throw ValidationException("Money subtraction overflow.");
    }
    return Money(this->minorUnits_ - rhs.minorUnits_);
}

Money Money::operator*(std::int64_t factor) const
{
    const std::int64_t value = this->minorUnits_;
    const std::int64_t minValue = std::numeric_limits<std::int64_t>::min();
    const std::int64_t maxValue = std::numeric_limits<std::int64_t>::max();

    if (value == 0 || factor == 0)
    {
        return Money(0);
    }

    bool overflow = false;
    if (value > 0)
    {
        overflow = factor > 0 ? value > maxValue / factor
                              : factor < minValue / value;
    }
    else
    {
        overflow = factor > 0 ? value < minValue / factor
                              : value < maxValue / factor;
    }

    if (overflow)
    {
        throw ValidationException("Money multiplication overflow.");
    }
    return Money(value * factor);
}

Money& Money::operator+=(const Money& rhs)
{
    *this = *this + rhs;
    return *this;
}

Money& Money::operator-=(const Money& rhs)
{
    *this = *this - rhs;
    return *this;
}

bool Money::operator==(const Money& rhs) const noexcept
{
    return this->minorUnits_ == rhs.minorUnits_;
}

bool Money::operator!=(const Money& rhs) const noexcept
{
    return !(*this == rhs);
}

bool Money::operator<(const Money& rhs) const noexcept
{
    return this->minorUnits_ < rhs.minorUnits_;
}

bool Money::operator<=(const Money& rhs) const noexcept
{
    return this->minorUnits_ <= rhs.minorUnits_;
}

bool Money::operator>(const Money& rhs) const noexcept
{
    return rhs < *this;
}

bool Money::operator>=(const Money& rhs) const noexcept
{
    return !(*this < rhs);
}

std::ostream& operator<<(std::ostream& os, const Money& money)
{
    FormatGuard guard(os);
    os << money.toString();
    return os;
}

std::istream& operator>>(std::istream& is, Money& money)
{
    std::string token;
    if (!(is >> token))
    {
        return is;
    }
    try
    {
        money = Money::fromString(token);
    }
    catch (const ValidationException&)
    {
        is.setstate(std::ios::failbit);
    }
    return is;
}

} // namespace bidsphere
