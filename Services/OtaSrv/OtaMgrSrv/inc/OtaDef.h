#ifndef _OTA_DEF_H_
#define _OTA_DEF_H_

#include <cstddef>
#include <cstdint>

namespace ota
{
constexpr uint8_t kFrameHeader0 = 0xAA;
constexpr uint8_t kFrameHeader1 = 0x55;
constexpr size_t kFrameMaxPayload = 512;
constexpr size_t kFrameOverhead = 7;
constexpr uint64_t kFrameInterByteTimeoutMs = 50;

constexpr uint8_t kCmdOtaTrigger = 0x31;
constexpr uint8_t kCmdGetStatus = 0x32;
constexpr uint8_t kCmdOtaConfirm = 0x33;
constexpr uint8_t kCmdOtaAbort = 0x51;
constexpr uint8_t kCmdMcuStatus = 0x71;
constexpr uint8_t kCmdNack = 0xFF;
constexpr uint8_t kResponseFlag = 0x80;
constexpr uint8_t kCmdOtaTriggerRsp = kCmdOtaTrigger | kResponseFlag;
constexpr uint8_t kCmdGetStatusRsp = kCmdGetStatus | kResponseFlag;
constexpr uint8_t kCmdOtaConfirmRsp = kCmdOtaConfirm | kResponseFlag;

constexpr uint8_t kCmdClassMask = 0xF0;
constexpr uint8_t kCmdClassRequest = 0x30;
constexpr uint8_t kNibbleMask = 0x0F;
constexpr int kNibbleBits = 4;
constexpr int32_t kBinderIdClassDivisor = 100;
constexpr int32_t kBinderIdIndexDivisor = 10;

constexpr uint8_t kNackReasonBadPayload = 0x01;
constexpr uint8_t kNackReasonUnknownCmd = 0x02;
constexpr uint8_t kNackReasonBadCrc = 0x03;

constexpr uint8_t kTriggerAccepted = 0;
constexpr uint8_t kTriggerBusy = 1;
constexpr uint8_t kTriggerSameVersion = 2;
constexpr uint8_t kTriggerBadParam = 3;

constexpr uint8_t kConfirmConfirmed = 0;
constexpr uint8_t kConfirmNotInTrial = 1;
constexpr uint8_t kConfirmVersionMismatch = 2;
constexpr uint8_t kConfirmSelftestNotReady = 3;

constexpr uint8_t kStateIdle = 0;
constexpr uint8_t kStateDownloading = 1;
constexpr uint8_t kStateVerifying = 2;
constexpr uint8_t kStateSwapRequested = 3;
constexpr uint8_t kStateTrial = 4;
constexpr uint8_t kStateConfirmed = 5;
constexpr uint8_t kStateRolledBack = 6;
constexpr uint8_t kStateError = 0xFF;

constexpr uint8_t kErrNone = 0;
constexpr uint8_t kErrWifi = 1;
constexpr uint8_t kErrHttpManifest = 2;
constexpr uint8_t kErrManifestParse = 3;
constexpr uint8_t kErrRoleMismatch = 4;
constexpr uint8_t kErrVersionMismatch = 5;
constexpr uint8_t kErrSize = 6;
constexpr uint8_t kErrHttpImage = 7;
constexpr uint8_t kErrShaMismatch = 8;
constexpr uint8_t kErrSelftestFail = 9;
constexpr uint8_t kErrFlashWrite = 10;
constexpr uint8_t kErrSwap = 11;
constexpr uint8_t kErrAborted = 12;
constexpr uint8_t kErrImageInvalid = 13;

constexpr int32_t kStatusNone = -1;

constexpr int kResponseTimeoutMs = 500;
constexpr int kMaxRetries = 3;

constexpr const char* kUnknownName = "UNKNOWN";

struct CodeName
{
    int32_t code;
    const char* name;
};

// Return the name of code in table, or "UNKNOWN" when the code is not listed
template <size_t N>
inline const char* find_code_name(const CodeName (&table)[N], int32_t code)
{
    for (size_t i = 0; i < N; ++i)
    {
        if (table[i].code == code)
        {
            return table[i].name;
        }
    }
    return kUnknownName;
}

// Return true when the UART command expects a 0xBN response (class 0x3N)
inline bool is_request_cmd(uint8_t cmd)
{
    return (cmd & kCmdClassMask) == kCmdClassRequest;
}

// Map a Binder id of the OTA group (30N/50N/70N) to its UART command byte (0x3N/0x5N/0x7N)
inline uint8_t cmd_from_binder_id(int32_t id)
{
    return static_cast<uint8_t>((((id / kBinderIdClassDivisor) & kNibbleMask) << kNibbleBits) |
                                (id % kBinderIdIndexDivisor));
}

// Return a readable name for an MCU OTA state value
inline const char* state_to_string(int32_t state)
{
    static const CodeName kNames[] = {
        {kStateIdle, "IDLE"},
        {kStateDownloading, "DOWNLOADING"},
        {kStateVerifying, "VERIFYING"},
        {kStateSwapRequested, "SWAP_REQUESTED"},
        {kStateTrial, "TRIAL"},
        {kStateConfirmed, "CONFIRMED"},
        {kStateRolledBack, "ROLLED_BACK"},
        {kStateError, "ERROR"},
        {kStatusNone, "NONE"},
    };
    return find_code_name(kNames, state);
}

// Return a readable name for an OTA_TRIGGER response result byte
inline const char* trigger_result_to_string(uint8_t result)
{
    static const CodeName kNames[] = {
        {kTriggerAccepted, "ACCEPTED"},
        {kTriggerBusy, "BUSY"},
        {kTriggerSameVersion, "SAME_VERSION"},
        {kTriggerBadParam, "BAD_PARAM"},
    };
    return find_code_name(kNames, result);
}

// Return a readable name for an OTA_CONFIRM response result byte
inline const char* confirm_result_to_string(uint8_t result)
{
    static const CodeName kNames[] = {
        {kConfirmConfirmed, "CONFIRMED"},
        {kConfirmNotInTrial, "NOT_IN_TRIAL"},
        {kConfirmVersionMismatch, "VERSION_MISMATCH"},
        {kConfirmSelftestNotReady, "SELFTEST_NOT_READY"},
    };
    return find_code_name(kNames, result);
}

// Return a readable name for an MCU OTA error code
inline const char* err_to_string(int32_t err)
{
    static const CodeName kNames[] = {
        {kErrNone, "NONE"},
        {kErrWifi, "WIFI"},
        {kErrHttpManifest, "HTTP_MANIFEST"},
        {kErrManifestParse, "MANIFEST_PARSE"},
        {kErrRoleMismatch, "ROLE_MISMATCH"},
        {kErrVersionMismatch, "VERSION_MISMATCH"},
        {kErrSize, "SIZE"},
        {kErrHttpImage, "HTTP_IMAGE"},
        {kErrShaMismatch, "SHA_MISMATCH"},
        {kErrSelftestFail, "SELFTEST_FAIL"},
        {kErrFlashWrite, "FLASH_WRITE"},
        {kErrSwap, "SWAP"},
        {kErrAborted, "ABORTED"},
        {kErrImageInvalid, "IMAGE_INVALID"},
    };
    return find_code_name(kNames, err);
}
}

#endif
