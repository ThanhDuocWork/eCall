#include "ECallStates.h"

#include <ctime>
#include <sstream>

#include "AudioAdapter.h"
#include "EventHelper.h"
#include "Logger.h"
#include "MqttAdapter.h"

namespace
{
const char* const kLogTag = "ECallStates";
}

namespace emergency_call
{
namespace
{
constexpr const char* kSosKey = "s";
constexpr const char* kCancelKey = "c";
constexpr const char* kHangUpKey = "h";
constexpr const char* kTopicField = "topic";

const Transition kECallTransitions[] = {
    {ECALL_IDLE, ECALL_PRE_CALL},        {ECALL_PRE_CALL, ECALL_IDLE},
    {ECALL_PRE_CALL, ECALL_SENDING_MSD}, {ECALL_SENDING_MSD, ECALL_CALL_ACTIVE},
    {ECALL_SENDING_MSD, ECALL_IDLE},     {ECALL_CALL_ACTIVE, ECALL_CALLBACK_WAIT},
    {ECALL_CALLBACK_WAIT, ECALL_IDLE},   {ECALL_CALLBACK_WAIT, ECALL_CALL_ACTIVE},
};

std::string build_msd()
{
    std::ostringstream oss;
    oss << "ecall-msd-v1;ts=" << static_cast<long long>(std::time(nullptr)) << ";trigger=manual";
    return oss.str();
}
}

void ECallIdleState::on_enter()
{
    printLog_I("eCall IDLE: press 's' + Enter in HMIMgrSrv to start an emergency call");
}

void ECallIdleState::on_exit()
{
}

int32_t ECallIdleState::on_event(const utils::EventData& event)
{
    if (is_key(event, kSosKey))
    {
        printLog_I("SOS key pressed");
        return ECALL_PRE_CALL;
    }
    return id();
}

ECallPreCallState::ECallPreCallState() : audio_seq_(0)
{
}

void ECallPreCallState::on_enter()
{
    printLog_I("eCall PRE_CALL: press 'c' within %u ms to cancel", ecall::kPreCallTimeoutMs);
    audio_seq_ = AudioAdapter::get_instance().play_audio(ecall::kSampleWav);
    start_timer(message::TIMER_PRE_CALL, ecall::kPreCallTimeoutMs);
}

void ECallPreCallState::on_exit()
{
    cancel_timer(message::TIMER_PRE_CALL);
    audio_seq_ = 0;
}

int32_t ECallPreCallState::on_event(const utils::EventData& event)
{
    if (is_key(event, kCancelKey))
    {
        printLog_I("eCall cancelled by user");
        AudioAdapter::get_instance().stop_audio();
        return ECALL_IDLE;
    }
    if (is_timer(event, message::TIMER_PRE_CALL))
    {
        printLog_I("Cancel window expired");
        return ECALL_SENDING_MSD;
    }
    if (is_response(event, svc::cmd::kAudioPlay, audio_seq_))
    {
        printLog_I("Warning audio ended: %s %s", svc::result_to_string(event.result), event.payload.c_str());
        audio_seq_ = 0;
    }
    return id();
}

ECallSendingMsdState::ECallSendingMsdState() : publish_seq_(0)
{
}

void ECallSendingMsdState::on_enter()
{
    const std::string msd = build_msd();
    printLog_I("eCall SENDING_MSD: %s", msd.c_str());
    publish_seq_ = MqttAdapter::get_instance().publish_msd(ecall::kMsdTopic, msd);
}

void ECallSendingMsdState::on_exit()
{
    publish_seq_ = 0;
}

int32_t ECallSendingMsdState::on_event(const utils::EventData& event)
{
    if (!is_response(event, svc::cmd::kMqttPublishMsd, publish_seq_))
    {
        return id();
    }
    if (event.result == svc::result::kOk)
    {
        printLog_I("MSD published: %s", event.payload.c_str());
        return ECALL_CALL_ACTIVE;
    }
    printLog_E("MSD publish failed: %s, back to IDLE", svc::result_to_string(event.result));
    return ECALL_IDLE;
}

void ECallActiveState::on_enter()
{
    printLog_I("eCall CALL_ACTIVE (simulated voice call): press 'h' to hang up");
}

void ECallActiveState::on_exit()
{
}

int32_t ECallActiveState::on_event(const utils::EventData& event)
{
    if (is_key(event, kHangUpKey))
    {
        printLog_I("Call hung up, waiting for PSAP callback");
        return ECALL_CALLBACK_WAIT;
    }
    return id();
}

void ECallCallbackWaitState::on_enter()
{
    printLog_I("eCall CALLBACK_WAIT: waiting %u ms for a message on %s", ecall::kCallbackWaitMs, ecall::kCallbackTopic);
    start_timer(message::TIMER_CALLBACK_WAIT, ecall::kCallbackWaitMs);
}

void ECallCallbackWaitState::on_exit()
{
    cancel_timer(message::TIMER_CALLBACK_WAIT);
}

int32_t ECallCallbackWaitState::on_event(const utils::EventData& event)
{
    if (is_timer(event, message::TIMER_CALLBACK_WAIT))
    {
        printLog_I("Callback window expired");
        return ECALL_IDLE;
    }
    std::string topic;
    if (event.get_message_id() == svc::cmd::kMqttMessage && event_field(event, kTopicField, topic) &&
        topic == ecall::kCallbackTopic)
    {
        printLog_I("PSAP callback received");
        return ECALL_CALL_ACTIVE;
    }
    return id();
}

ECallRegion::ECallRegion() : machine_("eCall")
{
    machine_.add_state(&idle_);
    machine_.add_state(&pre_call_);
    machine_.add_state(&sending_msd_);
    machine_.add_state(&call_active_);
    machine_.add_state(&callback_wait_);
    machine_.add_transitions(kECallTransitions, sizeof(kECallTransitions) / sizeof(kECallTransitions[0]));
    machine_.set_initial(ECALL_IDLE);
}

void ECallRegion::start()
{
    machine_.start();
}

void ECallRegion::shutdown()
{
    machine_.shutdown();
}

void ECallRegion::dispatch(const utils::EventData& event)
{
    machine_.dispatch(event);
}

bool ECallRegion::is_idle() const
{
    return machine_.current() == ECALL_IDLE;
}

const char* ECallRegion::current_name() const
{
    return machine_.current_name();
}
}
