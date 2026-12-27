#ifndef _RECEIVER_REGISTRY_H_
#define _RECEIVER_REGISTRY_H_

#include <sys/types.h>

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include <binder/IBinder.h>
#include <binder/IInterface.h>
#include <binder/Status.h>
#include <utils/String16.h>

#include "Logger.h"

namespace utils
{

template <typename IReceiver>
class ReceiverRegistry
{
private:
    static constexpr const char* kLogTag = "ReceiverRegistry";

public:
    // Create an empty registry
    ReceiverRegistry() : death_handler_(new DeathHandler(*this))
    {
    }

    // Unlink every death notification
    ~ReceiverRegistry()
    {
        clear();
    }

    ReceiverRegistry(const ReceiverRegistry&) = delete;
    ReceiverRegistry& operator=(const ReceiverRegistry&) = delete;

    // Add a receiver binder owned by process pid and watch its death, false if it is null or already added
    bool add(const android::sp<android::IBinder>& binder, pid_t pid)
    {
        if (binder == nullptr)
        {
            printLog_W("Ignore null receiver binder");
            return false;
        }
        android::sp<IReceiver> receiver = android::interface_cast<IReceiver>(binder);
        if (receiver == nullptr)
        {
            printLog_W("Binder is not a receiver");
            return false;
        }
        std::lock_guard<std::mutex> lock(mutex_);
        for (size_t i = 0; i < entries_.size(); ++i)
        {
            if (entries_[i].binder == binder)
            {
                printLog_I("Receiver of pid %d already registered", static_cast<int>(pid));
                return false;
            }
        }
        android::status_t linked = binder->linkToDeath(death_handler_);
        if (linked != android::NO_ERROR)
        {
            printLog_W("linkToDeath for receiver of pid %d failed: %d", static_cast<int>(pid), linked);
        }
        Entry entry;
        entry.binder = binder;
        entry.receiver = receiver;
        entry.pid = pid;
        entry.linked = (linked == android::NO_ERROR);
        entries_.push_back(entry);
        printLog_I("Receiver of pid %d registered, total %zu", static_cast<int>(pid), entries_.size());
        return true;
    }

    // Remove the receiver whose binder is who
    void remove(const android::wp<android::IBinder>& who)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (typename std::vector<Entry>::iterator it = entries_.begin(); it != entries_.end(); ++it)
        {
            if (it->binder.get() == who.unsafe_get())
            {
                printLog_I("Receiver of pid %d removed", static_cast<int>(it->pid));
                entries_.erase(it);
                return;
            }
        }
    }

    // Unlink and drop every receiver
    void clear()
    {
        std::vector<Entry> entries;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            entries.swap(entries_);
        }
        for (size_t i = 0; i < entries.size(); ++i)
        {
            if (entries[i].linked)
            {
                entries[i].binder->unlinkToDeath(death_handler_);
            }
        }
    }

    // Return the number of registered receivers
    size_t size() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return entries_.size();
    }

    // Call on_notify on every receiver outside the lock, dropping the ones whose call fails
    void notify_all(int32_t id, const std::string& payload)
    {
        std::vector<Entry> entries = snapshot();
        const android::String16 text(payload.c_str(), payload.size());
        for (size_t i = 0; i < entries.size(); ++i)
        {
            android::binder::Status status = entries[i].receiver->on_notify(id, text);
            if (!status.isOk())
            {
                printLog_W("on_notify(%d) to pid %d failed, removing it", id, static_cast<int>(entries[i].pid));
                drop(entries[i]);
            }
        }
    }

    // Call on_response on every receiver of process pid, false if none received it
    bool send_response(pid_t pid, int32_t id, int32_t seq, int32_t result, const std::string& payload)
    {
        std::vector<Entry> entries = snapshot();
        const android::String16 text(payload.c_str(), payload.size());
        bool delivered = false;
        for (size_t i = 0; i < entries.size(); ++i)
        {
            if (entries[i].pid != pid)
            {
                continue;
            }
            android::binder::Status status = entries[i].receiver->on_response(id, seq, result, text);
            if (status.isOk())
            {
                delivered = true;
            }
            else
            {
                printLog_W("on_response(%d, %d) to pid %d failed, removing it", id, seq, static_cast<int>(pid));
                drop(entries[i]);
            }
        }
        if (!delivered)
        {
            printLog_W("No receiver of pid %d got response %d seq %d", static_cast<int>(pid), id, seq);
        }
        return delivered;
    }

private:
    struct Entry
    {
        android::sp<android::IBinder> binder;
        android::sp<IReceiver> receiver;
        pid_t pid;
        bool linked;
    };

    class DeathHandler : public android::IBinder::DeathRecipient
    {
    public:
        // Bind the handler to its registry
        explicit DeathHandler(ReceiverRegistry& owner) : owner_(owner)
        {
        }
        // Remove the dead receiver from the registry
        virtual void binderDied(const android::wp<android::IBinder>& who)
        {
            owner_.remove(who);
        }

    private:
        ReceiverRegistry& owner_;
    };

    // Copy the receiver list under the lock
    std::vector<Entry> snapshot() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return entries_;
    }

    // Unlink and remove one receiver after a failed call
    void drop(const Entry& entry)
    {
        if (entry.linked)
        {
            entry.binder->unlinkToDeath(death_handler_);
        }
        remove(entry.binder);
    }

    mutable std::mutex mutex_;
    std::vector<Entry> entries_;
    android::sp<DeathHandler> death_handler_;
};

}

#endif
