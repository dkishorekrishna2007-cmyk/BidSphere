#ifndef STREAM_FORMAT_H
#define STREAM_FORMAT_H

#include "../exceptions/BidSphereException.h"

#include <iomanip>
#include <iostream>
#include <limits>
#include <string>

namespace bidsphere
{

/**
 * RAII guard that preserves and restores std::ostream formatting state.
 */
class FormatGuard
{
private:
    std::ostream& os_;
    std::ios_base::fmtflags flags_;
    std::streamsize precision_;
    char fill_;

public:
    explicit FormatGuard(std::ostream& os) noexcept
        : os_(os),
          flags_(os.flags()),
          precision_(os.precision()),
          fill_(os.fill())
    {
    }

    ~FormatGuard() noexcept
    {
        os_.flags(flags_);
        os_.precision(precision_);
        os_.fill(fill_);
    }

    FormatGuard(const FormatGuard&) = delete;
    FormatGuard& operator=(const FormatGuard&) = delete;
};

/**
 * Custom zero-argument stream manipulator for standardized BidSphere table dividers.
 */
inline std::ostream& tableDivider(std::ostream& os)
{
    FormatGuard guard(os);
    os << std::setfill('-') << std::setw(84) << "" << '\n';
    return os;
}

/**
 * Parameterized stream manipulator rendering a custom repeated character rule.
 */
struct RuleLine
{
    char ch;
    int width;
};

inline RuleLine ruleLine(char ch, int width) noexcept
{
    return RuleLine{ch, width};
}

inline std::ostream& operator<<(std::ostream& os, const RuleLine& rule)
{
    FormatGuard guard(os);
    os << std::setfill(rule.ch) << std::setw(rule.width) << "" << '\n';
    return os;
}

/**
 * Parameterized stream manipulator for fixed-width left-aligned table headers.
 */
struct HeaderCell
{
    std::string label;
    int width;
};

inline HeaderCell headerCell(std::string label, int width)
{
    return HeaderCell{std::move(label), width};
}

inline std::ostream& operator<<(std::ostream& os, const HeaderCell& cell)
{
    FormatGuard guard(os);
    os << std::left << std::setw(cell.width) << cell.label;
    return os;
}

/**
 * Reads an integer safely from an input stream, checking failbit and clearing bad state.
 */
inline int readIntValidated(std::istream& is,
                            int minVal,
                            int maxVal,
                            const std::string& fieldName)
{
    int value = 0;
    if (!(is >> value))
    {
        if (is.eof())
        {
            throw ValidationException("End of input stream reached.");
        }
        is.clear();
        is.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        throw ValidationException("Invalid integer input for " + fieldName + ".");
    }
    is.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    if (value < minVal || value > maxVal)
    {
        throw ValidationException(fieldName + " out of allowed range.");
    }
    return value;
}

/**
 * Reads a trimmed non-empty line from an input stream.
 */
inline std::string readNonEmptyLine(std::istream& is, const std::string& fieldName)
{
    std::string line;
    if (!std::getline(is, line))
    {
        if (is.eof())
        {
            throw ValidationException("End of input stream reached.");
        }
        is.clear();
        throw ValidationException("Failed to read input for " + fieldName + ".");
    }
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
    {
        line.pop_back();
    }
    std::size_t start = 0;
    while (start < line.size() && (line[start] == ' ' || line[start] == '\t'))
    {
        ++start;
    }
    line = line.substr(start);
    if (line.empty())
    {
        throw ValidationException(fieldName + " cannot be empty.");
    }
    return line;
}

} // namespace bidsphere

#endif
