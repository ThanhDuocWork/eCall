#ifndef MCU_STATUS_H
#define MCU_STATUS_H
#include <cstdint>
#include <string>

#include "MessageHandler.h"

namespace emergency_call
{
enum class McuState : int32_t
{
    UNKNOWN = -1,
    IDLE = 0,
    DOWNLOADING = 1,
    VERIFYING = 2,
    SWAP_REQUESTED = 3,
    TRIAL = 4,
    CONFIRMED = 5,
    ROLLED_BACK = 6,
    ERROR = 0xFF
};

struct McuStatus
{
    McuState state;
    std::string name;
    int32_t progress;
    std::string version;
};

// Parse an OTA status JSON (701 or 302) from stateCode, else from the state name, false when it has neither; name keeps an unknown raw name
bool parse_mcu_status(const std::string& payload, McuStatus& out);
// Return the name of an MCU state, "UNKNOWN" for McuState::UNKNOWN
const char* mcu_state_to_string(McuState state);
// Return true while the MCU downloads or verifies the image
bool is_progress_state(McuState state);
// Return true when the MCU reports ROLLED_BACK or ERROR
bool is_failure_state(McuState state);
// Read an OTA_MCU_STATUS notification, false for other events and for a malformed payload
bool read_mcu_status(const utils::EventData& event, McuStatus& out);
// Read a successful OTA_GET_STATUS response, false for other events and for a malformed payload
bool read_status_response(const utils::EventData& event, McuStatus& out);
// Read an OTA_MCU_STATUS notification or a successful OTA_GET_STATUS response
bool read_any_status(const utils::EventData& event, McuStatus& out);
// Take the response of the pending request pending_seq (cleared), log and refuse a response of another request
bool take_own_status_response(const utils::EventData& event, int32_t& pending_seq, const char* request_name);
// Return text, or "<unknown>" when it is empty
const char* or_unknown(const std::string& text);
}

#endif
