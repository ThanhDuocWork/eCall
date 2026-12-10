#ifndef _SERVICE_BASE_H_
#define _SERVICE_BASE_H_

#include <sys/types.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>

#include <binder/IInterface.h>
#include <binder/Status.h>

#include <ServiceInterface/BnServiceInterface.h>
#include <ServiceReceiver/ServiceReceiver.h>

#include "JsonPayload.h"
#include "Logger.h"
#include "MessageHandler.h"
#include "ReceiverRegistry.h"
#include "ServiceDef.h"

namespace svc
{

class CommandEvent : public utils::EventData
{
public:
    // Create a command event received from process caller_pid
    CommandEvent(int32_t id, int32_t seq, const std::string& payload, const std::string& source, pid_t caller_pid);
    pid_t caller_pid;
};

class ServiceBase : public ServiceInterface::BnServiceInterface
{
public:
    // Create a stopped service registered under name
    explicit ServiceBase(const std::string& name);
    // Stop the worker
    virtual ~ServiceBase();
    // Start the worker then the service specific threads, false if the service cannot run
    bool start();
    // Stop the service specific threads, then the worker, then drop the receivers
    void stop();
    // Return the service name
    const std::string& service_name() const;
    // Validate a 3xx/5xx command, post it to the worker, return seq (3xx), 0 (5xx) or a negative result
    virtual ::android::binder::Status send_command(int32_t id, const ::android::String16& payload,
                                                   int32_t* _aidl_return) override;
    // Register a receiver for responses and notifications of the calling process
    virtual ::android::binder::Status register_receiver(const ::android::sp<::android::IBinder>& binder) override;

protected:
    // Return true when the service handles this 3xx/5xx id
    virtual bool supports_command(int32_t id) const = 0;
    // Check a command on the binder thread, returns svc::result::kOk or a negative result
    virtual int32_t validate_command(int32_t id, const utils::JsonPayload& payload);
    // Handle a validated command on the worker
    virtual void handle_command(const CommandEvent& command) = 0;
    // Handle a service internal event (id >= svc::kServiceInternalBase) on the worker
    virtual void handle_internal_event(const utils::EventData& event);
    // Start the service specific threads, false on failure
    virtual bool on_start();
    // Stop and join the service specific threads
    virtual void on_stop();
    // Post an event to the worker after delay_ms milliseconds
    void post(const std::shared_ptr<utils::EventData>& event, uint32_t delay_ms = 0);
    // Post a service internal event to the worker
    void post_internal(int32_t id, int32_t seq, const std::string& payload, uint32_t delay_ms = 0);
    // Cancel queued events with this id
    size_t cancel(int32_t id);
    // Cancel queued events with this id and seq
    size_t cancel(int32_t id, int32_t seq);
    // Send the response of a 3xx command to the process that sent it
    void respond(const CommandEvent& command, int32_t result, const std::string& payload);
    // Notify every registered receiver
    void notify_all(int32_t id, const std::string& payload);
    // Return true between start() and stop()
    bool is_running() const;

private:
    // Return svc::result::kOk when id and text form a command this running service accepts, else a negative result
    int32_t check_command(int32_t id, const std::string& text);
    // Queue an accepted command on the worker and return its seq (3xx) or 0 (5xx)
    int32_t accept_command(int32_t id, const std::string& text, pid_t caller);
    // Route a worker event to handle_command or handle_internal_event
    void dispatch(const std::shared_ptr<utils::EventData>& event);
    // Return the next positive sequence number
    int32_t next_seq();

    std::string name_;
    utils::MessageHandler worker_;
    utils::ReceiverRegistry<ServiceReceiver::IServiceReceiver> receivers_;
    std::atomic<int32_t> seq_;
    std::atomic<bool> running_;
};

}

#endif
