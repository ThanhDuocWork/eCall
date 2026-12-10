#include "MqttAdapter.h"
#include "JsonPayload.h"

namespace emergency_call
{
namespace
{
constexpr const char* kTopicField = "topic";
constexpr const char* kMsdField = "msd";
constexpr const char* kBrokerField = "broker";
constexpr const char* kEmptyPayload = "{}";
}

MqttAdapter::MqttAdapter() : ServiceAdapter(svc::name::kMqtt, ADAPTER_MQTT)
{
}

MqttAdapter& MqttAdapter::get_instance()
{
    static MqttAdapter instance;
    return instance;
}

int32_t MqttAdapter::publish_msd(const std::string& topic, const std::string& msd)
{
    utils::JsonPayload json;
    json.set(kTopicField, topic);
    json.set(kMsdField, msd);
    return request(svc::cmd::kMqttPublishMsd, json.to_string());
}

int32_t MqttAdapter::connect_broker(const std::string& broker)
{
    utils::JsonPayload json;
    if (!broker.empty())
    {
        json.set(kBrokerField, broker);
    }
    return request(svc::cmd::kMqttConnect, json.to_string());
}

int32_t MqttAdapter::subscribe(const std::string& topic)
{
    utils::JsonPayload json;
    json.set(kTopicField, topic);
    return request(svc::cmd::kMqttSubscribe, json.to_string());
}

int32_t MqttAdapter::disconnect_broker()
{
    return send_one_way(svc::cmd::kMqttDisconnect, kEmptyPayload);
}
}
