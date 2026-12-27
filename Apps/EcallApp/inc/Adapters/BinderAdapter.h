#ifndef BINDER_ADAPTER_H
#define BINDER_ADAPTER_H

#include <algorithm>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>

#include <binder/IBinder.h>
#include <binder/IInterface.h>
#include <binder/IServiceManager.h>
#include <binder/Status.h>
#include <utils/String16.h>

#include "Logger.h"
#include "MessageHandler.h"
#include "ParameterDef.h"
#include "ServiceDeathRecipient.h"
#include "Utils.h"

namespace emergency_call
{
template <typename IService, typename BnReceiver>
class BinderAdapter
{
private:
    static constexpr const char* kLogTag = "BinderAdapter";

public:
    // Create a disconnected adapter for service_name, source_id tags its 102/103 events
    BinderAdapter(const char* service_name, int32_t source_id)
        : name_(service_name), source_id_(source_id), backoff_ms_(ecall::kReconnectInitialMs), logged_backoff_ms_(0),
          synthetic_seq_(0)
    {
        receiver_ = new Receiver(*this);
        death_ =
            new utils::ServiceDeathRecipient([this](const android::wp<android::IBinder>& who) { handle_death(who); });
    }

    // Destroy the adapter
    virtual ~BinderAdapter()
    {
    }

    BinderAdapter(const BinderAdapter&) = delete;
    BinderAdapter& operator=(const BinderAdapter&) = delete;

    // Return the service name
    const std::string& name() const
    {
        return name_;
    }

    // Return the id carried in the seq field of this adapter's 102/103 events
    int32_t source_id() const
    {
        return source_id_;
    }

    // Return true while a live service proxy is held
    bool is_connected() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return service_ != nullptr;
    }

    // Look the service up without blocking and attach to it, retry with backoff on failure, true only when a new connection was made (worker only)
    bool connect()
    {
        if (has_live_binder())
        {
            return false;
        }
        android::sp<android::IBinder> binder =
            android::defaultServiceManager()->checkService(android::String16(name_.c_str()));
        if (binder == nullptr)
        {
            log_unavailable();
            schedule_reconnect();
            return false;
        }
        if (!attach(binder))
        {
            schedule_reconnect();
            return false;
        }
        on_connected();
        return true;
    }

    // Drop the dead service and schedule a reconnect (worker only)
    void on_binder_died()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (binder_ != nullptr && binder_->isBinderAlive())
            {
                return;
            }
            service_.clear();
            binder_.clear();
        }
        printLog_W("%s died, reconnect in %u ms", name_.c_str(), backoff_ms_);
        logged_backoff_ms_ = backoff_ms_;
        schedule_reconnect();
    }

    // Unlink the death notification and drop the service proxy
    void disconnect()
    {
        utils::MessageHandler::get_instance()->cancel_events(message::RECONNECT_TICK, source_id_);
        release_binder();
    }

    // Send a 3xx command, returns its seq, a response event with that seq always follows (worker only)
    int32_t request(int32_t id, const std::string& payload)
    {
        const int32_t ret = call(id, payload);
        if (ret > 0)
        {
            utils::MessageHandler::get_instance()->add_event_data(
                std::make_shared<utils::EventData>(id, ret, svc::result::kTimeout, std::string(""), name_),
                ecall::response_guard_ms(id));
            return ret;
        }
        return post_immediate_failure(id, ret == 0 ? svc::result::kIoError : ret);
    }

    // Send a 5xx command, returns svc::result::kOk or a negative result (worker only)
    int32_t send_one_way(int32_t id, const std::string& payload)
    {
        const int32_t ret = call(id, payload);
        if (ret != svc::result::kOk)
        {
            printLog_W("%s(%d) to %s failed: %s", svc::command_to_string(id), id, name_.c_str(),
                       svc::result_to_string(ret));
        }
        return ret;
    }

