#ifndef ECALL_APP_H
#define ECALL_APP_H
#include <future>
#include <memory>
#include <string>

#include "ApplicationBase.h"
#include "ECallStates.h"
#include "MessageHandler.h"
#include "OtaStates.h"
#include "ServiceAdapter.h"

class ECallApp : public utils::ApplicationBase
{
public:
    // Build both state machine regions
    ECallApp();
    // Destroy the application
    ~ECallApp();
    // Start the worker and the binder thread pool, connect the adapters, enter the initial states
    void on_create() override;
    // Log that the application is ready
    void on_boot_completed() override;
    // Post SHUTDOWN, wait for the worker to exit the states, then stop it and release the services
    void on_destroy() override;
    // Ask the OTA region to start an OTA, guarded by the eCall region being IDLE (worker only)
    bool request_ota(const std::string& version, const std::string& url);

private:
    typedef void (ECallApp::*InfrastructureHandler)(const utils::EventData& event);

    struct InfrastructureRoute
    {
        int32_t message_id;
        InfrastructureHandler handle;
    };

    // Route one event on the worker: adapters for 102/103, shutdown for 104, both regions for everything else
    void handle_event(const std::shared_ptr<utils::EventData>& event);
    // Log an event at debug level, except the frequent reconnect ticks
    static void log_event(const utils::EventData& event);
    // Enter the initial state of both regions on the first event that is not SHUTDOWN
    void start_regions_once(int32_t message_id);
    // Handle a 102/103/104 event, false when the event belongs to the regions
    bool handle_infrastructure_event(const utils::EventData& event);
    // Connect the adapter named by the tick, post OTA_SERVICE_CONNECTED when OtaMgrSrv got connected
    void on_reconnect_tick(const utils::EventData& event);
    // Let the adapter named by the event drop its dead service
    void on_binder_died(const utils::EventData& event);
    // Exit both regions, release on_destroy and stop the worker
    void on_shutdown(const utils::EventData& event);
    // Drop the response guard of a 3xx response and give the event to both regions
    void dispatch_to_regions(const utils::EventData& event);
    // Return the adapter whose id is source_id, or nullptr
    static emergency_call::ServiceAdapter* adapter_for(int32_t source_id);

    emergency_call::ECallRegion ecall_region_;
    emergency_call::OtaRegion ota_region_;
    std::promise<void> shutdown_done_;
    bool started_;
    bool stopped_;
};
#endif
