#ifndef _MQTT_MGR_SRV_H_
#define _MQTT_MGR_SRV_H_

#include <cstdint>
#include <deque>
#include <memory>
#include <set>
#include <string>

#include "ServiceBase.h"

class MqttMgrSrv : public svc::ServiceBase
{
public:
    // Create the simulated MQTT client service
    MqttMgrSrv();

    // Stop the worker
    ~MqttMgrSrv();

protected:
    // Return true for the MQTT commands
    bool supports_command(int32_t id) const override;

    // Check the payload fields of each command
    int32_t validate_command(int32_t id, const utils::JsonPayload& payload) override;

    // Queue the command and run it in order on the worker
    void handle_command(const svc::CommandEvent& command) override;

    // Continue the running operation when its simulated delay ends
    void handle_internal_event(const utils::EventData& event) override;

private:
    enum InternalEvent : int32_t
    {
        EV_CONNECT_DONE = 921,
        EV_PUBLISH_DONE = 922,
        EV_SUBSCRIBE_DONE = 923
    };

    // Notify the simulated incoming message of an MQTT_INJECT command as MQTT_MESSAGE
    void inject_message(const svc::CommandEvent& command);

    // Start the next queued operation when none is running
    void pump_queue();

    // Start the running operation, connecting first when needed, false when it finished at once
    bool start_operation();

    // Start a publish or subscribe on the connected client, false when it finished at once
    bool start_connected_operation(int32_t id, const utils::JsonPayload& json);

    // Use the "broker" of an MQTT_CONNECT payload when it is set
    void update_broker(const utils::JsonPayload& json);

    // Answer the running operation with OK and the broker
    void finish_with_broker();

    // Mark the client connected and continue the running operation
    void on_connect_done();

    // Answer the running MQTT_PUBLISH_MSD with its topic and size
    void on_publish_done(const utils::JsonPayload& json);

    // Record the subscription and answer the running MQTT_SUBSCRIBE
    void on_subscribe_done(const utils::JsonPayload& json);

    // Answer the running operation and clear it
    void finish_operation(int32_t result, const std::string& payload);

    std::deque<std::shared_ptr<svc::CommandEvent>> queue_;
    std::shared_ptr<svc::CommandEvent> current_;
    bool connected_;
    std::string broker_;
    std::set<std::string> subscriptions_;
};

#endif
