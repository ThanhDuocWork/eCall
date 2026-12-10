#ifndef SERVICE_CLIENT_H
#define SERVICE_CLIENT_H

#include <condition_variable>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <utility>

#include <binder/IInterface.h>
#include <binder/Status.h>

#include <ServiceInterface/ServiceInterface.h>
#include <ServiceReceiver/BnServiceReceiver.h>

class ServiceClient
{
public:
    struct Response
    {
        int32_t result;
        std::string payload;
    };

    // Create a client not connected to any service
    ServiceClient();
    // Look the service up without waiting, register a receiver and start the binder thread pool
    bool connect(const std::string& service_name);
    // Call send_command, ret gets the seq or result, false when the binder transaction fails
    bool send(int32_t id, const std::string& payload, int32_t& ret);
    // Wait up to timeout_ms for the response matching id and seq
    bool wait_response(int32_t id, int32_t seq, int timeout_ms, Response& out);

private:
    class Receiver : public ServiceReceiver::BnServiceReceiver
    {
    public:
        // Bind the receiver to its client
        explicit Receiver(ServiceClient& owner);
        // Store a response for the waiting command
        ::android::binder::Status on_response(int32_t id, int32_t seq, int32_t result,
                                              const ::android::String16& payload) override;
        // Print a notification received while waiting
        ::android::binder::Status on_notify(int32_t id, const ::android::String16& payload) override;

    private:
        ServiceClient& owner_;
    };

    // Store a response and wake the waiter
    void store_response(int32_t id, int32_t seq, int32_t result, const std::string& payload);

    std::mutex mutex_;
    std::condition_variable condition_;
    std::map<std::pair<int32_t, int32_t>, Response> responses_;
    android::sp<ServiceInterface::IServiceInterface> service_;
    android::sp<Receiver> receiver_;
};

#endif
