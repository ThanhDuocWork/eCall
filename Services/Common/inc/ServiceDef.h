#ifndef _SERVICE_DEF_H_
#define _SERVICE_DEF_H_

#include <cstddef>
#include <cstdint>

namespace svc
{

namespace name
{
constexpr const char* kOta = "OtaMgrSrv";
constexpr const char* kAudio = "AudioMgrSrv";
constexpr const char* kMqtt = "MqttMgrSrv";
constexpr const char* kHmi = "HMIMgrSrv";
}

namespace cmd
{
constexpr int32_t kOtaTrigger = 301;
constexpr int32_t kOtaGetStatus = 302;
constexpr int32_t kOtaConfirm = 303;
constexpr int32_t kOtaAbort = 501;
constexpr int32_t kOtaMcuStatus = 701;

constexpr int32_t kAudioPlay = 311;
constexpr int32_t kAudioStop = 511;
constexpr int32_t kAudioState = 711;

constexpr int32_t kMqttPublishMsd = 321;
constexpr int32_t kMqttConnect = 322;
constexpr int32_t kMqttSubscribe = 323;
constexpr int32_t kMqttDisconnect = 521;
constexpr int32_t kMqttInject = 522;
constexpr int32_t kMqttMessage = 721;

constexpr int32_t kHmiSetLedPattern = 531;
constexpr int32_t kHmiKey = 731;
}

namespace result
{
constexpr int32_t kOk = 0;
constexpr int32_t kInvalidId = -1;
constexpr int32_t kBadPayload = -2;
constexpr int32_t kBusy = -3;
constexpr int32_t kTimeout = -4;
constexpr int32_t kNack = -5;
constexpr int32_t kIoError = -6;
constexpr int32_t kNotReady = -7;
}

constexpr int32_t kServiceInternalBase = 900;
constexpr int kResponseTimeoutMs = 500;
constexpr int kMaxRetries = 3;

constexpr int32_t kAppInternalFirst = 100;
constexpr int32_t kRequestFirst = 300;
constexpr int32_t kOneWayFirst = 500;
constexpr int32_t kNotifyFirst = 700;
constexpr int32_t kIdRangeSize = 100;
constexpr int32_t kServiceGroupDivisor = 10;
constexpr int32_t kServiceGroupCount = 10;

struct IdName
{
    int32_t id;
    const char* name;
};

// Return true when the id lies in the range of kIdRangeSize ids starting at first
inline bool is_in_id_range(int32_t id, int32_t first)
{
    return id >= first && id < first + kIdRangeSize;
}

// Return true when the id is a command that expects a response (3xx)
inline bool is_request(int32_t id)
{
    return is_in_id_range(id, kRequestFirst);
}

// Return true when the id is a one-way command (5xx)
inline bool is_one_way(int32_t id)
{
    return is_in_id_range(id, kOneWayFirst);
}

// Return true when the id is an unsolicited notification (7xx)
inline bool is_notify(int32_t id)
{
    return is_in_id_range(id, kNotifyFirst);
}

// Return true when the id is an app internal event (1xx)
inline bool is_app_internal(int32_t id)
{
    return is_in_id_range(id, kAppInternalFirst);
}

// Return the service group digit of a 3xx/5xx/7xx id: 0 OTA, 1 Audio, 2 MQTT, 3 HMI
inline int service_group(int32_t id)
{
    return (id / kServiceGroupDivisor) % kServiceGroupCount;
}

// Return the name of id in the table names of count entries, or fallback when it is not listed
inline const char* find_id_name(const IdName* names, size_t count, int32_t id, const char* fallback)
{
    for (size_t i = 0; i < count; ++i)
    {
        if (names[i].id == id)
        {
            return names[i].name;
        }
    }
    return fallback;
}

// Return the readable name of a result code
inline const char* result_to_string(int32_t code)
{
    static const IdName kResultNames[] = {
        {result::kOk, "OK"},
        {result::kInvalidId, "INVALID_ID"},
        {result::kBadPayload, "BAD_PAYLOAD"},
        {result::kBusy, "BUSY"},
        {result::kTimeout, "TIMEOUT"},
        {result::kNack, "NACK"},
        {result::kIoError, "IO_ERROR"},
        {result::kNotReady, "NOT_READY"},
    };
    return find_id_name(kResultNames, sizeof(kResultNames) / sizeof(kResultNames[0]), code, "UNKNOWN_RESULT");
}

// Return the readable name of a command or notification id
inline const char* command_to_string(int32_t id)
{
    static const IdName kCommandNames[] = {
        {cmd::kOtaTrigger, "OTA_TRIGGER"},
        {cmd::kOtaGetStatus, "OTA_GET_STATUS"},
        {cmd::kOtaConfirm, "OTA_CONFIRM"},
        {cmd::kOtaAbort, "OTA_ABORT"},
        {cmd::kOtaMcuStatus, "OTA_MCU_STATUS"},
        {cmd::kAudioPlay, "AUDIO_PLAY"},
        {cmd::kAudioStop, "AUDIO_STOP"},
        {cmd::kAudioState, "AUDIO_STATE"},
        {cmd::kMqttPublishMsd, "MQTT_PUBLISH_MSD"},
        {cmd::kMqttConnect, "MQTT_CONNECT"},
        {cmd::kMqttSubscribe, "MQTT_SUBSCRIBE"},
        {cmd::kMqttDisconnect, "MQTT_DISCONNECT"},
        {cmd::kMqttInject, "MQTT_INJECT"},
        {cmd::kMqttMessage, "MQTT_MESSAGE"},
        {cmd::kHmiSetLedPattern, "HMI_SET_LED_PATTERN"},
        {cmd::kHmiKey, "HMI_KEY"},
    };
    return find_id_name(kCommandNames, sizeof(kCommandNames) / sizeof(kCommandNames[0]), id, "UNKNOWN_ID");
}

}

#endif
