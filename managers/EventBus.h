#ifndef EVENT_BUS_H
#define EVENT_BUS_H

#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace bidsphere
{

enum class EventType
{
    USER_REGISTERED,
    AUCTION_CREATED,
    BID_PLACED,
    AUCTION_CLOSED
};

struct AuctionEvent
{
    EventType type;
    int entityId;
    std::string summary;
};

/** Abstract observer interface for components subscribing to BidSphere domain events. */
class IEventListener
{
public:
    virtual ~IEventListener() noexcept = default;
    virtual void onAuctionEvent(const AuctionEvent& event) = 0;
};

/**
 * Thread-safe publish/subscribe EventBus.
 * Unsubscribe/removeListener waits for callbacks already in flight, so an owning
 * component can safely unregister before its destructor releases captured state.
 */
class EventBus
{
private:
    struct Subscription
    {
        explicit Subscription(std::function<void(const AuctionEvent&)> fn)
            : callback(std::move(fn))
        {
        }

        void invoke(const AuctionEvent& event)
        {
            std::function<void(const AuctionEvent&)> callbackCopy;
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (!active)
                {
                    return;
                }
                callbackCopy = callback;
                ++inFlight;
            }

            try
            {
                callbackCopy(event);
            }
            catch (...)
            {
                finishInvocation();
                throw;
            }
            finishInvocation();
        }

        void deactivateAndWait()
        {
            std::unique_lock<std::mutex> lock(mutex);
            active = false;
            callback = {};
            condition.wait(lock, [this]() { return inFlight == 0; });
        }

    private:
        void finishInvocation() noexcept
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (inFlight > 0)
            {
                --inFlight;
            }
            if (inFlight == 0)
            {
                condition.notify_all();
            }
        }

        std::mutex mutex;
        std::condition_variable condition;
        bool active{true};
        std::size_t inFlight{0};
        std::function<void(const AuctionEvent&)> callback;
    };

    mutable std::mutex mutex_;
    int nextListenerId_{1};
    std::unordered_map<int, std::shared_ptr<Subscription>> callbacks_;
    std::unordered_map<IEventListener*, std::shared_ptr<Subscription>> listeners_;

public:
    EventBus() = default;
    EventBus(const EventBus&) = delete;
    EventBus& operator=(const EventBus&) = delete;

    int subscribe(std::function<void(const AuctionEvent&)> callback)
    {
        if (!callback)
        {
            return 0;
        }
        auto subscription = std::make_shared<Subscription>(std::move(callback));
        std::lock_guard<std::mutex> lock(this->mutex_);
        const int id = this->nextListenerId_++;
        this->callbacks_.emplace(id, std::move(subscription));
        return id;
    }

    void unsubscribe(int subscriptionId)
    {
        std::shared_ptr<Subscription> subscription;
        {
            std::lock_guard<std::mutex> lock(this->mutex_);
            auto it = this->callbacks_.find(subscriptionId);
            if (it == this->callbacks_.end())
            {
                return;
            }
            subscription = std::move(it->second);
            this->callbacks_.erase(it);
        }
        subscription->deactivateAndWait();
    }

    void addListener(IEventListener* listener)
    {
        if (!listener)
        {
            return;
        }
        std::lock_guard<std::mutex> lock(this->mutex_);
        if (this->listeners_.find(listener) != this->listeners_.end())
        {
            return;
        }
        this->listeners_.emplace(
            listener,
            std::make_shared<Subscription>(
                [listener](const AuctionEvent& event)
                {
                    listener->onAuctionEvent(event);
                }));
    }

    void removeListener(IEventListener* listener)
    {
        std::shared_ptr<Subscription> subscription;
        {
            std::lock_guard<std::mutex> lock(this->mutex_);
            auto it = this->listeners_.find(listener);
            if (it == this->listeners_.end())
            {
                return;
            }
            subscription = std::move(it->second);
            this->listeners_.erase(it);
        }
        // The callback's raw listener pointer is safe until this wait returns.
        subscription->deactivateAndWait();
    }

    void publish(const AuctionEvent& event) const
    {
        std::vector<std::shared_ptr<Subscription>> snapshot;
        {
            std::lock_guard<std::mutex> lock(this->mutex_);
            snapshot.reserve(this->callbacks_.size() + this->listeners_.size());
            for (const auto& entry : this->callbacks_)
            {
                snapshot.push_back(entry.second);
            }
            for (const auto& entry : this->listeners_)
            {
                snapshot.push_back(entry.second);
            }
        }

        for (const auto& subscription : snapshot)
        {
            try
            {
                subscription->invoke(event);
            }
            catch (...)
            {
                // A faulty observer must not make a committed auction operation
                // appear to have failed or prevent delivery to later observers.
            }
        }
    }
};

} // namespace bidsphere

#endif
