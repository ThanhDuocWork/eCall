#ifndef EVENT_HELPER_H
#define EVENT_HELPER_H
#include <cstdint>
#include <memory>
#include <string>

#include "JsonPayload.h"
#include "MessageHandler.h"
#include "ParameterDef.h"

namespace emergency_call
{
constexpr const char* kTimerSource = "ECallApp";
constexpr const char* kKeyField = "key";

// Read a string field of the event JSON payload, false if it is missing
inline bool event_field(const utils::EventData& event, const std::string& field, std::string& out)
{
    utils::JsonPayload json;
    return json.parse(event.payload) && json.get_string(field, out);
}

// Return true when the event is an HMI_KEY notification for key
inline bool is_key(const utils::EventData& event, const std::string& key)
{
    std::string value;
    return event.get_message_id() == svc::cmd::kHmiKey && event_field(event, kKeyField, value) && value == key;
}

// Return true when the event is the expiry of timer timer_id
inline bool is_timer(const utils::EventData& event, int32_t timer_id)
{
    return event.get_message_id() == message::TIMER_EXPIRED && event.seq == timer_id;
}

// Return true when the event is the expiry of any app timer
inline bool is_any_timer(const utils::EventData& event)
{
    return event.get_message_id() == message::TIMER_EXPIRED;
}

// Return true when the event is the response of command id with sequence seq
inline bool is_response(const utils::EventData& event, int32_t id, int32_t seq)
{
    return event.get_message_id() == id && event.seq == seq;
}

// Start (or restart) app timer timer_id, it fires as TIMER_EXPIRED with seq timer_id
inline void start_timer(int32_t timer_id, uint32_t delay_ms)
{
    utils::MessageHandler::get_instance()->cancel_events(message::TIMER_EXPIRED, timer_id);
    utils::MessageHandler::get_instance()->add_event_data(
        std::make_shared<utils::EventData>(message::TIMER_EXPIRED, timer_id, svc::result::kOk, std::string(""),
                                           std::string(kTimerSource)),
        delay_ms);
}

// Cancel app timer timer_id
inline void cancel_timer(int32_t timer_id)
{
    utils::MessageHandler::get_instance()->cancel_events(message::TIMER_EXPIRED, timer_id);
}
}

#endif
