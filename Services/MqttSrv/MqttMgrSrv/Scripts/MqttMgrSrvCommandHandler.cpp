#include "MqttMgrSrvCommandHandler.h"
#include "JsonPayload.h"
#include "ServiceDef.h"

namespace
{
const size_t kTopicAndValueArgCount = 2;

bool build_topic_and_value(const std::vector<std::string>& args, const char* value_key, std::string& payload)
{
    if (args.size() != kTopicAndValueArgCount)
    {
        return false;
    }
    utils::JsonPayload json;
    json.set("topic", args[0]);
    json.set(value_key, args[1]);
    payload = json.to_string();
    return true;
}

bool build_publish_msd(const std::vector<std::string>& args, std::string& payload)
{
    return build_topic_and_value(args, "msd", payload);
}

bool build_inject(const std::vector<std::string>& args, std::string& payload)
{
    return build_topic_and_value(args, "data", payload);
}

bool build_connect(const std::vector<std::string>& args, std::string& payload)
{
    if (args.size() > 1)
    {
        return false;
    }
    utils::JsonPayload json;
    if (!args.empty())
    {
        json.set("broker", args[0]);
    }
    payload = json.to_string();
    return true;
}

bool build_subscribe(const std::vector<std::string>& args, std::string& payload)
{
    if (args.size() != 1)
    {
        return false;
    }
    utils::JsonPayload json;
    json.set("topic", args[0]);
    payload = json.to_string();
    return true;
}

bool build_disconnect(const std::vector<std::string>& args, std::string& payload)
{
    payload = "{}";
    return args.empty();
}
}

MqttMgrSrvCommandHandler::MqttMgrSrvCommandHandler() : ServiceCommandHandler(svc::name::kMqtt)
{
    add_alias("publishMsd", svc::cmd::kMqttPublishMsd, "publishMsd <topic> <msd>", "Publish an MSD (simulated)",
              build_publish_msd);
    add_alias("connect", svc::cmd::kMqttConnect, "connect [broker]", "Connect to the broker (simulated)",
              build_connect);
    add_alias("subscribe", svc::cmd::kMqttSubscribe, "subscribe <topic>", "Subscribe to a topic (simulated)",
              build_subscribe);
    add_alias("disconnect", svc::cmd::kMqttDisconnect, "disconnect", "Disconnect from the broker (no response)",
              build_disconnect);
    add_alias("inject", svc::cmd::kMqttInject, "inject <topic> <data>",
              "Simulate an incoming message, sent as MQTT_MESSAGE 721", build_inject);
}
