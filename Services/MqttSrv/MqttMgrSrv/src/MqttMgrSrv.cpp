#include "MqttMgrSrv.h"

namespace
{
const char* const kLogTag = "MqttMgrSrv";
}

namespace
{
const size_t kMaxQueuedOperations = 16;
const uint32_t kFakeConnectMs = 1000;
const uint32_t kFakePublishMs = 500;
const uint32_t kFakeSubscribeMs = 300;
const char* const kDefaultBroker = "tcp://localhost:1883";
}

MqttMgrSrv::MqttMgrSrv() : ServiceBase(svc::name::kMqtt), connected_(false), broker_(kDefaultBroker)
{
}

MqttMgrSrv::~MqttMgrSrv()
{
    stop();
}

bool MqttMgrSrv::supports_command(int32_t id) const
{
    return id == svc::cmd::kMqttPublishMsd || id == svc::cmd::kMqttConnect || id == svc::cmd::kMqttSubscribe ||
           id == svc::cmd::kMqttDisconnect || id == svc::cmd::kMqttInject;
}

int32_t MqttMgrSrv::validate_command(int32_t id, const utils::JsonPayload& payload)
{
    std::string topic;
    std::string text;
    bool valid = true;
    switch (id)
    {
    case svc::cmd::kMqttPublishMsd:
        valid = payload.get_string("topic", topic) && !topic.empty() && payload.get_string("msd", text);
        break;
    case svc::cmd::kMqttSubscribe:
        valid = payload.get_string("topic", topic) && !topic.empty();
        break;
    case svc::cmd::kMqttInject:
        valid = payload.get_string("topic", topic) && !topic.empty() && payload.get_string("data", text);
        break;
    case svc::cmd::kMqttConnect:
        valid = !payload.has("broker") || payload.get_string("broker", text);
        break;
    default:
        break;
    }
    return valid ? svc::result::kOk : svc::result::kBadPayload;
}

void MqttMgrSrv::handle_command(const svc::CommandEvent& command)
{
    if (command.get_message_id() == svc::cmd::kMqttInject)
    {
        inject_message(command);
        return;
    }
    if (queue_.size() >= kMaxQueuedOperations)
    {
        respond(command, svc::result::kBusy, "");
        return;
    }
    queue_.push_back(std::make_shared<svc::CommandEvent>(command));
    pump_queue();
}

void MqttMgrSrv::inject_message(const svc::CommandEvent& command)
{
    utils::JsonPayload in;
    std::string topic;
    std::string data;
    in.parse(command.payload);
    in.get_string("topic", topic);
    in.get_string("data", data);
    printLog_I("Simulated message on %s: %s", topic.c_str(), data.c_str());
    utils::JsonPayload out;
    out.set("topic", topic);
    out.set("data", data);
    notify_all(svc::cmd::kMqttMessage, out.to_string());
}

void MqttMgrSrv::pump_queue()
{
    while (current_ == nullptr && !queue_.empty())
    {
        current_ = queue_.front();
        queue_.pop_front();
        if (!start_operation())
        {
            current_.reset();
        }
    }
}

void MqttMgrSrv::update_broker(const utils::JsonPayload& json)
{
    std::string broker;
    if (json.get_string("broker", broker) && !broker.empty())
    {
        broker_ = broker;
    }
}

void MqttMgrSrv::finish_with_broker()
{
    utils::JsonPayload out;
    out.set("broker", broker_);
    finish_operation(svc::result::kOk, out.to_string());
}

bool MqttMgrSrv::start_operation()
{
    const int32_t id = current_->get_message_id();
    utils::JsonPayload json;
    json.parse(current_->payload);
    if (id == svc::cmd::kMqttDisconnect)
    {
        printLog_I("Disconnect from %s (simulated)", broker_.c_str());
        connected_ = false;
        subscriptions_.clear();
        return false;
    }
    if (id == svc::cmd::kMqttConnect)
    {
        update_broker(json);
        if (connected_)
        {
            finish_with_broker();
            return false;
        }
    }
    if (!connected_)
    {
        printLog_I("Connect to %s ... (simulated %u ms)", broker_.c_str(), kFakeConnectMs);
        post_internal(EV_CONNECT_DONE, current_->seq, "", kFakeConnectMs);
        return true;
    }
    return start_connected_operation(id, json);
}

bool MqttMgrSrv::start_connected_operation(int32_t id, const utils::JsonPayload& json)
{
    std::string topic;
    json.get_string("topic", topic);
    if (id == svc::cmd::kMqttPublishMsd)
    {
        std::string msd;
        json.get_string("msd", msd);
        printLog_I("Publish MSD to %s: %s (simulated %u ms)", topic.c_str(), msd.c_str(), kFakePublishMs);
        post_internal(EV_PUBLISH_DONE, current_->seq, "", kFakePublishMs);
        return true;
    }
    if (id == svc::cmd::kMqttSubscribe)
    {
        printLog_I("Subscribe to %s (simulated %u ms)", topic.c_str(), kFakeSubscribeMs);
        post_internal(EV_SUBSCRIBE_DONE, current_->seq, "", kFakeSubscribeMs);
        return true;
    }
    printLog_W("Unexpected MQTT operation %d", id);
    finish_operation(svc::result::kInvalidId, "");
    return false;
}

void MqttMgrSrv::finish_operation(int32_t result, const std::string& payload)
{
    std::shared_ptr<svc::CommandEvent> done = current_;
    current_.reset();
    if (done != nullptr)
    {
        respond(*done, result, payload);
    }
}

void MqttMgrSrv::on_connect_done()
{
    connected_ = true;
    printLog_I("Connected to %s (simulated)", broker_.c_str());
    if (current_->get_message_id() == svc::cmd::kMqttConnect)
    {
        finish_with_broker();
    }
    else if (!start_operation())
    {
        current_.reset();
    }
}

void MqttMgrSrv::on_publish_done(const utils::JsonPayload& json)
{
    std::string topic;
    std::string msd;
    json.get_string("topic", topic);
    json.get_string("msd", msd);
    printLog_I("Published %zu bytes to %s", msd.size(), topic.c_str());
    utils::JsonPayload out;
    out.set("topic", topic);
    out.set("bytes", static_cast<int32_t>(msd.size()));
    finish_operation(svc::result::kOk, out.to_string());
}

void MqttMgrSrv::on_subscribe_done(const utils::JsonPayload& json)
{
    std::string topic;
    json.get_string("topic", topic);
    subscriptions_.insert(topic);
    printLog_I("Subscribed to %s", topic.c_str());
    utils::JsonPayload out;
    out.set("topic", topic);
    finish_operation(svc::result::kOk, out.to_string());
}

void MqttMgrSrv::handle_internal_event(const utils::EventData& event)
{
    const int32_t id = event.get_message_id();
    if (id != EV_CONNECT_DONE && id != EV_PUBLISH_DONE && id != EV_SUBSCRIBE_DONE)
    {
        ServiceBase::handle_internal_event(event);
        return;
    }
    if (current_ == nullptr || event.seq != current_->seq)
    {
        return;
    }
    utils::JsonPayload json;
    json.parse(current_->payload);
    if (id == EV_CONNECT_DONE)
    {
        on_connect_done();
    }
    else if (id == EV_PUBLISH_DONE)
    {
        on_publish_done(json);
    }
    else
    {
        on_subscribe_done(json);
    }
    pump_queue();
}
