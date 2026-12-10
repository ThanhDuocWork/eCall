#ifndef MESSAGE_DEF_H
#define MESSAGE_DEF_H
#include <cstdint>

#include "ServiceDef.h"

namespace message
{
enum InternalMessage : int32_t
{
    TIMER_EXPIRED = 101,
    BINDER_DIED = 102,
    RECONNECT_TICK = 103,
    SHUTDOWN = 104,
    OTA_SERVICE_CONNECTED = 105
};

enum TimerId : int32_t
{
    TIMER_PRE_CALL = 1,
    TIMER_CALLBACK_WAIT = 2,
    TIMER_OTA_TRIAL_OBSERVE = 3,
    TIMER_OTA_TRIAL_DEADLINE = 4,
    TIMER_OTA_SWAP_DEADLINE = 5,
    TIMER_OTA_SWAP_POLL = 6,
    TIMER_OTA_CONFIRM_RETRY = 7,
    TIMER_OTA_UNKNOWN_POLL = 8,
    TIMER_OTA_PROGRESS_STALL = 9,
    TIMER_OTA_STALL_POLL = 10,
    TIMER_OTA_NO_CONTACT = 11
};

static const svc::IdName kInternalMessageNames[] = {
    {TIMER_EXPIRED, "TIMER_EXPIRED"},
    {BINDER_DIED, "BINDER_DIED"},
    {RECONNECT_TICK, "RECONNECT_TICK"},
    {SHUTDOWN, "SHUTDOWN"},
    {OTA_SERVICE_CONNECTED, "OTA_SERVICE_CONNECTED"},
};

// Return the readable name of an app internal event, command, response or notification id
inline const char* id_to_string(int32_t id)
{
    return svc::find_id_name(kInternalMessageNames, sizeof(kInternalMessageNames) / sizeof(kInternalMessageNames[0]),
                             id, svc::command_to_string(id));
}
}

namespace binder_service
{
constexpr const char* kHmiServiceName = svc::name::kHmi;
constexpr const char* kAudioServiceName = svc::name::kAudio;
constexpr const char* kMqttServiceName = svc::name::kMqtt;
constexpr const char* kOtaServiceName = svc::name::kOta;
}

namespace ecall
{
constexpr const char* kSampleWav = "sample.wav";
constexpr const char* kMsdTopic = "ecall/msd";
constexpr const char* kCallbackTopic = "ecall/callback";
constexpr uint32_t kPreCallTimeoutMs = 10000;
constexpr uint32_t kCallbackWaitMs = 60000;
constexpr uint32_t kReconnectInitialMs = 500;
constexpr uint32_t kReconnectMaxMs = 8000;
constexpr uint32_t kReconnectBackoffFactor = 2;
constexpr uint32_t kShutdownWaitMs = 2000;
constexpr uint32_t kOtaTrialObserveMs = 10000;
constexpr uint32_t kOtaTrialDeadlineMs = 180000;
constexpr uint32_t kOtaSwapDeadlineMs = 180000;
constexpr uint32_t kOtaSwapPollMs = 5000;
constexpr uint32_t kOtaConfirmRetryMs = 10000;
constexpr uint32_t kOtaUnknownPollMs = 30000;
constexpr uint32_t kOtaProgressStallMs = 15000;
constexpr uint32_t kOtaStallPollMs = 5000;
constexpr uint32_t kOtaNoContactMs = 180000;
constexpr uint32_t kOtaMcuTrialTimeoutMs = 90000;

constexpr int kOtaServiceGroup = 0;
constexpr int kAudioServiceGroup = 1;
constexpr uint32_t kOtaResponseGuardMarginMs = 1000;
constexpr uint32_t kAudioResponseGuardMs = 30000;
constexpr uint32_t kDefaultResponseGuardMs = 5000;

// Return how long the app waits for the response of a 3xx command before it counts as TIMEOUT
inline uint32_t response_guard_ms(int32_t id)
{
    const int group = svc::service_group(id);
    if (group == kOtaServiceGroup)
    {
        return static_cast<uint32_t>((1 + svc::kMaxRetries) * svc::kResponseTimeoutMs) + kOtaResponseGuardMarginMs;
    }
    if (group == kAudioServiceGroup)
    {
        return kAudioResponseGuardMs;
    }
    return kDefaultResponseGuardMs;
}
}

#endif