private:
    class Receiver : public BnReceiver
    {
    public:
        // Bind the receiver to its adapter
        explicit Receiver(BinderAdapter& owner) : owner_(owner)
        {
        }
        // Post a response event to the app worker
        android::binder::Status on_response(int32_t id, int32_t seq, int32_t result,
                                            const android::String16& payload) override
        {
            utils::MessageHandler::get_instance()->add_event_data(
                std::make_shared<utils::EventData>(id, seq, result, utils::to_std_string(payload), owner_.name_));
            return android::binder::Status::ok();
        }
        // Post a notification event to the app worker
        android::binder::Status on_notify(int32_t id, const android::String16& payload) override
        {
            utils::MessageHandler::get_instance()->add_event_data(std::make_shared<utils::EventData>(
                id, 0, svc::result::kOk, utils::to_std_string(payload), owner_.name_));
            return android::binder::Status::ok();
        }

    private:
        BinderAdapter& owner_;
    };

    // Return true when the held binder is still alive
    bool has_live_binder() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return binder_ != nullptr && binder_->isBinderAlive();
    }

    // Cast the binder, register the receiver, watch its death and keep the proxy, false with the cause logged on failure
    bool attach(const android::sp<android::IBinder>& binder)
    {
        android::sp<IService> service = android::interface_cast<IService>(binder);
        if (service == nullptr)
        {
            printLog_E("%s does not implement the service interface", name_.c_str());
            return false;
        }
        release_binder();
        android::binder::Status status = service->register_receiver(android::IInterface::asBinder(receiver_));
        if (!status.isOk())
        {
            printLog_E("%s register_receiver failed: %s", name_.c_str(), status.toString8().string());
            return false;
        }
        android::status_t linked = binder->linkToDeath(death_);
        if (linked != android::NO_ERROR)
        {
            printLog_E("%s linkToDeath failed: %d", name_.c_str(), linked);
            return false;
        }
        std::lock_guard<std::mutex> lock(mutex_);
        service_ = service;
        binder_ = binder;
        return true;
    }

    // Reset the backoff and drop the pending reconnect tick after a successful connection
    void on_connected()
    {
        backoff_ms_ = ecall::kReconnectInitialMs;
        logged_backoff_ms_ = 0;
        utils::MessageHandler::get_instance()->cancel_events(message::RECONNECT_TICK, source_id_);
        printLog_I("Connected to %s", name_.c_str());
    }

    // Post the failure result of a command that failed at once under a new negative seq, returns that seq
    int32_t post_immediate_failure(int32_t id, int32_t result)
    {
        --synthetic_seq_;
        if (synthetic_seq_ >= 0)
        {
            synthetic_seq_ = -1;
        }
        printLog_W("%s(%d) to %s failed at once: %s", svc::command_to_string(id), id, name_.c_str(),
                   svc::result_to_string(result));
        utils::MessageHandler::get_instance()->add_event_data(
            std::make_shared<utils::EventData>(id, synthetic_seq_, result, std::string(""), name_));
        return synthetic_seq_;
    }

    // Call send_command on the current proxy, returns its value or a negative result
    int32_t call(int32_t id, const std::string& payload)
    {
        android::sp<IService> service;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            service = service_;
        }
        if (service == nullptr)
        {
            return svc::result::kNotReady;
        }
        int32_t ret = svc::result::kIoError;
        android::binder::Status status =
            service->send_command(id, android::String16(payload.c_str(), payload.size()), &ret);
        if (!status.isOk())
        {
            printLog_E("%s send_command(%d) failed: %s", name_.c_str(), id, status.toString8().string());
            return svc::result::kIoError;
        }
        return ret;
    }

    // Post a death event when the current service binder died (binder thread)
    void handle_death(const android::wp<android::IBinder>& who)
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (binder_ == nullptr || binder_.get() != who.unsafe_get())
            {
                return;
            }
        }
        utils::MessageHandler::get_instance()->add_event_data(std::make_shared<utils::EventData>(
            message::BINDER_DIED, source_id_, svc::result::kOk, std::string(""), name_));
    }

    // Unlink the old binder and clear the proxy
    void release_binder()
    {
        android::sp<android::IBinder> old;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            old = binder_;
            binder_.clear();
            service_.clear();
        }
        if (old != nullptr)
        {
            old->unlinkToDeath(death_);
        }
    }

    // Log that the service is not available on the first attempt and whenever the backoff changes, silent once the cap is reached
    void log_unavailable()
    {
        if (backoff_ms_ == logged_backoff_ms_)
        {
            return;
        }
        logged_backoff_ms_ = backoff_ms_;
        if (backoff_ms_ >= ecall::kReconnectMaxMs)
        {
            printLog_I("%s not available, retry every %u ms (further retries not logged)", name_.c_str(), backoff_ms_);
            return;
        }
        printLog_I("%s not available, retry in %u ms", name_.c_str(), backoff_ms_);
    }

    // Post a reconnect tick after the current backoff, then double it up to the cap
    void schedule_reconnect()
    {
        utils::MessageHandler::get_instance()->cancel_events(message::RECONNECT_TICK, source_id_);
        utils::MessageHandler::get_instance()->add_event_data(
            std::make_shared<utils::EventData>(message::RECONNECT_TICK, source_id_, svc::result::kOk, std::string(""),
                                               name_),
            backoff_ms_);
        backoff_ms_ = std::min(backoff_ms_ * ecall::kReconnectBackoffFactor, ecall::kReconnectMaxMs);
    }

    std::string name_;
    int32_t source_id_;
    uint32_t backoff_ms_;
    uint32_t logged_backoff_ms_;
    int32_t synthetic_seq_;
    mutable std::mutex mutex_;
    android::sp<IService> service_;
    android::sp<android::IBinder> binder_;
    android::sp<Receiver> receiver_;
    android::sp<utils::ServiceDeathRecipient> death_;
};
}

#endif
