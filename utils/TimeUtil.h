#ifndef BIDSPHERE_TIME_UTIL_H
#define BIDSPHERE_TIME_UTIL_H

#include <ctime>

namespace bidsphere
{
inline bool safeLocalTime(std::time_t value, std::tm& result) noexcept
{
#ifdef _WIN32
    return localtime_s(&result, &value) == 0;
#else
    return localtime_r(&value, &result) != nullptr;
#endif
}
} // namespace bidsphere

#endif
