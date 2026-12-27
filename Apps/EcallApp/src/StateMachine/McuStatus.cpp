#include "McuStatus.h"

#include "JsonPayload.h"
#include "Logger.h"
#include "ServiceDef.h"

namespace
{
const char* const kLogTag = "McuStatus";
}

namespace emergency_call
{
namespace
{
constexpr const char* kStateCodeField = "stateCode";
constexpr const char* kStateField = "state";
constexpr const char* kProgressField = "progress";
constexpr const char* kVersionField = "version";
constexpr const char* kUnknownStateName = "UNKNOWN";
constexpr const char* kUnknownText = "<unknown>";

struct McuStateName
{
    McuState state;
    const char* name;
};

const McuStateName kMcuStateNames[] = {
    {McuState::IDLE, "IDLE"},
    {McuState::DOWNLOADING, "DOWNLOADING"},
    {McuState::VERIFYING, "VERIFYING"},
    {McuState::SWAP_REQUESTED, "SWAP_REQUESTED"},
    {McuState::TRIAL, "TRIAL"},
    {McuState::CONFIRMED, "CONFIRMED"},
    {McuState::ROLLED_BACK, "ROLLED_BACK"},
    {McuState::ERROR, "ERROR"},
};

const size_t kMcuStateCount = sizeof(kMcuStateNames) / sizeof(kMcuStateNames[0]);

McuState state_from_code(int32_t code)
{
    for (size_t i = 0; i < kMcuStateCount; ++i)
    {
        if (static_cast<int32_t>(kMcuStateNames[i].state) == code)
        {
            return kMcuStateNames[i].state;
        }
    }
    return McuState::UNKNOWN;
}

McuState state_from_name(const std::string& name)
{
    for (size_t i = 0; i < kMcuStateCount; ++i)
    {
        if (name == kMcuStateNames[i].name)
        {
            return kMcuStateNames[i].state;
        }
    }
    return McuState::UNKNOWN;
}
}

bool parse_mcu_status(const std::string& payload, McuStatus& out)
{
    utils::JsonPayload json;
    if (!json.parse(payload))
    {
        return false;
    }
    int32_t code = 0;
    std::string name;
    const bool has_code = json.get_int(kStateCodeField, code);
    const bool has_name = json.get_string(kStateField, name);
    if (!has_code && !has_name)
    {
        return false;
    }
    out.state = has_code ? state_from_code(code) : state_from_name(name);
    out.name = (out.state == McuState::UNKNOWN && has_name) ? name : std::string(mcu_state_to_string(out.state));
    out.progress = 0;
    json.get_int(kProgressField, out.progress);
    out.version.clear();
    json.get_string(kVersionField, out.version);
    return true;
}

const char* mcu_state_to_string(McuState state)
{
    for (size_t i = 0; i < kMcuStateCount; ++i)
    {
        if (kMcuStateNames[i].state == state)
        {
            return kMcuStateNames[i].name;
        }
    }
    return kUnknownStateName;
}

bool is_progress_state(McuState state)
{
    return state == McuState::DOWNLOADING || state == McuState::VERIFYING;
}

bool is_failure_state(McuState state)
{
    return state == McuState::ROLLED_BACK || state == McuState::ERROR;
}

bool read_mcu_status(const utils::EventData& event, McuStatus& out)
{
    if (event.get_message_id() != svc::cmd::kOtaMcuStatus)
    {
        return false;
    }
    if (!parse_mcu_status(event.payload, out))
    {
        printLog_W("Malformed OTA_MCU_STATUS payload: %s", event.payload.c_str());
        return false;
    }
    return true;
}

bool read_status_response(const utils::EventData& event, McuStatus& out)
{
    if (event.get_message_id() != svc::cmd::kOtaGetStatus || event.result != svc::result::kOk)
    {
        return false;
    }
    if (!parse_mcu_status(event.payload, out))
    {
        printLog_W("Malformed OTA_GET_STATUS payload: %s", event.payload.c_str());
        return false;
    }
    return true;
}

bool read_any_status(const utils::EventData& event, McuStatus& out)
{
    return read_mcu_status(event, out) || read_status_response(event, out);
}

bool take_own_status_response(const utils::EventData& event, int32_t& pending_seq, const char* request_name)
{
    if (pending_seq == 0 || event.seq != pending_seq)
    {
        printLog_D("OTA_GET_STATUS seq %d is not the %s, ignored", event.seq, request_name);
        return false;
    }
    pending_seq = 0;
    return true;
}

const char* or_unknown(const std::string& text)
{
    return text.empty() ? kUnknownText : text.c_str();
}
}
