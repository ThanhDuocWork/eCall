#ifndef MQTT_ADAPTER_H
#define MQTT_ADAPTER_H
#include <string>

#include "ServiceAdapter.h"

namespace emergency_call
{
class MqttAdapter : public ServiceAdapter
{
public:
    // Return the process wide MQTT adapter
    static MqttAdapter& get_instance();
    // Send MQTT_PUBLISH_MSD, returns the seq of its response
    int32_t publish_msd(const std::string& topic, const std::string& msd);
    // Send MQTT_CONNECT, an empty broker keeps the service default, returns the seq of its response
    int32_t connect_broker(const std::string& broker);
    // Send MQTT_SUBSCRIBE, returns the seq of its response
    int32_t subscribe(const std::string& topic);
    // Send MQTT_DISCONNECT (one-way)
    int32_t disconnect_broker();

private:
    // Bind the adapter to its service name
    MqttAdapter();
};
}

#endif
