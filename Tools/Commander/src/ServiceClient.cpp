#include "ServiceClient.h"

#include <chrono>
#include <iostream>
#include <mutex>

#include <binder/IServiceManager.h>
#include <binder/ProcessState.h>

#include "ServiceDef.h"
#include "Utils.h"

namespace
{
std::once_flag thread_pool_once;
}

ServiceClient::Receiver::Receiver(ServiceClient& owner) : owner_(owner)
{
}

::android::binder::Status ServiceClient::Receiver::on_response(int32_t id, int32_t seq, int32_t result,
                                                               const ::android::String16& payload)
{
    owner_.store_response(id, seq, result, utils::to_std_string(payload));
    return ::android::binder::Status::ok();
}

::android::binder::Status ServiceClient::Receiver::on_notify(int32_t id, const ::android::String16& payload)
{
    std::cout << "Notify: " << svc::command_to_string(id) << "(" << id << ") " << utils::to_std_string(payload)
              << std::endl;
    return ::android::binder::Status::ok();
}

ServiceClient::ServiceClient()
{
}

bool ServiceClient::connect(const std::string& service_name)
{
    android::sp<android::IBinder> binder =
        android::defaultServiceManager()->checkService(android::String16(service_name.c_str()));
    if (binder == nullptr)
    {
        return false;
    }
    service_ = android::interface_cast<ServiceInterface::IServiceInterface>(binder);
    if (service_ == nullptr)
    {
        return false;
    }
    std::call_once(thread_pool_once, []() { android::ProcessState::self()->startThreadPool(); });
    receiver_ = new Receiver(*this);
    ::android::binder::Status status = service_->register_receiver(android::IInterface::asBinder(receiver_));
    if (!status.isOk())
    {
        std::cout << "register_receiver failed: " << status.toString8().string() << std::endl;
        return false;
    }
    return true;
}

bool ServiceClient::send(int32_t id, const std::string& payload, int32_t& ret)
{
    if (service_ == nullptr)
    {
        return false;
    }
    ret = svc::result::kNotReady;
    ::android::binder::Status status =
        service_->send_command(id, android::String16(payload.c_str(), payload.size()), &ret);
    if (!status.isOk())
    {
        std::cout << "send_command failed: " << status.toString8().string() << std::endl;
        return false;
    }
    return true;
}

void ServiceClient::store_response(int32_t id, int32_t seq, int32_t result, const std::string& payload)
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        Response response;
        response.result = result;
        response.payload = payload;
        responses_[std::make_pair(id, seq)] = response;
    }
    condition_.notify_all();
}

bool ServiceClient::wait_response(int32_t id, int32_t seq, int timeout_ms, Response& out)
{
    const std::pair<int32_t, int32_t> key = std::make_pair(id, seq);
    std::unique_lock<std::mutex> lock(mutex_);
    bool found = condition_.wait_for(lock, std::chrono::milliseconds(timeout_ms),
                                     [this, &key]() { return responses_.find(key) != responses_.end(); });
    if (!found)
    {
        return false;
    }
    out = responses_[key];
    responses_.erase(key);
    return true;
}
