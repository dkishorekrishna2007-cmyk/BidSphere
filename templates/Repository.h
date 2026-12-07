#ifndef REPOSITORY_H
#define REPOSITORY_H

#include "../exceptions/BidSphereException.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

namespace bidsphere
{

/**
 * Generic in-memory repository mapping unique keys to smart-pointer-managed entities.
 */
template <typename Key, typename T>
class Repository
{
private:
    std::unordered_map<Key, std::shared_ptr<T>> items_;

public:
    Repository() = default;

    void add(const Key& key, std::shared_ptr<T> item)
    {
        if (!item)
        {
            throw ValidationException("Cannot insert null item into Repository.");
        }
        auto [it, inserted] = items_.emplace(key, std::move(item));
        (void)it;
        if (!inserted)
        {
            throw ValidationException("Duplicate key inserted into Repository.");
        }
    }

    void upsert(const Key& key, std::shared_ptr<T> item)
    {
        if (!item)
        {
            throw ValidationException("Cannot upsert null item into Repository.");
        }
        items_[key] = std::move(item);
    }

    bool remove(const Key& key)
    {
        return items_.erase(key) > 0;
    }

    bool contains(const Key& key) const
    {
        return items_.find(key) != items_.end();
    }

    std::shared_ptr<T> findByKey(const Key& key) const
    {
        auto it = items_.find(key);
        if (it == items_.end())
        {
            return nullptr;
        }
        return it->second;
    }

    std::vector<std::shared_ptr<T>> getAll() const
    {
        std::vector<std::shared_ptr<T>> result;
        result.reserve(items_.size());
        for (const auto& pair : items_)
        {
            result.push_back(pair.second);
        }
        return result;
    }

    template <typename Predicate>
    std::vector<std::shared_ptr<T>> findWhere(Predicate pred) const
    {
        std::vector<std::shared_ptr<T>> matches;
        for (const auto& pair : items_)
        {
            if (pred(*pair.second))
            {
                matches.push_back(pair.second);
            }
        }
        return matches;
    }

    template <typename Predicate>
    std::shared_ptr<T> findFirstWhere(Predicate pred) const
    {
        auto it = std::find_if(items_.begin(), items_.end(),
                               [&pred](const auto& pair)
                               {
                                   return pred(*pair.second);
                               });
        if (it == items_.end())
        {
            return nullptr;
        }
        return it->second;
    }

    template <typename Predicate>
    bool anyMatch(Predicate pred) const
    {
        return std::any_of(items_.begin(), items_.end(),
                           [&pred](const auto& pair)
                           {
                               return pred(*pair.second);
                           });
    }

    template <typename Predicate>
    std::size_t countWhere(Predicate pred) const
    {
        return static_cast<std::size_t>(
            std::count_if(items_.begin(), items_.end(),
                          [&pred](const auto& pair)
                          {
                              return pred(*pair.second);
                          }));
    }

    std::size_t size() const noexcept
    {
        return items_.size();
    }

    bool empty() const noexcept
    {
        return items_.empty();
    }

    void clear() noexcept
    {
        items_.clear();
    }
};

} // namespace bidsphere

#endif
