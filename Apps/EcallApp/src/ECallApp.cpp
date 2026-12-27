#include "ECallApp.h"

#include <chrono>
#include <mutex>

#include <binder/ProcessState.h>

#include "AudioAdapter.h"
#include "HMIAdapter.h"
#include "Logger.h"
#include "MqttAdapter.h"
#include "OtaAdapter.h"
#include "ParameterDef.h"

namespace
{
const char* const kLogTag = "ECallApp";
}

using namespace emergency_call;

namespace
{
std::once_flag thread_pool_once;

constexpr const char* kAppSource = "ECallApp";

struct AdapterEntry
{
    AdapterId id;
    ServiceAdapter* (*get)();
};

const AdapterEntry kAdapters[] = {
    {ADAPTER_HMI, []() -> ServiceAdapter* { return &HMIAdapter::get_instance(); }},
    {ADAPTER_AUDIO, []() -> ServiceAdapter* { return &AudioAdapter::get_instance(); }},
    {ADAPTER_MQTT, []() -> ServiceAdapter* { return &MqttAdapter::get_instance(); }},
    {ADAPTER_OTA, []() -> ServiceAdapter* { return &OtaAdapter::get_instance(); }},
};

const size_t kAdapterCount = sizeof(kAdapters) / sizeof(kAdapters[0]);

std::shared_ptr<utils::EventData> make_event(int32_t id, int32_t seq, const std::string& source)
{
    return std::make_shared<utils::EventData>(id, seq, svc::result::kOk, std::string(""), source);
}
}

ECallApp::ECallApp() : ota_region_([this]() { return ecall_region_.is_idle(); }), started_(false), stopped_(false)
{
}

ECallApp::~ECallApp()
{
}

ServiceAdapter* ECallApp::adapter_for(int32_t source_id)
{
    for (size_t i = 0; i < kAdapterCount; ++i)
    {
        if (kAdapters[i].id == source_id)
        {
            return kAdapters[i].get();
        }
    }
    return nullptr;
}

void ECallApp::on_create()
{
    printLog_I("on_create");
    utils::MessageHandler* handler = utils::MessageHandler::get_instance();
    handler->register_event_handler([this](std::shared_ptr<utils::EventData> event) { handle_event(event); });
    handler->start();
    std::call_once(thread_pool_once, []() { android::ProcessState::self()->startThreadPool(); });

    for (size_t i = 0; i < kAdapterCount; ++i)
    {
        ServiceAdapter* adapter = kAdapters[i].get();
        handler->add_event_data(make_event(message::RECONNECT_TICK, kAdapters[i].id, adapter->name()));
    }
}

void ECallApp::on_boot_completed()
{
    printLog_I("on_boot_completed");
}

void ECallApp::on_destroy()
{
    printLog_I("on_destroy");
    utils::MessageHandler* handler = utils::MessageHandler::get_instance();
    std::future<void> done = shutdown_done_.get_future();
    handler->add_event_data(make_event(message::SHUTDOWN, 0, kAppSource));
    if (done.wait_for(std::chrono::milliseconds(ecall::kShutdownWaitMs)) != std::future_status::ready)
    {
        printLog_W("Worker did not handle SHUTDOWN within %u ms", ecall::kShutdownWaitMs);
    }
    handler->stop();
    for (size_t i = 0; i < kAdapterCount; ++i)
    {
        kAdapters[i].get()->disconnect();
    }
}

bool ECallApp::request_ota(const std::string& version, const std::string& url)
{
    return ota_region_.request_ota(version, url);
}

void ECallApp::handle_event(const std::shared_ptr<utils::EventData>& event)
{
    if (event == nullptr)
    {
        return;
    }
    log_event(*event);
    if (stopped_)
    {
        return;
    }
    start_regions_once(event->get_message_id());
    if (handle_infrastructure_event(*event))
    {
        return;
    }
    dispatch_to_regions(*event);
}

void ECallApp::log_event(const utils::EventData& event)
{
    const int32_t id = event.get_message_id();
    if (id == message::RECONNECT_TICK)
    {
        return;
    }
    printLog_D("Event %s(%d) seq %d result %s source %s payload %s", message::id_to_string(id), id, event.seq,
               svc::result_to_string(event.result), event.source.c_str(), event.payload.c_str());
}

void ECallApp::start_regions_once(int32_t message_id)
{
    if (started_ || message_id == message::SHUTDOWN)
    {
        return;
    }
    ecall_region_.start();
    ota_region_.start();
    started_ = true;
}

bool ECallApp::handle_infrastructure_event(const utils::EventData& event)
{
    static const InfrastructureRoute kRoutes[] = {
        {message::RECONNECT_TICK, &ECallApp::on_reconnect_tick},
        {message::BINDER_DIED, &ECallApp::on_binder_died},
        {message::SHUTDOWN, &ECallApp::on_shutdown},
    };
    for (size_t i = 0; i < sizeof(kRoutes) / sizeof(kRoutes[0]); ++i)
    {
        if (kRoutes[i].message_id == event.get_message_id())
        {
            (this->*kRoutes[i].handle)(event);
            return true;
        }
    }
    return false;
}

void ECallApp::on_reconnect_tick(const utils::EventData& event)
{
    ServiceAdapter* adapter = adapter_for(event.seq);
    if (adapter != nullptr && adapter->connect() && event.seq == ADAPTER_OTA)
    {
        utils::MessageHandler::get_instance()->add_event_data(
            make_event(message::OTA_SERVICE_CONNECTED, 0, adapter->name()));
    }
}

void ECallApp::on_binder_died(const utils::EventData& event)
{
    ServiceAdapter* adapter = adapter_for(event.seq);
    if (adapter != nullptr)
    {
        adapter->on_binder_died();
    }
}

void ECallApp::on_shutdown(const utils::EventData& event)
{
    (void)event;
    if (started_)
    {
        ecall_region_.shutdown();
        ota_region_.shutdown();
    }
    stopped_ = true;
    shutdown_done_.set_value();
    utils::MessageHandler::get_instance()->stop();
}

void ECallApp::dispatch_to_regions(const utils::EventData& event)
{
    if (svc::is_request(event.get_message_id()))
    {
        utils::MessageHandler::get_instance()->cancel_events(event.get_message_id(), event.seq);
    }
    ecall_region_.dispatch(event);
    ota_region_.dispatch(event);
}
