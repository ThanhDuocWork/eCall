#ifndef _OTA_CODEC_H_
#define _OTA_CODEC_H_

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "OtaDef.h"

namespace ota
{
constexpr uint16_t kCrcInit = 0xFFFF;

struct Frame
{
    uint8_t cmd;
    std::vector<uint8_t> payload;
};

struct McuStatus
{
    uint8_t state;
    uint8_t progress;
    uint8_t err;
    std::string version;
    std::string role;
};

// Compute CRC16-CCITT-FALSE (poly 0x1021, init 0xFFFF, no reflect, xorout 0) over a buffer
uint16_t crc16_ccitt_false(const uint8_t* data, size_t len, uint16_t crc = kCrcInit);

// Encode a command and payload into a complete UART frame, false if the payload is too long
bool encode_frame(uint8_t cmd, const std::vector<uint8_t>& payload, std::vector<uint8_t>& out);

// Build the OTA_TRIGGER payload from target version and manifest URL, false if a field is invalid
bool build_ota_trigger_payload(const std::string& version, const std::string& url, std::vector<uint8_t>& out);

// Build the OTA_CONFIRM payload from the trial version, false if the version is empty or longer than 255 bytes
bool build_ota_confirm_payload(const std::string& version, std::vector<uint8_t>& out);

// Decode an MCU_STATUS (0x71) or GET_STATUS response (0xB2) payload, a missing or truncated role is empty, false if malformed
bool parse_mcu_status(const std::vector<uint8_t>& payload, McuStatus& out);

// Return the bytes as a string where every byte outside 0x20..0x7E is replaced by '?'
std::string to_printable_ascii(std::vector<uint8_t>::const_iterator begin, std::vector<uint8_t>::const_iterator end);

// Build a NACK payload for the rejected command and reason
std::vector<uint8_t> build_nack_payload(uint8_t cmd, uint8_t reason);

// Format an MCU status as a single human readable line
std::string format_mcu_status(const McuStatus& status);

class FrameParser
{
public:
    enum class Result
    {
        NONE,
        FRAME,
        CRC_ERROR,
        LEN_ERROR,
        TIMEOUT
    };

    // Create a parser waiting for a frame header
    FrameParser();

    // Decode bytes received at now_ms (monotonic ms), closing a partial frame idle too long first (TIMEOUT)
    void push(const uint8_t* data, size_t len, uint64_t now_ms);

    // Pop the next decoded event (FRAME fills out, CRC_ERROR sets last_error_cmd), NONE when no event is left
    Result next(Frame& out);

    // Drop any partial frame and undelivered events and wait for the next header
    void reset();

    // Return the command byte of the last CRC_ERROR returned by next
    uint8_t last_error_cmd() const;

private:
    struct Event
    {
        Result result;
        uint8_t error_cmd;
        Frame frame;
    };

    enum class State
    {
        WAIT_HEADER_0,
        WAIT_HEADER_1,
        WAIT_CMD,
        WAIT_LEN_LOW,
        WAIT_LEN_HIGH,
        WAIT_PAYLOAD,
        WAIT_CRC_LOW,
        WAIT_CRC_HIGH
    };

    typedef Result (FrameParser::*StepHandler)(uint8_t byte, Frame& out, std::deque<uint8_t>& input);

    // Close a partial frame idle for more than kFrameInterByteTimeoutMs and search its bytes for a header again
    void expire_stale_frame(uint64_t now_ms);

    // Run every byte of input through the state machine and queue the resulting events
    void process(std::deque<uint8_t>& input);

    // Run the state machine on one byte, a dropped frame puts the bytes after its header back in front of input
    Result step(uint8_t byte, Frame& out, std::deque<uint8_t>& input);

    // Wait for the first header byte
    Result on_header_0(uint8_t byte, Frame& out, std::deque<uint8_t>& input);

    // Wait for the second header byte, a repeated first header byte keeps waiting
    Result on_header_1(uint8_t byte, Frame& out, std::deque<uint8_t>& input);

    // Store the command byte
    Result on_cmd(uint8_t byte, Frame& out, std::deque<uint8_t>& input);

    // Store the low length byte
    Result on_len_low(uint8_t byte, Frame& out, std::deque<uint8_t>& input);

    // Complete the length, LEN_ERROR when it exceeds kFrameMaxPayload
    Result on_len_high(uint8_t byte, Frame& out, std::deque<uint8_t>& input);

    // Collect payload bytes until LEN bytes are stored
    Result on_payload(uint8_t byte, Frame& out, std::deque<uint8_t>& input);

    // Store the low CRC byte
    Result on_crc_low(uint8_t byte, Frame& out, std::deque<uint8_t>& input);

    // Complete and check the CRC, FRAME fills out, CRC_ERROR rescans the frame bytes
    Result on_crc_high(uint8_t byte, Frame& out, std::deque<uint8_t>& input);

    // Drop the current frame and put the bytes it consumed after its header back in front of input
    void rescan(std::deque<uint8_t>& input);

    // Return to the header search
    void reset_frame();

    // Queue one decoded event
    void add_event(Result result, uint8_t error_cmd, Frame& frame);

    State state_;
    uint8_t cmd_;
    uint16_t len_;
    uint16_t rx_crc_;
    uint8_t last_error_cmd_;
    std::vector<uint8_t> raw_;
    std::deque<Event> events_;
    uint64_t last_byte_ms_;
};
}

#endif
