#ifndef ALGORITHMS_H
#define ALGORITHMS_H

#include "../exceptions/BidSphereException.h"

#include <algorithm>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace bidsphere
{

/**
 * Validates that value falls inclusively within [minVal, maxVal].
 */
template <typename T>
const T& validateRange(const T& value,
                       const T& minVal,
                       const T& maxVal,
                       const std::string& fieldName)
{
    if (value < minVal || value > maxVal)
    {
        std::ostringstream oss;
        oss << fieldName << " (" << value << ") must be between "
            << minVal << " and " << maxVal << ".";
        throw ValidationException(oss.str());
    }
    return value;
}

/**
 * Validates that value is strictly greater than zeroVal.
 */
template <typename T>
const T& validateGreaterThan(const T& value,
                             const T& threshold,
                             const std::string& fieldName)
{
    if (!(value > threshold))
    {
        std::ostringstream oss;
        oss << fieldName << " must be greater than " << threshold << ".";
        throw ValidationException(oss.str());
    }
    return value;
}

/**
 * Finds the maximum element in a container using a projection selector.
 */
template <typename Container, typename Selector>
auto findMaxElementBy(const Container& items, Selector selector)
    -> std::optional<typename Container::value_type>
{
    if (items.empty())
    {
        return std::nullopt;
    }

    auto bestIt = std::max_element(
        items.begin(), items.end(),
        [&selector](const auto& lhs, const auto& rhs)
        {
            return selector(lhs) < selector(rhs);
        });

    return *bestIt;
}

/**
 * Filters a vector using a unary predicate.
 */
template <typename T, typename Predicate>
std::vector<T> filterItems(const std::vector<T>& items, Predicate pred)
{
    std::vector<T> filtered;
    for (const auto& item : items)
    {
        if (pred(item))
        {
            filtered.push_back(item);
        }
    }
    return filtered;
}

/**
 * Sorts a vector in-place using std::sort and the supplied comparator.
 */
template <typename T, typename Comparator>
void sortItems(std::vector<T>& items, Comparator comp)
{
    std::sort(items.begin(), items.end(), comp);
}

} // namespace bidsphere

#endif
