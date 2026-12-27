#include "ServiceBase.h"

#include <limits>

#include <binder/IPCThreadState.h>

#include "Utils.h"

namespace
{
const char* const kLogTag = "ServiceBase";
}

namespace svc
{

namespace
{
const int32_t kMaxSeq = std::numeric_limits<int32_t>::max();
}

CommandEvent::CommandEvent(int32_t id, int32_t seq_value, const std::string& payload_value,
                           const std::string& source_value, pid_t pid)
    : utils::EventData(id, seq_value, svc::result::kOk, payload_value, source_value), caller_pid(pid)
{
}

ServiceBase::ServiceBase(const std::string& name) : name_(name), seq_(0), running_(false)
{
    worker_.register_event_handler([this](std::shared_ptr<utils::EventData> event) { dispatch(event); });
}

ServiceBase::~ServiceBase()
{
    worker_.stop();
}

bool ServiceBase::start()
{
    if (running_)
    {
        return true;
    }
    worker_.start();
    running_ = true;
    if (!on_start())
    {
        printLog_E("%s: service specific start failed", name_.c_str());
        on_stop();
        running_ = false;
        worker_.stop();
        return false;
    }
    printLog_I("%s started", name_.c_str());
    return true;
}

void ServiceBase::stop()
{
    if (!running_)
    {
        return;
    }
    running_ = false;
    on_stop();
    worker_.stop();
    receivers_.clear();
    printLog_I("%s stopped", name_.c_str());
}

const std::string& ServiceBase::service_name() const
{
    return name_;
}

bool ServiceBase::is_running() const
{
    return running_;
}

int32_t ServiceBase::next_seq()
{
    while (true)
    {
        int32_t current = seq_.load();
        int32_t next = (current >= kMaxSeq || current < 0) ? 1 : current + 1;
        if (seq_.compare_exchange_weak(current, next))
        {
            return next;
        }
    }
}

int32_t ServiceBase::check_command(int32_t id, const std::string& text)
{
    if (!svc::is_request(id) && !svc::is_one_way(id))
    {
        return svc::result::kInvalidId;
    }
    if (!supports_command(id))
    {
        return svc::result::kInvalidId;
    }
    if (!running_)
    {
        return svc::result::kNotReady;
    }
    utils::JsonPayload json;
    if (!json.parse(text))
    {
        return svc::result::kBadPayload;
    }
    return validate_command(id, json);
}

int32_t ServiceBase::accept_command(int32_t id, const std::string& text, pid_t caller)
{
    const int32_t seq = svc::is_request(id) ? next_seq() : 0;
    std::shared_ptr<utils::EventData> event = std::make_shared<CommandEvent>(id, seq, text, name_, caller);
    worker_.add_event_data(event);
    printLog_I("%s: accepted %s(%d) seq %d from pid %d", name_.c_str(), svc::command_to_string(id), id, seq,
               static_cast<int>(caller));
    return seq;
}

::android::binder::Status ServiceBase::send_command(int32_t id, const ::android::String16& payload,
                                                    int32_t* _aidl_return)
{
    const std::string text = utils::to_std_string(payload);
    const pid_t caller = android::IPCThreadState::self()->getCallingPid();
    int32_t ret = check_command(id, text);
    if (ret == svc::result::kOk)
    {
        ret = accept_command(id, text, caller);
    }
    else
    {
        printLog_W("%s: rejected %s(%d) from pid %d: %s", name_.c_str(), svc::command_to_string(id), id,
                   static_cast<int>(caller), svc::result_to_string(ret));
    }

    if (_aidl_return != nullptr)
    {
        *_aidl_return = ret;
    }
    return ::android::binder::Status::ok();
}

::android::binder::Status ServiceBase::register_receiver(const ::android::sp<::android::IBinder>& binder)
{
    const pid_t caller = android::IPCThreadState::self()->getCallingPid();
    if (!receivers_.add(binder, caller))
    {
        printLog_W("%s: receiver of pid %d not added", name_.c_str(), static_cast<int>(caller));
    }
    return ::android::binder::Status::ok();
}

int32_t ServiceBase::validate_command(int32_t, const utils::JsonPayload&)
{
    return svc::result::kOk;
}

void ServiceBase::handle_internal_event(const utils::EventData& event)
{
    printLog_W("%s: unhandled internal event %d", name_.c_str(), event.get_message_id());
}

bool ServiceBase::on_start()
{
    return true;
}

void ServiceBase::on_stop()
{
}

void ServiceBase::post(const std::shared_ptr<utils::EventData>& event, uint32_t delay_ms)
{
    worker_.add_event_data(event, delay_ms);
}

void ServiceBase::post_internal(int32_t id, int32_t seq, const std::string& payload, uint32_t delay_ms)
{
    post(std::make_shared<utils::EventData>(id, seq, svc::result::kOk, payload, name_), delay_ms);
}

size_t ServiceBase::cancel(int32_t id)
{
    return worker_.cancel_events(id);
}

size_t ServiceBase::cancel(int32_t id, int32_t seq)
{
    return worker_.cancel_events(id, seq);
}

void ServiceBase::respond(const CommandEvent& command, int32_t result, const std::string& payload)
{
    if (!svc::is_request(command.get_message_id()))
    {
        return;
    }
    printLog_I("%s: response %s(%d) seq %d result %s payload %s", name_.c_str(),
               svc::command_to_string(command.get_message_id()), command.get_message_id(), command.seq,
               svc::result_to_string(result), payload.c_str());
    receivers_.send_response(command.caller_pid, command.get_message_id(), command.seq, result, payload);
}

void ServiceBase::notify_all(int32_t id, const std::string& payload)
{
    printLog_I("%s: notify %s(%d) payload %s", name_.c_str(), svc::command_to_string(id), id, payload.c_str());
    receivers_.notify_all(id, payload);
}

void ServiceBase::dispatch(const std::shared_ptr<utils::EventData>& event)
{
    if (event == nullptr)
    {
        return;
    }
    const int32_t id = event->get_message_id();
    if (id >= svc::kServiceInternalBase)
    {
        handle_internal_event(*event);
        return;
    }
    const CommandEvent* command = dynamic_cast<const CommandEvent*>(event.get());
    if (command == nullptr)
    {
        printLog_W("%s: event %d is not a command", name_.c_str(), id);
        return;
    }
    handle_command(*command);
}

}
